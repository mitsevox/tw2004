// char_state.c: the golfer's animation states. Each body state plays a group of clips on the character's
// animation player (the swing, the idle and its fidgets, the reactions, the tap-in), and each morph state
// a morph library on the face's.

#include "golfer.h"
#include "game.h"
#include "engine.h"
#include "charstate.h"
#include "frontend/fe.h"
#include "game/save.h"

static void CharacterState_AddMorphBlendData(Character* pCharacter, MtaLib* pLib, u8 reset, int nGroup,
                                             SKABlendFn pfnBlend, int bFreeASAP, int transitionStateID,
                                             f32 t0, f32 localT0, f32 localT1, f32 dt,
                                             f32 transitionTime);
static s8  GET_AMBIENT_FIDGET_COUNT(void);
static s32 GET_IDLE_FIDGET_COUNT(void);
static int CharacterState_UpdateGameEmotionState(Character* pCharacter);
static f32 CharacterState_GetLastSKAStateID(Character* pCharacter);

// SKALIB_InitModule clears its first byte; nothing else uses it.
u8 gAnimLibClearedBuffer[0xC8];

static f32 char_state_StrippedFn(f32 x) {   // fake match: never called, orders the float constants
    return x + 1.0f;
}

// Asks for a body state: CharacterState_UpdateSKAState changes to it on the next update. The animation
// player runs again if it was held or paused.
void CharacterState_SetSKAState(Character* pCharacter, CharacterAnimStateE animState) {
    if (pCharacter != NULL && animState != CHARANIM_IGNORED && animState != pCharacter->nTargetState) {
        pCharacter->nTargetState = animState;
        pCharacter->uSKAFlags |= CHARSTATE_CHANGE_WAITING;
        pCharacter->anim.uFlags &= ~(SKATIME_HELD | SKATIME_PAUSED);
    }
}

// The body state playing, -1 without a character.
CharacterAnimStateE CharacterState_GetCurrentSKAState(Character* pCharacter) {
    if (pCharacter == NULL) {
        return -1;
    }
    return pCharacter->nCurState;
}

// The body state wanted, -1 without a character.
CharacterAnimStateE CharacterState_GetTargetSKAState(Character* pCharacter) {
    if (pCharacter == NULL) {
        return -1;
    }
    return pCharacter->nTargetState;
}

// Asks for morph state nState (CharMorphState): CharacterState_UpdateMorphState changes to it.
void CharacterState_SetMorphState(Character* pCharacter, int nState) {
    if (pCharacter != NULL && nState != pCharacter->nMorphTargetState) {
        pCharacter->nMorphTargetState = nState;
        pCharacter->uMorphFlags |= CHARSTATE_CHANGE_WAITING;
    }
}

// Forgets the body's state and any change waiting; the clip playing goes on.
void CharacterState_ResetSKAState(Character* pCharacter) {
    if (pCharacter != NULL) {
        pCharacter->nCurState = CHARANIM_NONE;
        pCharacter->nTargetState = CHARANIM_NONE;
        pCharacter->uSKAFlags &= ~CHARSTATE_CHANGE_WAITING;
    }
}

// Forgets the face's state, any change waiting and the one due later; with reset its blend tree starts
// over, empty. In the menus the created golfer's sliders then put their morphs in the tree again.
void CharacterState_ResetMorphState(Character* pCharacter, u8 reset) {
    TSKABlendData* pBlender;

    if (pCharacter == NULL) return;
    pCharacter->nMorphCurState = CHARMORPH_NONE;
    pCharacter->nMorphTargetState = CHARMORPH_NONE;
    pCharacter->uMorphFlags &= ~CHARSTATE_CHANGE_WAITING;
    CharacterState_SetTransition(&pCharacter->morphAnim, CHARMORPH_NONE, 0.0f);
    if (reset) {
        pBlender = &pCharacter->morphBlend;
        SKABlendData_Shutdown(&pBlender, 0);
        SKABlendData_Init(&pBlender, SKABLENDTYPE_BLENDER, SKABLENDFORMAT_MORPHS, SKABlender_BlendLinear, 1);
        SKABlender_SetBlender(pBlender, SKABlender_BlendLinear, 0.5f);
    }
    if (gSession.nGameType == GAMESTATE_FE_RUN && pCharacter->pSliderDefs != NULL) {
        CharSlider_UpdateCharacterBasedOnSliderValues(pCharacter->pSliderDefs, pCharacter->pModel,
                                                      pCharacter->pSkin,
                                                      sizeof(FE_GetCurrentProfile()->choices.aSliders),
                                                      FE_GetCurrentProfile()->choices.aSliders,
                                                      &pCharacter->morphBlend);
    }
}

// Has the player change to state nState (of the body or the face, whichever it plays) once its time
// reaches fTime; 0, NONE in both, for no change.
void CharacterState_SetTransition(TSKATime* pTime, s32 nState, f32 fTime) {
    pTime->nTransitionState = nState;
    pTime->fTransitionTime = fTime;
}

