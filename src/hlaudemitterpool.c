// hlaudemitterpool.c: the sound engine's emitter instances, the game's handles on playing sounds. A
// pool of 256 (0x34 bytes each, gAudInstances) found by id (Aud_CheckEmitterInstance; 0xFF: none);
// instances of the same sound can be grouped under an emitter (an alias) and driven together
// (Aud_EmiAlias*). Most calls check the id, then queue the command in the instance's sound source (its
// pCmd, the same number in hlaudemitter.c) or pass it on to its Emi_ function; Aud_EmiCycle hands the
// queued commands over once a frame.

#include "core/audtrack.h"
#include "golfer.h"
#include "unsorted/cull.h"
#include "core/startup.h"

static TAudEmitInst* Aud_CheckEmitterInstance(u8 nId);
static void vec4flt_Zero3(f32* pVec);

TAudEmitInst gAudInstances[256];
AudEmitters gAudEmitters;

// fake match: stands in for a function the original linker stripped. The file's pool starts with
// 1.0f, before the 0.0f Aud_EmiSet3DPos uses first; its body is unknown.
static f32 hlaudemitterpool_StrippedFn(f32 x) {
    return x + 1.0f;
}

// Sets up the instances, all on the free list, and empties every emitter. Always 1.
u8 Aud_EmiInitOnce(void) {
    TAudEmitInst* pInst;
    int i;

    pInst = gAudInstances;
    Mem_set(gAudInstances, 0, sizeof(gAudInstances));
    for (i = 0; i < 256; i++, pInst++) {
        pInst->nId = i;
        pInst->pPrevActive = pInst - 1;
        pInst->pNextActive = pInst + 1;
    }
    gAudEmitters.pFree = gAudInstances;
    gAudEmitters.pFree->pPrevActive = NULL;
    gAudEmitters.pFreeTail = &gAudInstances[255];
    gAudEmitters.pFreeTail->pNextActive = NULL;
    gAudEmitters.pActive = NULL;
    gAudEmitters.pActiveTail = NULL;
    gAudEmitters.nActive = 0;
    for (i = 0; i < 32; i++) {
        gAudEmitters.apFirst[i] = NULL;
        gAudEmitters.anSound[i] = 0;
    }
    gAudEmitters.uFlags |= 1;
    return 1;
}

// Runs Aud_EmiDel on every instance in use, then empties every emitter. Always 1.
int Aud_EmiInitSession(void) {
    TAudEmitInst* pInst;
    TAudEmitInst* pNext;
    s32 i;

    for (pInst = gAudEmitters.pActive; pInst != NULL; pInst = pNext) {
        pNext = pInst->pNextActive;
        Aud_EmiDel(pInst->nId);
    }
    for (i = 0; i < 32; i++) {
        gAudEmitters.apFirst[i] = NULL;
        gAudEmitters.anSound[i] = 0;
    }
    return 1;
}

// The emitters' part of ending a sound session (Aud_ExitSession): nothing to do.
void Aud_EmiExitSession(void) {
}

// Once a frame (Gaud_Cycle): hands every instance's queued commands (tracks on / off, controller
// values, position) to its sound source through Emi_UpdInstance and clears them (an instance
// with nPosType 1 sends its position again every frame), then ticks the tracks (Trk_Cycle) and voices
// (Voc_Cycle) and counts the frame (gAudFrameCount).
void Aud_EmiCycle(void) {
    TAudEmitInst* pInst;

    for (pInst = gAudEmitters.pActive; pInst != NULL; pInst = pInst->pNextActive) {
        Emi_UpdInstance(pInst->nId, pInst->pCmd->uTracksOn, pInst->pCmd->uTracksOff,
                        pInst->pCmd->auParams, pInst->pCmd->aPos, pInst->pCmd->uChanged);
        pInst->pCmd->uTracksOn = 0;
        pInst->pCmd->uTracksOff = 0;
        pInst->pCmd->uChanged = 0;
        if (pInst->nPosType == 1) {
            Aud_EmiSet3DPos(pInst->nId, pInst->vPos, NULL, 0);
        }
    }
    Trk_Cycle();
    Voc_Cycle();
    Rvb_Cycle_Empty();
    HwVoice_Cycle();
    gAudFrameCount++;
}

