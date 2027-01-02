// CharAnim.c: the golfer's animation states. Each body state (Character.nTargetState) plays
// a clip group on the first animation player (CharacterState_UpdateSKAState,
// CharacterState_AddSKABlendData: the swing, the idle and its fidgets, the reactions, the tap-in);
// the second player (Character.morphAnim) plays morph libraries (MtaLib, each track a morph weight)
// the same way, from a clip's own library or at random from a 'MAL ' bank while the golfer swings.

#include "golfer.h"
#include "game.h"
#include "engine.h"
#include "charstate.h"
#include "frontend/fe.h"
#include "game/save.h"

static void CharacterState_AddMorphBlendData(Character* pChar, MtaLib* pLib, u8 bReset, int nGroup,
                                             SKABlendFn pfnBlend, int bFreeASAP, int nTransitionState,
                                             f32 fStart, f32 fFrom, f32 fTo, f32 fOffset,
                                             f32 fTransitionTime);
static s8  GET_AMBIENT_FIDGET_COUNT(void);
static s32 GET_IDLE_FIDGET_COUNT(void);
static int CharacterState_UpdateGameEmotionState(Character* pChar);
static f32 CharacterState_GetLastSKAStateID(Character* pChar);

// SKALIB_InitModule clears the first byte; nothing else uses it.
u8 gAnimLibClearedBuffer[0xC8];

// fake match: stands in for a function the original linker stripped, whose 1.0f still opens the
// file's constants; its body is unknown.
static f32 CharAnim_StrippedFn(f32 x) {
    return x + 1.0f;
}

// Ask for body state nState (CharacterAnimStateE): CharacterState_UpdateSKAState changes to it on the
// next update, and the animation player runs again if it was held or paused.
void CharacterState_SetSKAState(Character* pChar, int nState) {
    if (pChar != NULL && nState != CHARANIM_IGNORED && nState != pChar->nTargetState) {
        pChar->nTargetState = nState;
        pChar->uSKAFlags |= CHARSTATE_CHANGE_WAITING;
        pChar->anim.uFlags &= ~(SKATIME_HELD | SKATIME_PAUSED);
    }
}

// The body state playing, -1 without a character.
int CharacterState_GetCurrentSKAState(Character* pChar) {
    if (pChar == NULL) {
        return -1;
    }
    return pChar->nCurState;
}

// The body state wanted, -1 without a character.
int CharacterState_GetTargetSKAState(Character* pChar) {
    if (pChar == NULL) {
        return -1;
    }
    return pChar->nTargetState;
}

// Ask for morph state nState (CHARMORPH_): CharacterState_UpdateMorphState changes to it.
void CharacterState_SetMorphState(Character* pChar, int nState) {
    if (pChar != NULL && nState != pChar->nMorphTargetState) {
        pChar->nMorphTargetState = nState;
        pChar->uMorphFlags |= CHARSTATE_CHANGE_WAITING;
    }
}

// Forget the body's state and any change waiting; the clip playing goes on.
void CharacterState_ResetSKAState(Character* pChar) {
    if (pChar != NULL) {
        pChar->nCurState = CHARANIM_NONE;
        pChar->nTargetState = CHARANIM_NONE;
        pChar->uSKAFlags &= ~CHARSTATE_CHANGE_WAITING;
    }
}

// Stop the morph animations (the second player, morphAnim, and its tree morphBlend): its current
// and target states, its waiting change and its queued transition are cleared. With bReset the tree
// is given back and set up again as an empty blend node. In the menus (GAMESTATE_FE_RUN) the created
// golfer's slider values are applied to the tree again.
void CharacterState_ResetMorphState(Character* pChar, u8 bReset) {
    TSKABlendData* pNode;

    if (pChar == NULL) return;
    pChar->nMorphCurState = CHARMORPH_NONE;
    pChar->nMorphTargetState = CHARMORPH_NONE;
    pChar->uMorphFlags &= ~CHARSTATE_CHANGE_WAITING;
    CharacterState_SetTransition(&pChar->morphAnim, CHARMORPH_NONE, 0.0f);
    if (bReset) {
        pNode = &pChar->morphBlend;
        SKABlendData_Shutdown(&pNode, 0);
        SKABlendData_Init(&pNode, SKABLENDTYPE_BLENDER, SKABLENDFORMAT_MORPHS, SKABlender_BlendLinear, 1);
        SKABlender_SetBlender(pNode, SKABlender_BlendLinear, 0.5f);
    }
    if (gSession.nGameType == GAMESTATE_FE_RUN && pChar->pSliderDefs != NULL) {
        CharSlider_UpdateCharacterBasedOnSliderValues(pChar->pSliderDefs, pChar->pModel, pChar->pSkin,
                                                      sizeof(FE_GetCurrentProfile()->choices.aSliders),
                                                      FE_GetCurrentProfile()->choices.aSliders,
                                                      &pChar->morphBlend);
    }
}

// Queue the player's transition: state nState starts once the player's time reaches fTime ((0,
// 0.0): none). CharacterState_UpdateSKAState (the body) and CharacterState_UpdateMorphState (the
// morph player) make the change.
void CharacterState_SetTransition(TSKATime* pTime, s32 nState, f32 fTime) {
    pTime->nTransitionState = nState;
    pTime->fTransitionTime = fTime;
}