// Works out how a clip is added to the body's blend tree: the part of it from localT0 to localT1 plays
// from gT0 plus dt on the player's clock (ANIMTIME_END: dt after the tree's end). localT0 and localT1 are
// markers (ANIMTIME_), not times: a time of 0 or more would leave pBlendInfo's as it was. The swing's own
// markers count as the clip's start or end when it has no swing profile. ANIMTIME_SWING_TOP also ends
// the tree now, so the downswing can take over. With pPrevBlendInfo the clip starts with the previous one
// and is stretched so its part up to fTagTime lasts as long; no caller gives one. Returns how long it plays.
static f32 SKABlend_CalculateBlendInfo(Character* pCharacter, TSKABlendInfo* pPrevBlendInfo,
                                       TSkeletonAnimation* pClip,
                                       TSKABlendInfo* pBlendInfo, f32 localT0, f32 localT1, f32 gT0, f32 dt) {
    pBlendInfo->fTagTime = -1.0f;
    if (pClip->pSwingProfile != NULL) {
        if (ANIMTIME_BACKSWING_END == localT0) {
            pBlendInfo->fFrom = pClip->pSwingProfile->fEndTime;
        } else if (ANIMTIME_BACKSWING_START == localT0) {
            pBlendInfo->fFrom = pClip->pSwingProfile->fStartTime;
        } else if (ANIMTIME_HALFWAY_TO_HIT == localT0) {
            pBlendInfo->fFrom = CharacterState_GetLastSKAStateID(pCharacter);
        } else if (ANIMTIME_SWING_TOP == localT0) {
            pBlendInfo->fFrom = pCharacter->swingTop.fDownswingTime;
            pBlendInfo->fTagTime = SKA_GetTagTime(pClip, SKATAG_BALL_HIT);
            SKABlender_ClampT1(&pCharacter->blend, &pCharacter->anim, pCharacter->anim.fTime);
        } else if (localT0 < 0.0f) {
            pBlendInfo->fFrom = 0.0f;
        }
        if (ANIMTIME_BACKSWING_END == localT1) {
            pBlendInfo->fTo = pClip->pSwingProfile->fEndTime;
        } else if (ANIMTIME_BACKSWING_START == localT1) {
            pBlendInfo->fTo = pClip->pSwingProfile->fStartTime;
        } else if (localT1 < 0.0f) {
            pBlendInfo->fTo = pClip->fDuration;
        }
    } else {
        if (localT0 < 0.0f) {
            pBlendInfo->fFrom = 0.0f;
        }
        if (localT1 < 0.0f) {
            pBlendInfo->fTo = pClip->fDuration;
        }
    }
    if (pBlendInfo->fTagTime < 0.0f) {
        pBlendInfo->fTagTime = pBlendInfo->fTo;
    }
    if (ANIMTIME_END == gT0) {
        pBlendInfo->fStart = dt + SKABlender_GetEndTime(&pCharacter->blend);
    } else {
        pBlendInfo->fStart = gT0 + dt;
    }
    pBlendInfo->fOffset = dt;
    if (pPrevBlendInfo != NULL) {
        f32 fRatio = (pPrevBlendInfo->fTagTime - pPrevBlendInfo->fFrom)
                / (pBlendInfo->fTagTime - pBlendInfo->fFrom);
        pBlendInfo->fStart = pPrevBlendInfo->fStart;
        pBlendInfo->fEnd = fRatio * (pBlendInfo->fTo - pBlendInfo->fFrom) + pBlendInfo->fStart;
    } else {
        pBlendInfo->fEnd = pBlendInfo->fStart + (pBlendInfo->fTo - pBlendInfo->fFrom);
    }
    return pBlendInfo->fEnd - pBlendInfo->fStart;
}