// Takes a free instance for sound nSound: onto the tail of the active list and, when nEmitter is
// not negative, the tail of that emitter's list (its first instance sets the emitter's sound). Its
// source's commands are cleared and handed on once. Returns its id, or 0xFF when all 256 are in use.
u8 Aud_EmiAdd(s16 nSound, s16 nEmitter, int n24, int n28, void (*pfnCallback)(u8 nId, u8 nBit, s32 n)) {
    TAudEmitInst* pInst;
    TAudEmitInst* p;

    if (gAudEmitters.nActive >= 256) {
        return 0xFF;
    }
    pInst = gAudEmitters.pFree;
    gAudEmitters.pFree = pInst->pNextActive;
    if (gAudEmitters.pFree != NULL) {
        gAudEmitters.pFree->pPrevActive = NULL;
    } else {
        gAudEmitters.pFreeTail = NULL;
    }
    pInst->pCmd = Emi_AddInstance(pInst->nId, nSound, 0, 0, NULL, NULL, 0);
    pInst->pCmd->uTracksOn = 0;
    pInst->pCmd->uTracksOff = 0;
    pInst->pCmd->uChanged = 0;
    pInst->uTracksPlaying = 0;
    pInst->nUnread = 0;
    pInst->nPosType = n24;
    pInst->nPosMode = n28;
    pInst->pfnCallback = pfnCallback;
    vec4flt_Zero3(pInst->vPos);
    pInst->pPrevActive = gAudEmitters.pActiveTail;
    pInst->pNextActive = NULL;
    if (pInst->pPrevActive != NULL) {
        pInst->pPrevActive->pNextActive = pInst;
    } else {
        gAudEmitters.pActive = pInst;
    }
    gAudEmitters.pActiveTail = pInst;
    gAudEmitters.nActive++;
    if (nEmitter >= 0) {
        p = gAudEmitters.apFirst[nEmitter];
        if (p == NULL) {
            gAudEmitters.apFirst[nEmitter] = pInst;
            gAudEmitters.anSound[nEmitter] = nSound;
        } else {
            for (; p != NULL; p = p->pNext) {
                if (p->pNext == NULL) {
                    p->pNext = pInst;
                    break;
                }
            }
        }
    }
    pInst->nEmitter = nEmitter;
    pInst->pNext = NULL;
    Mem_set(pInst->pCmd->auParams, 0, sizeof(pInst->pCmd->auParams));
    Mem_set(pInst->pCmd->aPos, 0, sizeof(pInst->pCmd->aPos));
    Emi_UpdInstance(pInst->nId, 0, 0, pInst->pCmd->auParams, pInst->pCmd->aPos, 0);
    return pInst->nId;
}