// Work out how a clip is blended in, into pInfo. Its fTagTime is the ball hit for fFrom
// ANIMTIME_SWING_TOP only, else fTo. fFrom and fTo may be markers: ANIMTIME_LAST_KEY and
// ANIMTIME_FIRST_KEY take the clip's pSwingProfile last and first key times,
// ANIMTIME_HALFWAY_TO_HIT (fFrom) CharacterState_GetLastSKAStateID, ANIMTIME_SWING_TOP (fFrom)
// swingTop.fDownswingTime, first cutting the body's tree off at its time (SKABlender_ClampT1);
// other negatives take 0 and the clip's length. fStart ANIMTIME_END starts the window at the tree's
// end. With pPrev, the window starts with the previous one and is scaled so its span up to the ball
// hit matches the previous one's. The result is the window's length on the clock.
static f32 SKABlend_CalculateBlendInfo(Character* pChar, TSKABlendInfo* pPrev, TSkeletonAnimation* pClip,
                                       TSKABlendInfo* pInfo, f32 fFrom, f32 fTo, f32 fStart, f32 fOffset) {
    pInfo->fTagTime = -1.0f;
    if (pClip->pSwingProfile != NULL) {
        if (ANIMTIME_LAST_KEY == fFrom) {
            pInfo->fFrom = pClip->pSwingProfile->fEndTime;
        } else if (ANIMTIME_FIRST_KEY == fFrom) {
            pInfo->fFrom = pClip->pSwingProfile->fStartTime;
        } else if (ANIMTIME_HALFWAY_TO_HIT == fFrom) {
            pInfo->fFrom = CharacterState_GetLastSKAStateID(pChar);
        } else if (ANIMTIME_SWING_TOP == fFrom) {
            pInfo->fFrom = pChar->swingTop.fDownswingTime;
            pInfo->fTagTime = SKA_GetTagTime(pClip, SKATAG_BALL_HIT);
            SKABlender_ClampT1(&pChar->blend, &pChar->anim, pChar->anim.fTime);
        } else if (fFrom < 0.0f) {
            pInfo->fFrom = 0.0f;
        }
        if (ANIMTIME_LAST_KEY == fTo) {
            pInfo->fTo = pClip->pSwingProfile->fEndTime;
        } else if (ANIMTIME_FIRST_KEY == fTo) {
            pInfo->fTo = pClip->pSwingProfile->fStartTime;
        } else if (fTo < 0.0f) {
            pInfo->fTo = pClip->fDuration;
        }
    } else {
        if (fFrom < 0.0f) {
            pInfo->fFrom = 0.0f;
        }
        if (fTo < 0.0f) {
            pInfo->fTo = pClip->fDuration;
        }
    }
    if (pInfo->fTagTime < 0.0f) {
        pInfo->fTagTime = pInfo->fTo;
    }
    if (ANIMTIME_END == fStart) {
        pInfo->fStart = fOffset + SKABlender_GetEndTime(&pChar->blend);
    } else {
        pInfo->fStart = fStart + fOffset;
    }
    pInfo->fOffset = fOffset;
    if (pPrev != NULL) {
        f32 fRatio = (pPrev->fTagTime - pPrev->fFrom) / (pInfo->fTagTime - pInfo->fFrom);
        pInfo->fStart = pPrev->fStart;
        pInfo->fEnd = fRatio * (pInfo->fTo - pInfo->fFrom) + pInfo->fStart;
    } else {
        pInfo->fEnd = pInfo->fStart + (pInfo->fTo - pInfo->fFrom);
    }
    return pInfo->fEnd - pInfo->fStart;
}