// Plays a clip of group skaStateID on the golfer's body, over the part from localT0 to localT1, from t0
// plus dt on the player's clock. With reset the blend tree starts over; otherwise the clip is blended with
// what plays. The body changes to transitionStateID at transitionTime, moved earlier by a negative dt. The
// times may be ANIMTIME_ markers.
// The downswing (ANIMTIME_SWING_TOP) goes on with the backswing's clip. A reaction and a tap-in keep the
// clip picked first until stateFunc.c forgets it, and a lesson names its own pre-shot clip. For the putt
// clip gplptt12 the golfer is first tilted to stand square to the slope. A clip with a morph library
// plays that on the face too.
void CharacterState_AddSKABlendData(Character* pCharacter, u8 reset, eIGSkaStates skaStateID,
                                    SKABlendFn pfnBlend, int bFreeASAP,
                                    CharacterAnimStateE transitionStateID, f32 t0, f32 localT0,
                                    f32 localT1, f32 dt, f32 transitionTime) {
    TSKABlendData* pBlender;
    TSKABlendData* pChannel;
    TSKABlendInfo aBlendInfo[3];    // only the first is used
    f32 m[4][4];
    f32 vNormal[4];
    TSkeletonAnimation* pClip;
    char* pName;
    TGD_TerrainInfo* pCourse;
    f32 fDelay;

    if (pCharacter->nEmotion == SKAEMOTION_NONE) return;
    pBlender = &pCharacter->blend;
    pChannel = NULL;
    pCharacter->uCharFlags &= ~CHARACTER_STANCE_ON_SLOPE;
    pCharacter->nGroup = skaStateID;
    pCharacter->anim.uFlags &= SKATIME_EASE_IN | SKATIME_EASE_OUT | SKATIME_UNUSED_800;
    if (ANIMTIME_SWING_TOP == localT0 && pCharacter->pBlend != NULL) {
        pClip = pCharacter->pBlend;
    } else {
        if ((skaStateID == IGSKA_REACTION || skaStateID == IGSKA_REACTION_2 || skaStateID
             == IGSKA_REMOVE_BALL) &&
            pCharacter->pReactionClip != NULL) {
            pClip = pCharacter->pReactionClip;
        } else if (skaStateID == IGSKA_TAP_IN && pCharacter->pTapInClip != NULL) {
            pClip = pCharacter->pTapInClip;
        } else {
            pName = NULL;
            if (Lessons_IsRunning() && skaStateID == IGSKA_PRESHOT) {
                pName = Lessons_GetAnimName();
            }
            pClip = Char_SetClip(pCharacter, skaStateID, pCharacter->nEmotion, pName);
            if (skaStateID == IGSKA_REACTION || skaStateID == IGSKA_REACTION_2 || skaStateID
                == IGSKA_REMOVE_BALL) {
                pCharacter->pReactionClip = pClip;
            } else if (skaStateID == IGSKA_TAP_IN) {
                pCharacter->pTapInClip = pClip;
            }
        }
        if (strcmp(pClip->szName, "gplptt12") == 0 && (pCourse = Ter_GetTGD()) != NULL &&
            Ter_GetSupportingGroundNormal(pCourse, pCharacter->pModel->pMatrices[0][3], vNormal)) {
            LLMath_CopyVec(pCharacter->vAvgGroundNormal, m[1]);
            vec4flt_CrossProduct(pCharacter->pModel->pMatrices[0][0], pCharacter->vAvgGroundNormal, m[2]);
            LLMath_Normalize3(m[2], m[2]);
            vec4flt_CrossProduct(pCharacter->vAvgGroundNormal, m[2], m[0]);
            m[0][3] = 0.0f;
            m[1][3] = 0.0f;
            m[2][3] = 0.0f;
            m[3][3] = 1.0f;
            LLMath_CopyMat34(m, pCharacter->pModel->pMatrices[0]);
            Quat_BuildFromMatrix(m, pCharacter->pModel->pBones->qLocalRot);
            pCharacter->uCharFlags |= CHARACTER_STANCE_ON_SLOPE;
        }
        strcpy(pCharacter->szLastClip, pClip->szName);
        EVENT_Trigger(pCharacter->nPlayer, kEventID_NewAnimationPlayed, NULL, skaStateID);
        if (pClip->pSwingProfile != NULL) {
            pCharacter->pBlend = pClip;
        } else {
            pCharacter->pBlend = NULL;
        }
    }
    if (Character_IsGolfer(pCharacter)) {
        Character_UpdateClubAttachment(pCharacter, pClip);
    }
    if (reset) {
        pCharacter->anim.fTime = 0.0f;
        SKABlendData_Shutdown(&pBlender, 0);
        SKABlendData_Init(&pBlender, SKABLENDTYPE_BLENDER, pBlender->nFormat, pfnBlend, bFreeASAP);
        DynChain_Reset(pCharacter->pModel->pPonytailChain, pCharacter->pModel);
        DynChain_Reset(pCharacter->pModel->pRightChestChain, pCharacter->pModel);
        DynChain_Reset(pCharacter->pModel->pLeftChestChain, pCharacter->pModel);
    }
    if (ANIMTIME_NOW == t0) {
        t0 = pCharacter->anim.fTime;
    }
    SKABlend_CalculateBlendInfo(pCharacter, NULL, pClip, aBlendInfo, localT0, localT1, t0, dt);
    fDelay = dt + (pCharacter->anim.fEnd - pCharacter->anim.fTime);
    Character_InitSKATags(pCharacter, pClip, aBlendInfo[0].fStart - aBlendInfo[0].fFrom);
    pChannel = NULL;
    SKABlendData_Init(&pChannel, SKABLENDTYPE_CHANNEL, pBlender->nFormat, pfnBlend, bFreeASAP);
    SKAChannel_SetChannel(&pCharacter->blend, pChannel, pClip, 1.0f);
    SKABlender_AddBlenderData(pCharacter, pChannel, &pBlender, aBlendInfo, pfnBlend, bFreeASAP);
    pCharacter->anim.nUnread1 = 0;
    pCharacter->anim.nPlays = 1;
    pCharacter->anim.fStart = pBlender->fStart;
    pCharacter->anim.fEnd = pBlender->fEnd;
    if (ANIMTIME_NOW == transitionTime) {
        transitionTime = pCharacter->anim.fTime;
    } else if (ANIMTIME_END == transitionTime) {
        transitionTime = pBlender->fEnd;
    } else if (ANIMTIME_START == transitionTime) {
        transitionTime = pBlender->fStart;
    }
    if (dt < 0.0f) {
        transitionTime += dt;
    }
    CharacterState_SetTransition(&pCharacter->anim, transitionStateID, transitionTime);
    pCharacter->pMorphLib = NULL;
    if (pClip != NULL && pClip->pMtaLib != NULL) {
        CharacterState_PlayClipMorphs(pCharacter, pClip->pMtaLib, reset, fDelay);
    }
}