// Frees instance nId: out of the active list onto the head of the free list, and out of its
// emitter's list (the emitter's sound is cleared with its last instance).
void Aud_EmiDel(u8 nId) {
    TAudEmitInst* pInst = &gAudInstances[nId];
    TAudEmitInst* p;
    TAudEmitInst* pPrev;

    if (nId != 0xFF && (gAudEmitters.uFlags & 1)) {
        Emi_DelInstance(nId);
        if (pInst == gAudEmitters.pActiveTail) {
            if (pInst->pPrevActive != NULL) {
                gAudEmitters.pActiveTail = pInst->pPrevActive;
                pInst->pPrevActive->pNextActive = NULL;
            } else {
                gAudEmitters.pActive = NULL;
                gAudEmitters.pActiveTail = NULL;
            }
        } else if (pInst == gAudEmitters.pActive) {
            if (pInst->pNextActive != NULL) {
                gAudEmitters.pActive = pInst->pNextActive;
                pInst->pNextActive->pPrevActive = NULL;
            } else {
                gAudEmitters.pActive = NULL;
                gAudEmitters.pActiveTail = NULL;
            }
        } else {
            pInst->pPrevActive->pNextActive = pInst->pNextActive;
            pInst->pNextActive->pPrevActive = pInst->pPrevActive;
        }
        if (gAudEmitters.pFree != NULL) {
            gAudEmitters.pFree->pPrevActive = pInst;
        } else {
            gAudEmitters.pFreeTail = pInst;
        }
        pInst->pNextActive = gAudEmitters.pFree;
        pInst->pPrevActive = NULL;
        gAudEmitters.pFree = pInst;
        gAudEmitters.nActive--;
        if (pInst->nEmitter >= 0) {
            pPrev = NULL;
            for (p = gAudEmitters.apFirst[pInst->nEmitter]; p != NULL; p = p->pNext) {
                if (p == pInst) {
                    if (pPrev != NULL) {
                        pPrev->pNext = pInst->pNext;
                    } else {
                        gAudEmitters.apFirst[pInst->nEmitter] = pInst->pNext;
                    }
                    break;
                }
                pPrev = p;
            }
            if (gAudEmitters.apFirst[pInst->nEmitter] == NULL) {
                gAudEmitters.anSound[pInst->nEmitter] = 0;
            }
        }
        pInst->nEmitter = -1;
        pInst->pNext = NULL;
    }
}

// Whether track nTrack of instance nId is playing: switched on by Aud_EmiSetTrackStatus /
// Aud_EmiSetAllTrackStatus and not yet reported back through Aud_EmiTrkCB. 0 for no instance (id
// 0xFF).
u8 Aud_EmiGetTrackStatus(u8 nId, u8 nTrack) {
    TAudEmitInst* pInst = Aud_CheckEmitterInstance(nId);
    if (pInst == NULL) {
        return 0;
    }
    return (pInst->uTracksPlaying & (1 << nTrack)) != 0;
}

// The instance with an id; id 0xFF is none.
static TAudEmitInst* Aud_CheckEmitterInstance(u8 nId) {
    TAudEmitInst* pInst = &gAudInstances[nId];
    if (nId == 0xFF) {
        return NULL;
    }
    return pInst;
}

// Switches track nTrack of instance nId on (bOn 1; also marks it playing for Aud_EmiGetTrackStatus)
// or off. Only queued in its entry: the sound engine gets it at the next Aud_EmiCycle.
void Aud_EmiSetTrackStatus(u8 nId, u8 nTrack, u8 bOn) {
    TAudEmitInst* pInst = Aud_CheckEmitterInstance(nId);
    u8 uBit = 1 << nTrack;
    if (pInst != NULL) {
        if (bOn == 1) {
            pInst->pCmd->uTracksOn |= uBit;
            pInst->uTracksPlaying |= uBit;
        } else {
            pInst->pCmd->uTracksOff |= uBit;
        }
        pInst->pCmd->uChanged |= EMITINST_CHANGED_STATUS;
    }
}

// Switches the tracks of instance nId whose bits are set in n on and all the others off (a bit per
// track), and marks the same bits playing for Aud_EmiGetTrackStatus. Sent at the next Aud_EmiCycle.
void Aud_EmiSetAllTrackStatus(u8 nId, int n) {
    TAudEmitInst* pInst = Aud_CheckEmitterInstance(nId);
    if (pInst != NULL) {
        pInst->pCmd->uTracksOn = n;
        pInst->pCmd->uTracksOff = ~n;
        pInst->pCmd->uChanged |= EMITINST_CHANGED_STATUS;
        pInst->uTracksPlaying = n;
    }
}

// Sets controller nTrack of instance nId to uParams: one 32-bit value per track (for a streamed
// track its stream, play list and play mode: hlaudemitter.c's PreprocessControllers) and marks it
// changed. Sent at the next Aud_EmiCycle.
void Aud_EmiSetControllerInt(u8 nId, u8 nTrack, u32 uParams) {
    TAudEmitInst* pInst = Aud_CheckEmitterInstance(nId);
    if (pInst != NULL) {
        pInst->pCmd->auParams[nTrack] = uParams;
        pInst->pCmd->uChanged |= (u8)(1 << nTrack);
    }
}