// Play clip group nGroup (eIGSkaStates) on the golfer's body; nothing at style -1. The clip is
// pBlend again for fFrom ANIMTIME_SWING_TOP, the one kept for the reactions, IGSKA_REMOVE_BALL and
// IGSKA_TAP_IN, or else Char_SetClip's pick (in a lesson, IGSKA_PRESHOT by the lesson's name). The
// putting clip "gplptt12" first turns the root bone square to the ground under the golfer. With
// bReset the blend tree starts over. The window comes from SKABlend_CalculateBlendInfo (fStart
// ANIMTIME_NOW: the player's time now). The transition to nTransitionState comes at fTransitionTime
// (ANIMTIME_NOW the player's time, ANIMTIME_END the tree's end, ANIMTIME_START its start) plus a
// negative fOffset. A clip with its own morph library (pMtaLib) starts that too
// (CharacterState_PlayClipMorphs).
void CharacterState_AddSKABlendData(Character* pChar, u8 bReset, int nGroup, SKABlendFn pfnBlend,
                                    int bFreeASAP, int nTransitionState, f32 fStart, f32 fFrom,
                                    f32 fTo, f32 fOffset, f32 fTransitionTime) {
    TSKABlendData* pNode;
    TSKABlendData* pNew;
    TSKABlendInfo aInfo[3];     // only the first is used
    f32 m[4][4];
    f32 vNormal[4];
    TSkeletonAnimation* pClip;
    char* pName;
    TGD_TerrainInfo* pCourse;
    f32 fDelay;

    if (pChar->nStyle == -1) return;
    pNode = &pChar->blend;
    pNew = NULL;
    pChar->uCharFlags &= ~CHARACTER_STANCE_ON_SLOPE;
    pChar->nGroup = nGroup;
    pChar->anim.uFlags &= SKATIME_EASE_IN | SKATIME_EASE_OUT | SKATIME_UNUSED_800;
    if (ANIMTIME_SWING_TOP == fFrom && pChar->pBlend != NULL) {
        pClip = pChar->pBlend;
    } else {
        if ((nGroup == IGSKA_REACTION || nGroup == IGSKA_REACTION_2 || nGroup == IGSKA_REMOVE_BALL) &&
            pChar->pReactionClip != NULL) {
            pClip = pChar->pReactionClip;
        } else if (nGroup == IGSKA_TAP_IN && pChar->pTapInClip != NULL) {
            pClip = pChar->pTapInClip;
        } else {
            pName = NULL;
            if (Lessons_IsRunning() && nGroup == IGSKA_PRESHOT) {
                pName = Lessons_GetAnimName();
            }
            pClip = Char_SetClip(pChar, nGroup, pChar->nStyle, pName);
            if (nGroup == IGSKA_REACTION || nGroup == IGSKA_REACTION_2 || nGroup == IGSKA_REMOVE_BALL) {
                pChar->pReactionClip = pClip;
            } else if (nGroup == IGSKA_TAP_IN) {
                pChar->pTapInClip = pClip;
            }
        }
        if (strcmp(pClip->szName, "gplptt12") == 0 && (pCourse = Ter_GetTGD()) != NULL &&
            Ter_GetSupportingGroundNormal(pCourse, pChar->pModel->pMatrices[0][3], vNormal)) {
            LLMath_CopyVec(pChar->vAvgGroundNormal, m[1]);
            vec4flt_CrossProduct(pChar->pModel->pMatrices[0][0], pChar->vAvgGroundNormal, m[2]);
            LLMath_Normalize3(m[2], m[2]);
            vec4flt_CrossProduct(pChar->vAvgGroundNormal, m[2], m[0]);
            m[0][3] = 0.0f;
            m[1][3] = 0.0f;
            m[2][3] = 0.0f;
            m[3][3] = 1.0f;
            LLMath_CopyMat34(m, pChar->pModel->pMatrices[0]);
            Quat_BuildFromMatrix(m, pChar->pModel->pBones->qLocalRot);
            pChar->uCharFlags |= CHARACTER_STANCE_ON_SLOPE;
        }
        strcpy(pChar->szLastClip, pClip->szName);
        EVENT_Trigger(pChar->nPlayer, 0x48, NULL, nGroup);
        if (pClip->pSwingProfile != NULL) {
            pChar->pBlend = pClip;
        } else {
            pChar->pBlend = NULL;
        }
    }
    if (Character_IsGolfer(pChar)) {
        Character_UpdateClubAttachment(pChar, pClip);
    }
    if (bReset) {
        pChar->anim.fTime = 0.0f;
        SKABlendData_Shutdown(&pNode, 0);
        SKABlendData_Init(&pNode, SKABLENDTYPE_BLENDER, pNode->nFormat, pfnBlend, bFreeASAP);
        DynChain_Reset(pChar->pModel->pPonytailChain, pChar->pModel);
        DynChain_Reset(pChar->pModel->pRightChestChain, pChar->pModel);
        DynChain_Reset(pChar->pModel->pLeftChestChain, pChar->pModel);
    }
    if (ANIMTIME_NOW == fStart) {
        fStart = pChar->anim.fTime;
    }
    SKABlend_CalculateBlendInfo(pChar, NULL, pClip, aInfo, fFrom, fTo, fStart, fOffset);
    fDelay = fOffset + (pChar->anim.fEnd - pChar->anim.fTime);
    Character_InitSKATags(pChar, pClip, aInfo[0].fStart - aInfo[0].fFrom);
    pNew = NULL;
    SKABlendData_Init(&pNew, SKABLENDTYPE_CHANNEL, pNode->nFormat, pfnBlend, bFreeASAP);
    SKAChannel_SetChannel(&pChar->blend, pNew, pClip, 1.0f);
    SKABlender_AddBlenderData(pChar, pNew, &pNode, aInfo, pfnBlend, bFreeASAP);
    pChar->anim.nUnread1 = 0;
    pChar->anim.nPlays = 1;
    pChar->anim.fStart = pNode->fStart;
    pChar->anim.fEnd = pNode->fEnd;
    if (ANIMTIME_NOW == fTransitionTime) {
        fTransitionTime = pChar->anim.fTime;
    } else if (ANIMTIME_END == fTransitionTime) {
        fTransitionTime = pNode->fEnd;
    } else if (ANIMTIME_START == fTransitionTime) {
        fTransitionTime = pNode->fStart;
    }
    if (fOffset < 0.0f) {
        fTransitionTime += fOffset;
    }
    CharacterState_SetTransition(&pChar->anim, nTransitionState, fTransitionTime);
    pChar->pMorphLib = NULL;
    if (pClip != NULL && pClip->pMtaLib != NULL) {
        CharacterState_PlayClipMorphs(pChar, pClip->pMtaLib, bReset, fDelay);
    }
}