// Plays morph library pLib on the golfer's face: CharacterState_AddSKABlendData for the morph player, but
// here localT0 and localT1 may be times. nGroup, the group pLib came from, is not used. In the menus the
// created golfer's sliders then put their morphs in the tree again.
static void CharacterState_AddMorphBlendData(Character* pCharacter, MtaLib* pLib, u8 reset, int nGroup,
                                             SKABlendFn pfnBlend, int bFreeASAP, int transitionStateID,
                                             f32 t0, f32 localT0, f32 localT1, f32 dt,
                                             f32 transitionTime) {
    TSKABlendData* pBlender = &pCharacter->morphBlend;
    TSKABlendData* pChannel = NULL;
    TSKABlendInfo blendInfo;

    if (pLib == NULL) return;
    pCharacter->morphAnim.uFlags = 0;
    if (reset) {
        pCharacter->morphAnim.fTime = 0.0f;
        SKABlendData_Shutdown(&pBlender, 0);
        SKABlendData_Init(&pBlender, SKABLENDTYPE_BLENDER, pBlender->nFormat, pfnBlend, bFreeASAP);
    }
    if (ANIMTIME_NOW == t0) {
        t0 = pCharacter->morphAnim.fTime;
    }
    if (localT0 < 0.0f) {
        localT0 = 0.0f;
    }
    if (localT1 < 0.0f) {
        localT1 = pLib->fDuration;
    }
    pChannel = NULL;
    SKABlendData_Init(&pChannel, SKABLENDTYPE_CHANNEL, pBlender->nFormat, pfnBlend, bFreeASAP);
    SKAChannel_SetChannel(&pCharacter->morphBlend, pChannel, pLib, 1.0f);
    blendInfo.fStart = t0;
    blendInfo.fOffset = dt;
    blendInfo.fFrom = localT0;
    blendInfo.fTo = localT1;
    blendInfo.fEnd = t0 + (localT1 - localT0);
    SKABlender_AddBlenderData(pCharacter, pChannel, &pBlender, &blendInfo, pfnBlend, bFreeASAP);
    pCharacter->morphAnim.nUnread1 = 0;
    pCharacter->morphAnim.nPlays = 1;
    pCharacter->morphAnim.fStart = pBlender->fStart;
    pCharacter->morphAnim.fEnd = pBlender->fEnd;
    if (ANIMTIME_NOW == transitionTime) {
        transitionTime = pCharacter->morphAnim.fTime;
    } else if (ANIMTIME_END == transitionTime) {
        transitionTime = pBlender->fEnd;
    } else if (ANIMTIME_START == transitionTime) {
        transitionTime = pBlender->fStart;
    }
    if (dt < 0.0f) {
        transitionTime += dt;
    }
    CharacterState_SetTransition(&pCharacter->morphAnim, transitionStateID, transitionTime);
    pCharacter->pMorphLib = pLib;
    if (gSession.nGameType == GAMESTATE_FE_RUN && pCharacter->pSliderDefs != NULL) {
        CharSlider_UpdateCharacterBasedOnSliderValues(pCharacter->pSliderDefs, pCharacter->pModel,
                                                      pCharacter->pSkin,
                                                      sizeof(FE_GetCurrentProfile()->choices.aSliders),
                                                      FE_GetCurrentProfile()->choices.aSliders,
                                                      &pCharacter->morphBlend);
    }
}

// Plays a body clip's own morph library on the face, from now to its end, then CHARMORPH_ENDED follows
// (0.95 seconds earlier while the golfer is over the ball). With reset the face's blend tree starts over;
// otherwise what it plays ends dt from now, and the library blends in over that.
void CharacterState_PlayClipMorphs(Character* pCharacter, MtaLib* pLib, u8 reset, f32 dt) {
    if (pLib == NULL) return;
    if (!reset) {
        SKABlender_ClampT1(&pCharacter->morphBlend, &pCharacter->morphAnim, pCharacter->morphAnim.fTime + dt);
    }
    CharacterState_AddMorphBlendData(pCharacter, pLib, reset, 0, SKABlender_BlendLinear, 1,
                                     CHARMORPH_ENDED, ANIMTIME_NOW,
                                     ANIMTIME_START, ANIMTIME_END, 0.0f, ANIMTIME_END);
    pCharacter->nMorphTargetState = CHARMORPH_CLIP;
    pCharacter->nMorphCurState = CHARMORPH_CLIP;
    pCharacter->uMorphFlags |= CHARSTATE_CHANGE_WAITING;
    if (pCharacter->nCurState == CHARANIM_ADDRESS) {
        pCharacter->morphAnim.fTransitionTime -= 0.95f;
    }
}

// Starts the count toward a fidget over, and returns the clip group to play until it runs out, the
// ambient idle's.
eIGSkaStates CharacterState_ResetFidgetState(Character* pCharacter) {
    pCharacter->nAmbientFidgets = GET_AMBIENT_FIDGET_COUNT();
    pCharacter->nIdleFidgets = 0;
    pCharacter->bFidgeting = 0;
    return IGSKA_AMBIENT_IDLE;
}

// How many times the ambient idle is picked before the idle, 8 to 10 at random.
static s8 GET_AMBIENT_FIDGET_COUNT(void) {
    return Misc_RandFunc(RANDOM_PRESENTATION) % 3 + 8;
}

// Whether the golfer is not fidgeting: over the ball, the swing IK, which keeps the club at the ball, is
// on only then.
u8 CharacterState_IsNotFidgeting(Character* pCharacter) {
    return pCharacter->bFidgeting != 1;
}