// Moves instance nId to pPos (NULL: where it is), its old position into pLast (when not NULL),
// and works out where each view in use hears it: with nPosMode 0 in the view's camera space, else as
// it is for view nView and far above (0, 10000, 0) for the other.
void Aud_EmiSet3DPos(u8 nId, f32* pPos, f32* pLast, u8 nView) {
    int i;
    TAudEmitInst* pInst;
    CamLens* pLens;
    f32* pRel;
    Vec4 vRel;

    pInst = Aud_CheckEmitterInstance(nId);
    if (pInst != NULL) {
        for (i = 0; i < 2; i++) {
            if ((gSession.nGameType == GAMESTATE_FE_RUN || ViewController_IsActive(i))
                && ViewController_GetRenderContext(i)
                != NULL) {
                pLens = ((Camera*)ViewController_GetRenderContext(i))->pLens;
                if (pPos == NULL) {
                    pPos = pInst->vPos;
                }
                if (pInst->nPosMode == 0) {
                    LLMath_mat44fltMultiply(pLens->mWorldToView, (Vec4*)pPos, &vRel);
                    pRel = &vRel.x;
                } else if (i == nView) {
                    pRel = pPos;
                } else {
                    pRel = &vRel.x;
                    vRel.x = 0.0f;
                    vRel.y = 10000.0f;
                    vRel.z = 0.0f;
                }
                pInst->pCmd->aPos[i][0] = pRel[0];
                pInst->pCmd->aPos[i][1] = pRel[1];
                pInst->pCmd->aPos[i][2] = pRel[2];
            }
        }
        if (pLast != NULL) {
            Vec3Copy(pInst->vPos, pLast);
        }
        Vec3Copy(pPos, pInst->vPos);
        pInst->pCmd->uChanged |= EMITINST_CHANGED_POS;
    }
}

// The calls below pass on to hlaudemitter.c's source nId (the same number as the instance);
// Aud_EmiSetTrackVarRangeTmpl passes a sound number instead (its definition, shared by all its instances).
void Aud_EmiSetTrackVariation(u8 nId, u8 nTrack, u8 n) {
    if (Aud_CheckEmitterInstance(nId) != NULL) {
        Emi_SetTrackVariation(nId, nTrack, n);
    }
}

// Picks variation range n for track nTrack of emitter instance nId (Emi_SetTrackVarRange, which
// starts the track if needed), if the instance is alive.
void Aud_EmiSetTrackVarRange(u8 nId, u8 nTrack, u8 n) {
    if (Aud_CheckEmitterInstance(nId) != NULL) {
        Emi_SetTrackVarRange(nId, nTrack, n);
    }
}

// Sets variation range n for track nTrack of sound nSound's definition (Emi_SetTrackVarRangeTmpl),
// so every instance playing that sound uses it. No instance check: nSound is a sound, not an
// instance.
void Aud_EmiSetTrackVarRangeTmpl(s16 nSound, u8 nTrack, u8 n) {
    Emi_SetTrackVarRangeTmpl(nSound, nTrack, n);
}

// Asks track nTrack of emitter instance nId to play step n next (with bCheck, not when n is already
// the current step; Emi_SetTrackStep), if the instance is alive.
void Aud_EmiSetTrackStep(u8 nId, u8 nTrack, u8 n, int bCheck) {
    if (Aud_CheckEmitterInstance(nId) != NULL) {
        Emi_SetTrackStep(nId, nTrack, n, bCheck);
    }
}

// Sets the volume of track nTrack of emitter instance nId, if the instance is alive.
void Aud_EmiSetTrackAttenuation(u8 nId, u8 nTrack, f32 fVolume) {
    if (Aud_CheckEmitterInstance(nId) != NULL) {
        Emi_SetTrackAttenuation(nId, nTrack, fVolume);
    }
}