// Play pLib (a morph library: an item of a 'MAL ' bank, or a clip's pMtaLib) on the morph player
// (morphAnim, tree morphBlend) from fFrom to fTo, starting at fStart on the player's clock
// (ANIMTIME_NOW: its time now); negative fFrom and fTo mean 0 and the library's end. With bReset
// the tree starts over. The transition to nTransitionState comes at fTransitionTime (ANIMTIME_NOW
// the player's time, ANIMTIME_END the tree's end, ANIMTIME_START its start) plus a negative
// fOffset. In the menus (GAMESTATE_FE_RUN) the created golfer's slider values are applied again.
// nGroup is not used; every caller passes it (CharacterState_UpdateMorphState: the MAL group pLib
// came from).
static void CharacterState_AddMorphBlendData(Character* pChar, MtaLib* pLib, u8 bReset, int nGroup,
                                             SKABlendFn pfnBlend, int bFreeASAP, int nTransitionState,
                                             f32 fStart, f32 fFrom, f32 fTo, f32 fOffset,
                                             f32 fTransitionTime) {
    TSKABlendData* pNode = &pChar->morphBlend;
    TSKABlendData* pNew = NULL;
    TSKABlendInfo info;

    if (pLib == NULL) return;
    pChar->morphAnim.uFlags = 0;
    if (bReset) {
        pChar->morphAnim.fTime = 0.0f;
        SKABlendData_Shutdown(&pNode, 0);
        SKABlendData_Init(&pNode, SKABLENDTYPE_BLENDER, pNode->nFormat, pfnBlend, bFreeASAP);
    }
    if (ANIMTIME_NOW == fStart) {
        fStart = pChar->morphAnim.fTime;
    }
    if (fFrom < 0.0f) {
        fFrom = 0.0f;
    }
    if (fTo < 0.0f) {
        fTo = pLib->fDuration;
    }
    pNew = NULL;
    SKABlendData_Init(&pNew, SKABLENDTYPE_CHANNEL, pNode->nFormat, pfnBlend, bFreeASAP);
    SKAChannel_SetChannel(&pChar->morphBlend, pNew, pLib, 1.0f);
    info.fStart = fStart;
    info.fOffset = fOffset;
    info.fFrom = fFrom;
    info.fTo = fTo;
    info.fEnd = fStart + (fTo - fFrom);
    SKABlender_AddBlenderData(pChar, pNew, &pNode, &info, pfnBlend, bFreeASAP);
    pChar->morphAnim.nUnread1 = 0;
    pChar->morphAnim.nPlays = 1;
    pChar->morphAnim.fStart = pNode->fStart;
    pChar->morphAnim.fEnd = pNode->fEnd;
    if (ANIMTIME_NOW == fTransitionTime) {
        fTransitionTime = pChar->morphAnim.fTime;
    } else if (ANIMTIME_END == fTransitionTime) {
        fTransitionTime = pNode->fEnd;
    } else if (ANIMTIME_START == fTransitionTime) {
        fTransitionTime = pNode->fStart;
    }
    if (fOffset < 0.0f) {
        fTransitionTime += fOffset;
    }
    CharacterState_SetTransition(&pChar->morphAnim, nTransitionState, fTransitionTime);
    pChar->pMorphLib = pLib;
    if (gSession.nGameType == GAMESTATE_FE_RUN && pChar->pSliderDefs != NULL) {
        CharSlider_UpdateCharacterBasedOnSliderValues(pChar->pSliderDefs, pChar->pModel, pChar->pSkin,
                                                      sizeof(FE_GetCurrentProfile()->choices.aSliders),
                                                      FE_GetCurrentProfile()->choices.aSliders,
                                                      &pChar->morphBlend);
    }
}

// Play a body clip's own morph library pLib (TSkeletonAnimation.pMtaLib) on the morph player, to its end, in
// CHARMORPH_CLIP; CHARMORPH_ENDED follows at the end (0.95 earlier while the body is in
// CHARANIM_ADDRESS). Without
// bReset the morph tree is first cut off at fOffset past the player's time (SKABlender_ClampT1) so
// the library blends in; with it the tree starts over.
void CharacterState_PlayClipMorphs(Character* pChar, void* pLib, u8 bReset, f32 fOffset) {
    if (pLib == NULL) return;
    if (!bReset) {
        SKABlender_ClampT1(&pChar->morphBlend, &pChar->morphAnim, pChar->morphAnim.fTime + fOffset);
    }
    CharacterState_AddMorphBlendData(pChar, pLib, bReset, 0, SKABlender_BlendLinear, 1,
                                     CHARMORPH_ENDED, ANIMTIME_NOW,
                                     ANIMTIME_START, ANIMTIME_END, 0.0f, ANIMTIME_END);
    pChar->nMorphTargetState = CHARMORPH_CLIP;
    pChar->nMorphCurState = CHARMORPH_CLIP;
    pChar->uMorphFlags |= CHARSTATE_CHANGE_WAITING;
    if (pChar->nCurState == CHARANIM_ADDRESS) {
        pChar->morphAnim.fTransitionTime -= 0.95f;
    }
}

// Start the idle's fidget count over: GET_AMBIENT_FIDGET_COUNT ambient idles before the idle clip,
// and no idle or fidget pending. Returns the ambient idle's clip group.
s32 CharacterState_ResetFidgetState(Character* pChar) {
    pChar->nAmbientFidgets = GET_AMBIENT_FIDGET_COUNT();
    pChar->nIdleFidgets = 0;
    pChar->bFidgeting = 0;
    return IGSKA_AMBIENT_IDLE;
}

// A random count of 8 to 10: how many times the idle picks IGSKA_AMBIENT_IDLE before IGSKA_IDLE.
static s8 GET_AMBIENT_FIDGET_COUNT(void) {
    return Misc_RandFunc(RANDOM_PRESENTATION) % 3 + 8;
}

// Whether the golfer is not playing a fidget (bFidgeting): CHARANIM_ADDRESS keeps its IK on only
// then (CharacterState_UpdateSKAState, Character_SetupForShot).
u8 CharacterState_IsNotFidgeting(Character* pChar) {
    return pChar->bFidgeting != 1;
}