// The clip group the golfer over the ball plays next. During a hole: the ambient idle until its count runs
// out, then the idle, then a fidget if the golfer has one for the club and emotion; then, or without one,
// it starts over, as it does coming from another state. Outside a hole always the ambient idle.
static eIGSkaStates CharacterState_UpdateFidgetState(Character* pCharacter) {
    eIGSkaStates state;
    u32 uFlags;
    s32 nCount;
    int nClub;

    state = IGSKA_AMBIENT_IDLE;
    if (gSession.nGameType != GAMESTATE_IG_PLAY_HOLE) return IGSKA_AMBIENT_IDLE;
    switch (pCharacter->nCurState) {
    case CHARANIM_ADDRESS:
        if (pCharacter->nAmbientFidgets > 0) {
            if (--pCharacter->nAmbientFidgets <= 0) {
                pCharacter->nAmbientFidgets = 0;
                pCharacter->nIdleFidgets = GET_IDLE_FIDGET_COUNT();
                state = IGSKA_IDLE;
            } else {
                state = IGSKA_AMBIENT_IDLE;
            }
        } else if (pCharacter->nIdleFidgets > 0) {
            if (--pCharacter->nIdleFidgets <= 0) {
                uFlags = 0;
                nCount = 0;
                pCharacter->nIdleFidgets = 0;
                if (pCharacter->pLib->groups[IGSKA_FIDGET] >= 0) {
                    nClub = pCharacter->nClubClass;
                    if (nClub == CLUBCLASS_FAIRWAY_WOOD) {
                        nClub = CLUBCLASS_DRIVER;
                    }
                    AnimLib_Find(pCharacter->pLib, IGSKA_FIDGET, pCharacter->nEmotion, nClub,
                                 pCharacter->nClipKey,
                                 &nCount, &uFlags, NULL, NULL);
                    if (!(uFlags & ANIMLIB_NO_CLIPS)) {
                        pCharacter->bFidgeting = 1;
                        state = IGSKA_FIDGET;
                        break;
                    }
                }
                pCharacter->bFidgeting = 0;
                pCharacter->nAmbientFidgets = GET_AMBIENT_FIDGET_COUNT();
                state = IGSKA_AMBIENT_IDLE;
            } else {
                state = IGSKA_IDLE;
            }
        } else if (pCharacter->bFidgeting > 0) {
            pCharacter->bFidgeting = 0;
            pCharacter->nAmbientFidgets = GET_AMBIENT_FIDGET_COUNT();
            state = IGSKA_AMBIENT_IDLE;
        }
        break;
    default:
        state = CharacterState_ResetFidgetState(pCharacter);
    }
    return state;
}

// How many times the idle plays before a fidget: always 1. The random number drawn is not used.
static s32 GET_IDLE_FIDGET_COUNT(void) {
    Misc_RandFunc(RANDOM_PRESENTATION);
    return 1;
}

// Sets the golfer's emotion from the reaction picked for the shot (POSTSHOTANIM_), and returns the
// reaction.
static int CharacterState_UpdateGameEmotionState(Character* pCharacter) {
    eSkaEmotionState iEmotion[POSTSHOTANIM_NUM_TYPES] = {
        SKAEMOTION_GOOD, SKAEMOTION_VERY_GOOD, SKAEMOTION_BEST, SKAEMOTION_BAD, SKAEMOTION_VERY_BAD,
        SKAEMOTION_NEUTRAL, SKAEMOTION_BAD_2, SKAEMOTION_BAD_3, SKAEMOTION_GOOD, SKAEMOTION_BAD,
    };
    int type = Emotion_GetPredictedEmotionAnimationType(pCharacter->nPlayer);
    Character_SetEmotion(pCharacter, iEmotion[type]);
    return type;
}

// Plays the conceded tap-in, with the emotion for the score it makes: very good under par, good for par
// and bad over it. The neutral one is never picked, as its test repeats the one for par.
void CharacterState_SetTapInState(Character* pCharacter) {
    int score;
    if (pCharacter == NULL) return;
    score = GameAnalysis_IsPuttFor(pCharacter->nPlayer);
    if (score < 0) {
        Character_SetEmotion(pCharacter, SKAEMOTION_VERY_GOOD);
    } else if (score == 0) {
        Character_SetEmotion(pCharacter, SKAEMOTION_GOOD);
    } else if (score == 0) {
        Character_SetEmotion(pCharacter, SKAEMOTION_NEUTRAL);
    } else {
        Character_SetEmotion(pCharacter, SKAEMOTION_BAD);
    }
    CharacterState_AddSKABlendData(pCharacter, 1, IGSKA_TAP_IN, SKABlender_BlendLinear, 1,
                                   CHARANIM_HOLD_END, ANIMTIME_END,
                                   ANIMTIME_START, ANIMTIME_END, 0.0f, ANIMTIME_END);
}