// Sets the pitch factor (TPerf.fPitch; tracks start at 1.0) of track nTrack of emitter instance
// nId (Emi_SetTrackPitchFactor), if the instance is alive.
void Aud_EmiSetTrackPitchFactor(u8 nId, u8 nTrack, f32 fPitch) {
    if (Aud_CheckEmitterInstance(nId) != NULL) {
        Emi_SetTrackPitchFactor(nId, nTrack, fPitch);
    }
}

// The calls below do the same for every instance of an emitter.
void Aud_EmiAliasSetTrackStatus(s16 nEmitter, u8 nTrack, u8 bOn) {
    TAudEmitInst* pInst;
    for (pInst = gAudEmitters.apFirst[nEmitter]; pInst != NULL; pInst = pInst->pNext) {
        Aud_EmiSetTrackStatus(pInst->nId, nTrack, bOn);
    }
}

// Aud_EmiSet3DPos for every instance of emitter nEmitter: they all move to pPos.
void Aud_EmiAliasSet3DPos(s16 nEmitter, f32* pPos, f32* pLast, u8 nView) {
    TAudEmitInst* pInst;
    for (pInst = gAudEmitters.apFirst[nEmitter]; pInst != NULL; pInst = pInst->pNext) {
        Aud_EmiSet3DPos(pInst->nId, pPos, pLast, nView);
    }
}

// The emitter's own sound first (Aud_EmiSetTrackVarRangeTmpl), when it has instances.
void Aud_EmiAliasSetTrackVarRange(s16 nEmitter, u8 nTrack, u8 n) {
    TAudEmitInst* pInst = gAudEmitters.apFirst[nEmitter];
    if (pInst != NULL) {
        Aud_EmiSetTrackVarRangeTmpl(gAudEmitters.anSound[nEmitter], nTrack, n);
    }
    for (; pInst != NULL; pInst = pInst->pNext) {
        Aud_EmiSetTrackVarRange(pInst->nId, nTrack, n);
    }
}

// Aud_EmiSetTrackStep for every instance of emitter nEmitter.
void Aud_EmiAliasSetTrackStep(s16 nEmitter, u8 nTrack, u8 n, int bCheck) {
    TAudEmitInst* pInst;
    for (pInst = gAudEmitters.apFirst[nEmitter]; pInst != NULL; pInst = pInst->pNext) {
        Aud_EmiSetTrackStep(pInst->nId, nTrack, n, bCheck);
    }
}

// Aud_EmiSetTrackAttenuation for every instance of emitter nEmitter: track nTrack's volume.
void Aud_EmiAliasSetTrackAttenuation(s16 nEmitter, u8 nTrack, f32 fVolume) {
    TAudEmitInst* pInst;
    for (pInst = gAudEmitters.apFirst[nEmitter]; pInst != NULL; pInst = pInst->pNext) {
        Aud_EmiSetTrackAttenuation(pInst->nId, nTrack, fVolume);
    }
}

// A track of instance nId reports back (hlaudemitter.c's Emi_TrackCallback): n 0 when the track
// was freed (Trk_FreePerf), 1 when it looped (OnEnd). Marks track nBit not playing
// (Aud_EmiGetTrackStatus) and passes the report on to the instance's callback (Aud_EmiAdd's
// pfnCallback), when it has one.
void Aud_EmiTrkCB(u8 nId, u8 nBit, s32 n) {
    TAudEmitInst* pInst;
    void (*pfnCallback)(u8 nId, u8 nBit, s32 n);

    pInst = Aud_CheckEmitterInstance(nId);
    if (pInst != NULL) {
        pInst->uTracksPlaying &= (u8)~(1 << nBit);
        pfnCallback = pInst->pfnCallback;
        if (pfnCallback != NULL) {
            pfnCallback(nId, nBit, n);
        }
    }
}

// Sets a four-float vector to (0, 0, 0, 1).
static void vec4flt_Zero3(f32* pVec) {
    pVec[2] = 0.0f;
    pVec[1] = 0.0f;
    pVec[0] = 0.0f;
    pVec[3] = 1.0f;
}