// The idle's clip group, picked each time CHARANIM_ADDRESS starts during a hole with the body already
// in it: IGSKA_AMBIENT_IDLE until nAmbientFidgets runs out, then IGSKA_IDLE until nIdleFidgets does
// (GET_IDLE_FIDGET_COUNT), then IGSKA_FIDGET (bFidgeting set) if the library has one for this style,
// club class and clip key that is not flagged 1. After the fidget, or without one, the count starts
// over, as it does coming from another state (CharacterState_ResetFidgetState). Outside a hole it is
// always IGSKA_AMBIENT_IDLE.
static s32 CharacterState_UpdateFidgetState(Character* pChar) {
    s32 nGroup;
    u32 uFlags;
    s32 nCount;
    int nClub;

    nGroup = IGSKA_AMBIENT_IDLE;
    if (gSession.nGameType != GAMESTATE_IG_PLAY_HOLE) return IGSKA_AMBIENT_IDLE;
    switch (pChar->nCurState) {
    case CHARANIM_ADDRESS:
        if (pChar->nAmbientFidgets > 0) {
            if (--pChar->nAmbientFidgets <= 0) {
                pChar->nAmbientFidgets = 0;
                pChar->nIdleFidgets = GET_IDLE_FIDGET_COUNT();
                nGroup = IGSKA_IDLE;
            } else {
                nGroup = IGSKA_AMBIENT_IDLE;
            }
        } else if (pChar->nIdleFidgets > 0) {
            if (--pChar->nIdleFidgets <= 0) {
                uFlags = 0;
                nCount = 0;
                pChar->nIdleFidgets = 0;
                if (pChar->pLib->groups[IGSKA_FIDGET] >= 0) {
                    nClub = pChar->nClubClass;
                    if (nClub == CLUBCLASS_FAIRWAY_WOOD) {
                        nClub = CLUBCLASS_DRIVER;
                    }
                    AnimLib_Find(pChar->pLib, IGSKA_FIDGET, pChar->nStyle, nClub, pChar->nClipKey,
                                 &nCount, &uFlags, NULL, NULL);
                    if (!(uFlags & 1)) {
                        pChar->bFidgeting = 1;
                        nGroup = IGSKA_FIDGET;
                        break;
                    }
                }
                pChar->bFidgeting = 0;
                pChar->nAmbientFidgets = GET_AMBIENT_FIDGET_COUNT();
                nGroup = IGSKA_AMBIENT_IDLE;
            } else {
                nGroup = IGSKA_IDLE;
            }
        } else if (pChar->bFidgeting > 0) {
            pChar->bFidgeting = 0;
            pChar->nAmbientFidgets = GET_AMBIENT_FIDGET_COUNT();
            nGroup = IGSKA_AMBIENT_IDLE;
        }
        break;
    default:
        nGroup = CharacterState_ResetFidgetState(pChar);
    }
    return nGroup;
}

// Draws a random number it does not use and returns 1: how many times IGSKA_IDLE plays before a
// fidget.
static s32 GET_IDLE_FIDGET_COUNT(void) {
    Misc_RandFunc(RANDOM_PRESENTATION);
    return 1;
}

// Set the golfer's emotion (the style his clips are
// picked with, Character_SetEmotion) from his player's reaction type (POSTSHOTANIM_) through a
// table, and return the type.
static int CharacterState_UpdateGameEmotionState(Character* pChar) {
    int aEmotion[POSTSHOTANIM_NUM_TYPES] = {5, 6, 7, 2, 1, 0, 3, 4, 5, 2};
    int nType = Emotion_GetPredictedEmotionAnimationType(pChar->nPlayer);
    Character_SetEmotion(pChar, aEmotion[nType]);
    return nType;
}

// The conceded tap-in: the style is the score the
// tap-in will give (under par 6, par 5, over par 2; the style-0 branch repeats the par test and can
// never be taken), then IGSKA_TAP_IN plays. Which clip that is comes from the golfer's animation
// library (AnimLib_Pick): the two standard tap-ins, plus the pool-cue tap-in for a few golfers.
void CharacterState_SetTapInState(Character* pChar) {
    int nScore;
    if (pChar == NULL) return;
    nScore = GameAnalysis_IsPuttFor(pChar->nPlayer);
    if (nScore < 0) {
        Character_SetEmotion(pChar, 6);
    } else if (nScore == 0) {
        Character_SetEmotion(pChar, 5);
    } else if (nScore == 0) {
        Character_SetEmotion(pChar, 0);
    } else {
        Character_SetEmotion(pChar, 2);
    }
    CharacterState_AddSKABlendData(pChar, 1, IGSKA_TAP_IN, SKABlender_BlendLinear, 1,
                                   CHARANIM_HOLD_END, ANIMTIME_END,
                                   ANIMTIME_START, ANIMTIME_END, 0.0f, ANIMTIME_END);
}