// Changes the body's state when a change is waiting or the player has reached the one due: starts the new
// state's clips, then turns the swing IK on or off, over ikTransitionTime for a state that blends it.
// - The pre-shot is IGSKA_TEE_PRESHOT for a male golfer on the tee, in a wind (unless
//   OPTION_NO_WINDY_TEE_PRESHOT is on) or one time in ten with a driver.
// - CHARANIM_STAND goes to the end, or the start, of the clip before when that leaves the golfer standing.
// - CHARANIM_HOLD_END starts no clip: the golfer sways about the last pose (SKATime_Idle).
void CharacterState_UpdateSKAState(Character* pCharacter) {
    f32 ikTransitionTime = 0.25f;
    u8 bEnableIK = 0;
    u8 bTrasitionIK = 0;
    u8 reset;
    int oldShotType;
    u8 bFromOtherState;
    eIGSkaStates stateID;
    int type;
    int i;

    if (pCharacter->anim.nTransitionState != CHARANIM_NONE &&
        pCharacter->anim.fTime >= pCharacter->anim.fTransitionTime) {
        pCharacter->nTargetState = pCharacter->anim.nTransitionState;
        pCharacter->uSKAFlags |= CHARSTATE_CHANGE_WAITING;
    }
    if (!(pCharacter->uSKAFlags & CHARSTATE_CHANGE_WAITING)) return;
    switch (pCharacter->nTargetState) {
    case CHARANIM_PRESHOT:
        stateID = IGSKA_PRESHOT;
        if (gPlayers[pCharacter->nPlayer].ball.nLie == LIE_TEE_e &&
            gSession.options.aOptionFlags[OPTION_NO_WINDY_TEE_PRESHOT] == 0 &&
            gSession.options.nWind >= WIND_LIGHT && pCharacter->nSlot == ANIM_SLOT_MALE) {
            stateID = IGSKA_TEE_PRESHOT;
        } else if (gPlayers[pCharacter->nPlayer].ball.nLie == LIE_TEE_e &&
                   gPlayers[pCharacter->nPlayer].club >= CLUB_DRIVER1_e &&
                   gPlayers[pCharacter->nPlayer].club <= CLUB_DRIVER6_e &&
                   Misc_RandFunc(RANDOM_PRESENTATION) % 100 < 10 && pCharacter->nSlot == ANIM_SLOT_MALE) {
            stateID = IGSKA_TEE_PRESHOT;
        }
        CharacterState_AddSKABlendData(pCharacter, 1, stateID, SKABlender_BlendLinear, 1,
                                       CHARANIM_STAND, ANIMTIME_END,
                                       ANIMTIME_START, ANIMTIME_END, 0.0f, ANIMTIME_END);
        break;
    case CHARANIM_DROP_BALL:
        CharacterState_AddSKABlendData(pCharacter, 1, IGSKA_DROP_BALL, SKABlender_BlendLinear, 1,
                                       CHARANIM_NONE, ANIMTIME_END,
                                       ANIMTIME_START, ANIMTIME_END, 0.0f, ANIMTIME_END);
        Character_PlaceFeetOnGround(pCharacter);
        break;
    case CHARANIM_STAND:
        switch (pCharacter->nCurState) {
        case CHARANIM_ADDRESS_TO_STAND:
        case CHARANIM_PRESHOT:
            SKATime_SetTime(&pCharacter->anim, ANIMTIME_END);
            CharacterState_SetTransition(&pCharacter->anim, CHARANIM_NONE, ANIMTIME_END);
            break;
        case CHARANIM_STAND_TO_ADDRESS:
            SKATime_SetTime(&pCharacter->anim, ANIMTIME_START);
            CharacterState_SetTransition(&pCharacter->anim, CHARANIM_NONE, ANIMTIME_END);
            break;
        default:
            CharacterState_AddSKABlendData(pCharacter, 1, IGSKA_PRESHOT, SKABlender_BlendLinear, 1,
                                           CHARANIM_NONE, ANIMTIME_END,
                                           ANIMTIME_START, ANIMTIME_END, 0.0f, ANIMTIME_END);
            SKATime_SetTime(&pCharacter->anim, ANIMTIME_END);
            break;
        }
        break;
    case CHARANIM_STAND_TO_ADDRESS:
        reset = 0;
        if (pCharacter->nCurState != CHARANIM_STAND) {
            reset = 1;
        }
        CharacterState_AddSKABlendData(pCharacter, reset, IGSKA_STAND_TO_ADDRESS, SKABlender_BlendLinear, 1,
                                       CHARANIM_ADDRESS, ANIMTIME_END,
                                       ANIMTIME_START, ANIMTIME_END, 0.0f, ANIMTIME_END);
        break;
    case CHARANIM_ADDRESS_TO_STAND:
        reset = 0;
        if (pCharacter->nCurState != CHARANIM_ADDRESS) {
            reset = 1;
        }
        CharacterState_AddSKABlendData(pCharacter, reset, IGSKA_ADDRESS_TO_STAND, SKABlender_BlendLinear, 1,
                                       CHARANIM_STAND, ANIMTIME_NOW,
                                       ANIMTIME_START, ANIMTIME_END, 0.0f, ANIMTIME_END);
        break;
    case CHARANIM_ADDRESS: {
        f32 dt;

        reset = 0;
        dt = 0.0f;
        if (pCharacter->uCharFlags & CHARACTER_CLUB_CHANGED) {
            pCharacter->uCharFlags &= ~CHARACTER_CLUB_CHANGED;
            switch (pCharacter->nCurState) {
            case CHARANIM_BACKSWING:
                SKABlender_ClampT1(&pCharacter->blend, &pCharacter->anim, pCharacter->anim.fTime);
                dt = 0.35f;
                break;
            case CHARANIM_ADDRESS:
                SKABlender_ClampT1(&pCharacter->blend, &pCharacter->anim, 0.25f + pCharacter->anim.fTime);
                dt = 0.0f;
                break;
            default:
                reset = 1;
                break;
            }
            stateID = CharacterState_ResetFidgetState(pCharacter);
        } else {
            switch (pCharacter->nCurState) {
            case CHARANIM_BACKSWING:
                SKABlender_ClampT1(&pCharacter->blend, &pCharacter->anim, pCharacter->anim.fTime);
                dt = 0.35f;
                break;
            case CHARANIM_PRESHOT:
            case CHARANIM_STAND_TO_ADDRESS:
            case CHARANIM_ADDRESS:
                break;
            case CHARANIM_STAND:
            case CHARANIM_ADDRESS_TO_STAND:
            default:
                reset = 1;
                break;
            }
            stateID = CharacterState_UpdateFidgetState(pCharacter);
        }
        CharacterState_AddSKABlendData(pCharacter, reset, stateID, SKABlender_BlendLinear, 1,
                                       CHARANIM_ADDRESS, ANIMTIME_NOW,
                                       ANIMTIME_START, ANIMTIME_END, dt, ANIMTIME_END);
        bEnableIK = CharacterState_IsNotFidgeting(pCharacter);
        bTrasitionIK = 1;
        pCharacter->anim.fTransitionTime -= 1.0f;
        break;
    }
    case CHARANIM_BACKSWING:
        reset = 0;
        switch (pCharacter->nCurState) {
        case CHARANIM_ADDRESS:
            SKABlender_ClampT1(&pCharacter->blend, &pCharacter->anim, 0.25f + pCharacter->anim.fTime);
            break;
        default:
            reset = 1;
            break;
        }
        CharacterState_AddSKABlendData(pCharacter, reset, IGSKA_SWING, SKABlender_BlendLinear, 1,
                                       CHARANIM_NONE, ANIMTIME_NOW,
                                       ANIMTIME_BACKSWING_START, ANIMTIME_BACKSWING_END, 0.0f, ANIMTIME_END);
        bEnableIK = 1;
        bTrasitionIK = 1;
        CharacterState_SetTransition(&pCharacter->morphAnim, CHARMORPH_NONE, 0.0f);
        if (gSession.nGameType == GAMESTATE_IG_PLAY_HOLE) {
            pCharacter->nMorphCurState = CHARMORPH_NONE;
            pCharacter->nMorphTargetState = CHARMORPH_NONE;
            CharacterState_SetMorphState(pCharacter, CHARMORPH_RANDOM_0);
        }
        break;
    case CHARANIM_DOWNSWING: {
        f32 dt;

        reset = 0;
        switch (pCharacter->nCurState) {
        case CHARANIM_BACKSWING:
            dt = pCharacter->swingTop.fDownswingLag;
            break;
        default:
            reset = 1;
            dt = 0.0f;
            break;
        }
        pCharacter->anim.uFlags &= ~SKATIME_BACKWARD;
        SKABlender_ClampT1(&pCharacter->blend, &pCharacter->anim, pCharacter->anim.fTime);
        CharacterState_AddSKABlendData(pCharacter, reset, IGSKA_SWING, SKABlender_BlendLinear, 1,
                                       CHARANIM_HOLD_END, ANIMTIME_NOW,
                                       ANIMTIME_SWING_TOP, ANIMTIME_END, dt, ANIMTIME_END);
        bEnableIK = 1;
        break;
    }
    case CHARANIM_WATCH_BALL:
        // its clips are kept by where the ball lies, not by the shot: key 6 on the tee, 0 elsewhere
        oldShotType = pCharacter->nClipKey;
        if (gPlayers[pCharacter->nPlayer].ball.nLie == LIE_TEE_e) {
            pCharacter->nClipKey = 6;
        } else {
            pCharacter->nClipKey = 0;
        }
        switch (pCharacter->nCurState) {
        case CHARANIM_DOWNSWING:
            reset = 1;
            break;
        default:
            reset = 1;
            break;
        }
        CharacterState_AddSKABlendData(pCharacter, reset, IGSKA_WATCH_BALL, SKABlender_BlendLinear, 1,
                                       CHARANIM_HOLD_END, ANIMTIME_NOW,
                                       ANIMTIME_START, ANIMTIME_END, 0.0f, ANIMTIME_END);
        pCharacter->nClipKey = oldShotType;
        bEnableIK = 0;
        break;
    case CHARANIM_HOLD_END:
        pCharacter->anim.uFlags &= ~SKATIME_HELD;
        pCharacter->anim.uFlags |= SKATIME_BACKWARD;
        pCharacter->anim.fIdleClock = 0.0f;
        pCharacter->anim.fIdleCenter = pCharacter->anim.fTime;
        CharacterState_SetTransition(&pCharacter->anim, CHARANIM_NONE, ANIMTIME_END);
        if (pCharacter->nClubClass == CLUBCLASS_PUTTER) {
            bTrasitionIK = 1;
            ikTransitionTime = 0.5f;
        }
        for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
            if (gPlayers[i].pCharacterAnim == pCharacter) {
                EVENT_Trigger(i, kEventID_SwingDone, NULL, 0);
                break;
            }
        }
        break;
    case CHARANIM_REACTION:
        bFromOtherState = 0;
        type = CharacterState_UpdateGameEmotionState(pCharacter);
        switch (type) {
        case POSTSHOTANIM_EARLY_GOOD:
        case POSTSHOTANIM_EARLY_BAD:
            stateID = IGSKA_REACTION_2;
            break;
        default:
            stateID = IGSKA_REACTION;
            break;
        }
        switch (pCharacter->nCurState) {
        case CHARANIM_DOWNSWING:
        case CHARANIM_HOLD_END:
        case CHARANIM_WATCH_BALL:
            break;
        default:
            bFromOtherState = 1;
            break;
        }
        pCharacter->anim.uFlags &= ~SKATIME_BACKWARD;
        if (bFromOtherState || pCharacter->nClubClass != CLUBCLASS_PUTTER) {
            CharacterState_AddSKABlendData(pCharacter, 1, IGSKA_REACTION, SKABlender_BlendLinear, 1,
                                           CHARANIM_NONE, ANIMTIME_NOW,
                                           ANIMTIME_START, ANIMTIME_END, 0.0f, ANIMTIME_END);
        } else {
            SKABlender_ClampT1(&pCharacter->blend, &pCharacter->anim, pCharacter->anim.fTime);
            CharacterState_AddSKABlendData(pCharacter, bFromOtherState, stateID, SKABlender_BlendLinear, 1,
                                           CHARANIM_NONE, ANIMTIME_NOW,
                                           ANIMTIME_START, ANIMTIME_END, 0.5f, ANIMTIME_END);
            bTrasitionIK = 1;
            ikTransitionTime = 0.1f;
            pCharacter->anim.fTime += 0.0001f;
        }
        break;
    case CHARANIM_TAP_IN:
        CharacterState_SetTapInState(pCharacter);
        bTrasitionIK = 1;
        break;
    case CHARANIM_REMOVE_BALL:
        CharacterState_UpdateGameEmotionState(pCharacter);
        CharacterState_AddSKABlendData(pCharacter, 1, IGSKA_REMOVE_BALL, SKABlender_BlendLinear, 1,
                                       CHARANIM_NONE, ANIMTIME_END,
                                       ANIMTIME_START, ANIMTIME_END, 0.0f, ANIMTIME_END);
        break;
    }
    if (bTrasitionIK) {
        SKEL_TransitionIK(pCharacter->pModel->pSkel, !bEnableIK, ikTransitionTime);
    } else if (bEnableIK) {
        SKEL_SetIKSolutionWeight(pCharacter->pModel->pSkel, 1.0f);
    } else {
        SKEL_SetIKSolutionWeight(pCharacter->pModel->pSkel, 0.0f);
    }
    pCharacter->nCurState = pCharacter->nTargetState;
    pCharacter->uSKAFlags &= ~CHARSTATE_CHANGE_WAITING;
    if (pCharacter->nGroup != IGSKA_FIDGET) {
        pCharacter->bFidgeting = 0;
        pCharacter->uCharFlags &= ~CHARACTER_FAST_ANIM;
    }
}