// The body's state change. Once the player's time reaches the queued transition (fTransitionTime),
// nTransitionState becomes the target; while a change is waiting the target's clip group plays:
// - the pre-shot is IGSKA_TEE_PRESHOT on the tee when the wind option is above calm and
//   OPTION_NO_WINDY_TEE_PRESHOT is off, or one time in ten with a driver; only the golfers
//   of the male slot have one
// - CHARANIM_STAND jumps to the end (or the start) of the clip already playing when it follows on
// - CHARANIM_HOLD_END starts no clip: the player sways about the time it stopped at
// - CHARANIM_WATCH_BALL looks its clip up with key 6 on the tee, 0 elsewhere.
// Then the skeleton's IK is turned on or off (blended over fIKTransitionTime where the state asks)
// and the target becomes the current state.
void CharacterState_UpdateSKAState(Character* pChar) {
    f32 fIKTransitionTime = 0.25f;
    u8 bEnableIK = 0;
    u8 bTransitionIK = 0;
    u8 bReset;
    int nOldClipKey;
    u8 bFromOtherState;
    int nGroup;
    int nType;
    int i;
    f32 fOffset;
    f32 fLag;

    if (pChar->anim.nTransitionState != CHARANIM_NONE && pChar->anim.fTime >= pChar->anim.fTransitionTime) {
        pChar->nTargetState = pChar->anim.nTransitionState;
        pChar->uSKAFlags |= CHARSTATE_CHANGE_WAITING;
    }
    if (!(pChar->uSKAFlags & CHARSTATE_CHANGE_WAITING)) return;
    switch (pChar->nTargetState) {
    case CHARANIM_PRESHOT:
        nGroup = IGSKA_PRESHOT;
        if (gPlayers[pChar->nPlayer].ball.nLie == LIE_TEE_e &&
            gSession.options.aOptionFlags[OPTION_NO_WINDY_TEE_PRESHOT] == 0 &&
            gSession.options.nWind >= WIND_LIGHT && pChar->nSlot == ANIM_SLOT_MALE) {
            nGroup = IGSKA_TEE_PRESHOT;
        } else if (gPlayers[pChar->nPlayer].ball.nLie == LIE_TEE_e &&
                   gPlayers[pChar->nPlayer].club >= CLUB_DRIVER1_e &&
                   gPlayers[pChar->nPlayer].club <= CLUB_DRIVER6_e &&
                   Misc_RandFunc(RANDOM_PRESENTATION) % 100 < 10 && pChar->nSlot == ANIM_SLOT_MALE) {
            nGroup = IGSKA_TEE_PRESHOT;
        }
        CharacterState_AddSKABlendData(pChar, 1, nGroup, SKABlender_BlendLinear, 1,
                                       CHARANIM_STAND, ANIMTIME_END,
                                       ANIMTIME_START, ANIMTIME_END, 0.0f, ANIMTIME_END);
        break;
    case CHARANIM_DROP_BALL:
        CharacterState_AddSKABlendData(pChar, 1, IGSKA_DROP_BALL, SKABlender_BlendLinear, 1,
                                       CHARANIM_NONE, ANIMTIME_END,
                                       ANIMTIME_START, ANIMTIME_END, 0.0f, ANIMTIME_END);
        Character_PlaceFeetOnGround(pChar);
        break;
    case CHARANIM_STAND:
        switch (pChar->nCurState) {
        case CHARANIM_ADDRESS_TO_STAND:
        case CHARANIM_PRESHOT:
            SKATime_SetTime(&pChar->anim, ANIMTIME_END);
            CharacterState_SetTransition(&pChar->anim, CHARANIM_NONE, ANIMTIME_END);
            break;
        case CHARANIM_STAND_TO_ADDRESS:
            SKATime_SetTime(&pChar->anim, ANIMTIME_START);
            CharacterState_SetTransition(&pChar->anim, CHARANIM_NONE, ANIMTIME_END);
            break;
        default:
            CharacterState_AddSKABlendData(pChar, 1, IGSKA_PRESHOT, SKABlender_BlendLinear, 1,
                                           CHARANIM_NONE, ANIMTIME_END,
                                           ANIMTIME_START, ANIMTIME_END, 0.0f, ANIMTIME_END);
            SKATime_SetTime(&pChar->anim, ANIMTIME_END);
            break;
        }
        break;
    case CHARANIM_STAND_TO_ADDRESS:
        bReset = 0;
        if (pChar->nCurState != CHARANIM_STAND) {
            bReset = 1;
        }
        CharacterState_AddSKABlendData(pChar, bReset, IGSKA_STAND_TO_ADDRESS, SKABlender_BlendLinear, 1,
                                       CHARANIM_ADDRESS, ANIMTIME_END,
                                       ANIMTIME_START, ANIMTIME_END, 0.0f, ANIMTIME_END);
        break;
    case CHARANIM_ADDRESS_TO_STAND:
        bReset = 0;
        if (pChar->nCurState != CHARANIM_ADDRESS) {
            bReset = 1;
        }
        CharacterState_AddSKABlendData(pChar, bReset, IGSKA_ADDRESS_TO_STAND, SKABlender_BlendLinear, 1,
                                       CHARANIM_STAND, ANIMTIME_NOW,
                                       ANIMTIME_START, ANIMTIME_END, 0.0f, ANIMTIME_END);
        break;
    case CHARANIM_ADDRESS:
        bReset = 0;
        fOffset = 0.0f;
        if (pChar->uCharFlags & CHARACTER_CLUB_CHANGED) {
            pChar->uCharFlags &= ~CHARACTER_CLUB_CHANGED;
            switch (pChar->nCurState) {
            case CHARANIM_BACKSWING:
                SKABlender_ClampT1(&pChar->blend, &pChar->anim, pChar->anim.fTime);
                fOffset = 0.35f;
                break;
            case CHARANIM_ADDRESS:
                SKABlender_ClampT1(&pChar->blend, &pChar->anim, 0.25f + pChar->anim.fTime);
                fOffset = 0.0f;
                break;
            default:
                bReset = 1;
                break;
            }
            nGroup = CharacterState_ResetFidgetState(pChar);
        } else {
            switch (pChar->nCurState) {
            case CHARANIM_BACKSWING:
                SKABlender_ClampT1(&pChar->blend, &pChar->anim, pChar->anim.fTime);
                fOffset = 0.35f;
                break;
            case CHARANIM_PRESHOT:
            case CHARANIM_STAND_TO_ADDRESS:
            case CHARANIM_ADDRESS:
                break;
            case CHARANIM_STAND:
            case CHARANIM_ADDRESS_TO_STAND:
            default:
                bReset = 1;
                break;
            }
            nGroup = CharacterState_UpdateFidgetState(pChar);
        }
        CharacterState_AddSKABlendData(pChar, bReset, nGroup, SKABlender_BlendLinear, 1,
                                       CHARANIM_ADDRESS, ANIMTIME_NOW,
                                       ANIMTIME_START, ANIMTIME_END, fOffset, ANIMTIME_END);
        bEnableIK = CharacterState_IsNotFidgeting(pChar);
        bTransitionIK = 1;
        pChar->anim.fTransitionTime -= 1.0f;
        break;
    case CHARANIM_BACKSWING:
        bReset = 0;
        switch (pChar->nCurState) {
        case CHARANIM_ADDRESS:
            SKABlender_ClampT1(&pChar->blend, &pChar->anim, 0.25f + pChar->anim.fTime);
            break;
        default:
            bReset = 1;
            break;
        }
        CharacterState_AddSKABlendData(pChar, bReset, IGSKA_SWING, SKABlender_BlendLinear, 1,
                                       CHARANIM_NONE, ANIMTIME_NOW,
                                       ANIMTIME_FIRST_KEY, ANIMTIME_LAST_KEY, 0.0f, ANIMTIME_END);
        bEnableIK = 1;
        bTransitionIK = 1;
        CharacterState_SetTransition(&pChar->morphAnim, CHARMORPH_NONE, 0.0f);
        if (gSession.nGameType == GAMESTATE_IG_PLAY_HOLE) {
            pChar->nMorphCurState = CHARMORPH_NONE;
            pChar->nMorphTargetState = CHARMORPH_NONE;
            CharacterState_SetMorphState(pChar, CHARMORPH_RANDOM_0);
        }
        break;
    case CHARANIM_DOWNSWING:
        bReset = 0;
        switch (pChar->nCurState) {
        case CHARANIM_BACKSWING:
            fLag = pChar->swingTop.fDownswingLag;
            break;
        default:
            bReset = 1;
            fLag = 0.0f;
            break;
        }
        pChar->anim.uFlags &= ~SKATIME_BACKWARD;
        SKABlender_ClampT1(&pChar->blend, &pChar->anim, pChar->anim.fTime);
        CharacterState_AddSKABlendData(pChar, bReset, IGSKA_SWING, SKABlender_BlendLinear, 1,
                                       CHARANIM_HOLD_END, ANIMTIME_NOW,
                                       ANIMTIME_SWING_TOP, ANIMTIME_END, fLag, ANIMTIME_END);
        bEnableIK = 1;
        break;
    case CHARANIM_WATCH_BALL:
        nOldClipKey = pChar->nClipKey;
        if (gPlayers[pChar->nPlayer].ball.nLie == LIE_TEE_e) {
            pChar->nClipKey = 6;
        } else {
            pChar->nClipKey = 0;
        }
        switch (pChar->nCurState) {
        case CHARANIM_DOWNSWING:
            bReset = 1;
            break;
        default:
            bReset = 1;
            break;
        }
        CharacterState_AddSKABlendData(pChar, bReset, IGSKA_WATCH_BALL, SKABlender_BlendLinear, 1,
                                       CHARANIM_HOLD_END, ANIMTIME_NOW,
                                       ANIMTIME_START, ANIMTIME_END, 0.0f, ANIMTIME_END);
        pChar->nClipKey = nOldClipKey;
        bEnableIK = 0;
        break;
    case CHARANIM_HOLD_END:
        pChar->anim.uFlags &= ~SKATIME_HELD;
        pChar->anim.uFlags |= SKATIME_BACKWARD;
        pChar->anim.fIdleClock = 0.0f;
        pChar->anim.fIdleCenter = pChar->anim.fTime;
        CharacterState_SetTransition(&pChar->anim, CHARANIM_NONE, ANIMTIME_END);
        if (pChar->nClubClass == CLUBCLASS_PUTTER) {
            bTransitionIK = 1;
            fIKTransitionTime = 0.5f;
        }
        for (i = 0; i < NUM_PLAYER_SLOTS; i++) {
            if (gPlayers[i].pCharacterAnim == pChar) {
                EVENT_Trigger(i, 0xB, NULL, 0);
                break;
            }
        }
        break;
    case CHARANIM_REACTION:
        bFromOtherState = 0;
        nType = CharacterState_UpdateGameEmotionState(pChar);
        switch (nType) {
        case POSTSHOTANIM_EARLY_GOOD:
        case POSTSHOTANIM_EARLY_BAD:
            nGroup = IGSKA_REACTION_2;
            break;
        default:
            nGroup = IGSKA_REACTION;
            break;
        }
        switch (pChar->nCurState) {
        case CHARANIM_DOWNSWING:
        case CHARANIM_HOLD_END:
        case CHARANIM_WATCH_BALL:
            break;
        default:
            bFromOtherState = 1;
            break;
        }
        pChar->anim.uFlags &= ~SKATIME_BACKWARD;
        if (bFromOtherState || pChar->nClubClass != CLUBCLASS_PUTTER) {
            CharacterState_AddSKABlendData(pChar, 1, IGSKA_REACTION, SKABlender_BlendLinear, 1,
                                           CHARANIM_NONE, ANIMTIME_NOW,
                                           ANIMTIME_START, ANIMTIME_END, 0.0f, ANIMTIME_END);
        } else {
            SKABlender_ClampT1(&pChar->blend, &pChar->anim, pChar->anim.fTime);
            CharacterState_AddSKABlendData(pChar, bFromOtherState, nGroup, SKABlender_BlendLinear, 1,
                                           CHARANIM_NONE, ANIMTIME_NOW,
                                           ANIMTIME_START, ANIMTIME_END, 0.5f, ANIMTIME_END);
            bTransitionIK = 1;
            fIKTransitionTime = 0.1f;
            pChar->anim.fTime += 0.0001f;
        }
        break;
    case CHARANIM_TAP_IN:
        CharacterState_SetTapInState(pChar);
        bTransitionIK = 1;
        break;
    case CHARANIM_REMOVE_BALL:
        CharacterState_UpdateGameEmotionState(pChar);
        CharacterState_AddSKABlendData(pChar, 1, IGSKA_REMOVE_BALL, SKABlender_BlendLinear, 1,
                                       CHARANIM_NONE, ANIMTIME_END,
                                       ANIMTIME_START, ANIMTIME_END, 0.0f, ANIMTIME_END);
        break;
    }
    if (bTransitionIK) {
        SKEL_TransitionIK(pChar->pModel->pSkel, !bEnableIK, fIKTransitionTime);
    } else if (bEnableIK) {
        SKEL_SetIKSolutionWeight(pChar->pModel->pSkel, 1.0f);
    } else {
        SKEL_SetIKSolutionWeight(pChar->pModel->pSkel, 0.0f);
    }
    pChar->nCurState = pChar->nTargetState;
    pChar->uSKAFlags &= ~CHARSTATE_CHANGE_WAITING;
    if (pChar->nGroup != IGSKA_FIDGET) {
        pChar->bFidgeting = 0;
        pChar->uCharFlags &= ~CHARACTER_FAST_ANIM;
    }
}