// Changes the face's state when a change is waiting or the player has reached the one due. A random state
// blends in a library of its group over half a second, and starts another half a second before that one
// ends; it is dropped unless the golfer is swinging and no clip's own library plays. During a hole
// CHARMORPH_ENDED asks for the emotion's state (kEventID_PlayerEmotionUpdated), and stays waiting.
void CharacterState_UpdateMorphState(Character* pCharacter) {
    MtaLib* pLib;

    if (pCharacter->morphAnim.nTransitionState != CHARMORPH_NONE &&
        pCharacter->morphAnim.fTime >= pCharacter->morphAnim.fTransitionTime) {
        pCharacter->nMorphTargetState = pCharacter->morphAnim.nTransitionState;
        pCharacter->uMorphFlags |= CHARSTATE_CHANGE_WAITING;
    }
    if (!(pCharacter->uMorphFlags & CHARSTATE_CHANGE_WAITING)) return;
    switch (pCharacter->nMorphTargetState) {
    case CHARMORPH_ENDED:
        CharacterState_SetTransition(&pCharacter->morphAnim, CHARMORPH_NONE, 0.0f);
        if (gSession.nGameType == GAMESTATE_IG_PLAY_HOLE) {
            EVENT_Trigger(pCharacter->nPlayer, kEventID_PlayerEmotionUpdated, NULL, -1);
            pCharacter->nMorphCurState = CHARMORPH_ENDED;
            return;
        }
        break;
    case CHARMORPH_RANDOM_1:
        if (pCharacter->nMorphCurState == CHARMORPH_CLIP ||
            (pCharacter->nCurState != CHARANIM_BACKSWING && pCharacter->nCurState != CHARANIM_DOWNSWING)) {
            goto done;
        }
        pLib = Character_GetRandomMtaLib(pCharacter, 1, -1);
        SKABlender_ClampT1(&pCharacter->morphBlend, &pCharacter->morphAnim,
                           0.5f + pCharacter->morphAnim.fTime);
        CharacterState_AddMorphBlendData(pCharacter, pLib, 0, 1, SKABlender_BlendLinear, 1,
                                         CHARMORPH_RANDOM_1, ANIMTIME_NOW,
                                         ANIMTIME_START, ANIMTIME_END, 0.0f, ANIMTIME_END);
        pCharacter->morphAnim.fTransitionTime -= 0.5f;
        break;
    case CHARMORPH_RANDOM_2:
        if (pCharacter->nMorphCurState == CHARMORPH_CLIP ||
            (pCharacter->nCurState != CHARANIM_BACKSWING && pCharacter->nCurState != CHARANIM_DOWNSWING)) {
            goto done;
        }
        SKABlender_ClampT1(&pCharacter->morphBlend, &pCharacter->morphAnim,
                           0.5f + pCharacter->morphAnim.fTime);
        pLib = Character_GetRandomMtaLib(pCharacter, 2, -1);
        CharacterState_AddMorphBlendData(pCharacter, pLib, 0, 2, SKABlender_BlendLinear, 1,
                                         CHARMORPH_RANDOM_2, ANIMTIME_NOW,
                                         ANIMTIME_START, ANIMTIME_END, 0.0f, ANIMTIME_END);
        pCharacter->morphAnim.fTransitionTime -= 0.5f;
        break;
    case CHARMORPH_RANDOM_0:
        if (pCharacter->nMorphCurState == CHARMORPH_CLIP ||
            (pCharacter->nCurState != CHARANIM_BACKSWING && pCharacter->nCurState != CHARANIM_DOWNSWING)) {
            goto done;
        }
        SKABlender_ClampT1(&pCharacter->morphBlend, &pCharacter->morphAnim,
                           0.5f + pCharacter->morphAnim.fTime);
        pLib = Character_GetRandomMtaLib(pCharacter, 0, -1);
        CharacterState_AddMorphBlendData(pCharacter, pLib, 0, 0, SKABlender_BlendLinear, 1,
                                         CHARMORPH_RANDOM_0, ANIMTIME_NOW,
                                         ANIMTIME_START, ANIMTIME_END, 0.0f, ANIMTIME_END);
        pCharacter->morphAnim.fTransitionTime -= 0.5f;
        break;
    }
    pCharacter->nMorphCurState = pCharacter->nMorphTargetState;
done:
    pCharacter->uMorphFlags &= ~CHARSTATE_CHANGE_WAITING;
}

// Despite its name, a time in the swing clip: halfway from the backswing's end to the ball hit
// (ANIMTIME_HALFWAY_TO_HIT).
static f32 CharacterState_GetLastSKAStateID(Character* pCharacter) {
    f32 fTime  = SKA_GetTagTime(pCharacter->pBlend, SKATAG_BALL_HIT);
    f32 fStart = pCharacter->pBlend->pSwingProfile->fEndTime;
    fTime = (fTime - fStart) / 2.0f + fStart;
    return fTime;
}