// The morph player's state change, as CharacterState_UpdateSKAState does for the body. The random
// states play a library of their 'MAL ' group, blended in over 0.5 and repeating 0.5 before its end,
// but only during the swing and while the morph player is not playing a clip's own library; otherwise
// the change is dropped. CHARMORPH_ENDED clears the queue; during a hole it signals event
// kEventID_PlayerEmotionUpdated and the change stays waiting.
void CharacterState_UpdateMorphState(Character* pChar) {
    MtaLib* pLib;

    if (pChar->morphAnim.nTransitionState != CHARMORPH_NONE &&
        pChar->morphAnim.fTime >= pChar->morphAnim.fTransitionTime) {
        pChar->nMorphTargetState = pChar->morphAnim.nTransitionState;
        pChar->uMorphFlags |= CHARSTATE_CHANGE_WAITING;
    }
    if (!(pChar->uMorphFlags & CHARSTATE_CHANGE_WAITING)) return;
    switch (pChar->nMorphTargetState) {
    case CHARMORPH_ENDED:
        CharacterState_SetTransition(&pChar->morphAnim, CHARMORPH_NONE, 0.0f);
        if (gSession.nGameType == GAMESTATE_IG_PLAY_HOLE) {
            EVENT_Trigger(pChar->nPlayer, kEventID_PlayerEmotionUpdated, NULL, -1);
            pChar->nMorphCurState = CHARMORPH_ENDED;
            return;
        }
        break;
    case CHARMORPH_RANDOM_1:
        if (pChar->nMorphCurState == CHARMORPH_CLIP ||
            (pChar->nCurState != CHARANIM_BACKSWING && pChar->nCurState != CHARANIM_DOWNSWING)) {
            goto skip;  // fake match: past the update, to the shared clear
        }
        pLib = Character_GetRandomMtaLib(pChar, 1, -1);
        SKABlender_ClampT1(&pChar->morphBlend, &pChar->morphAnim, 0.5f + pChar->morphAnim.fTime);
        CharacterState_AddMorphBlendData(pChar, pLib, 0, 1, SKABlender_BlendLinear, 1,
                                         CHARMORPH_RANDOM_1, ANIMTIME_NOW,
                                         ANIMTIME_START, ANIMTIME_END, 0.0f, ANIMTIME_END);
        pChar->morphAnim.fTransitionTime -= 0.5f;
        break;
    case CHARMORPH_RANDOM_2:
        if (pChar->nMorphCurState == CHARMORPH_CLIP ||
            (pChar->nCurState != CHARANIM_BACKSWING && pChar->nCurState != CHARANIM_DOWNSWING)) {
            goto skip;  // fake match: as in CHARMORPH_RANDOM_1
        }
        SKABlender_ClampT1(&pChar->morphBlend, &pChar->morphAnim, 0.5f + pChar->morphAnim.fTime);
        pLib = Character_GetRandomMtaLib(pChar, 2, -1);
        CharacterState_AddMorphBlendData(pChar, pLib, 0, 2, SKABlender_BlendLinear, 1,
                                         CHARMORPH_RANDOM_2, ANIMTIME_NOW,
                                         ANIMTIME_START, ANIMTIME_END, 0.0f, ANIMTIME_END);
        pChar->morphAnim.fTransitionTime -= 0.5f;
        break;
    case CHARMORPH_RANDOM_0:
        if (pChar->nMorphCurState == CHARMORPH_CLIP ||
            (pChar->nCurState != CHARANIM_BACKSWING && pChar->nCurState != CHARANIM_DOWNSWING)) {
            goto skip;  // fake match: as in CHARMORPH_RANDOM_1
        }
        SKABlender_ClampT1(&pChar->morphBlend, &pChar->morphAnim, 0.5f + pChar->morphAnim.fTime);
        pLib = Character_GetRandomMtaLib(pChar, 0, -1);
        CharacterState_AddMorphBlendData(pChar, pLib, 0, 0, SKABlender_BlendLinear, 1,
                                         CHARMORPH_RANDOM_0, ANIMTIME_NOW,
                                         ANIMTIME_START, ANIMTIME_END, 0.0f, ANIMTIME_END);
        pChar->morphAnim.fTransitionTime -= 0.5f;
        break;
    }
    pChar->nMorphCurState = pChar->nMorphTargetState;
skip:
    pChar->uMorphFlags &= ~CHARSTATE_CHANGE_WAITING;
}

// A time, not a state id: halfway between the end of pBlend's backswing (its swing profile's fEndTime)
// and its ball hit. SKABlend_CalculateBlendInfo starts a window there for fFrom
// ANIMTIME_HALFWAY_TO_HIT.
static f32 CharacterState_GetLastSKAStateID(Character* pChar) {
    f32 fTime  = SKA_GetTagTime(pChar->pBlend, SKATAG_BALL_HIT);
    f32 fStart = pChar->pBlend->pSwingProfile->fEndTime;
    fTime = (fTime - fStart) / 2.0f + fStart;
    return fTime;
}
