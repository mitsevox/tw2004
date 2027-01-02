// hlaudemitterpool.c: the sound engine's emitter instances, the game's handles on playing sounds. The
// game adds one for a bank sound, switches its tracks, moves it and frees it by its id; instances can
// share an alias and be driven together. Most changes wait for the next frame (Aud_EmiCycle).

#include "core/audtrack.h"
#include "golfer.h"
#include "unsorted/cull.h"
#include "core/startup.h"

static TAudEmitInst* CheckEmitterInstance(u8 instID);
static void vec4flt_Zero3(f32* vec);

TAudEmitInst gAudInstances[EMI_NUM_INSTANCES];
AudEmitters gAudEmitters;

static f32 hlaudemitterpool_StrippedFn(f32 x) {   // fake match: never called, orders the float constants
    return x + 1.0f;
}

// Sets up the instances, all free, and empties every alias. Always 1.
u8 Aud_EmiInitOnce(void) {
    TAudEmitInst* pemit;
    int i;

    pemit = gAudInstances;
    Mem_set(gAudInstances, 0, sizeof(gAudInstances));
    for (i = 0; i < EMI_NUM_INSTANCES; i++, pemit++) {
        pemit->nId = i;
        pemit->pPrev = pemit - 1;
        pemit->pNext = pemit + 1;
    }
    gAudEmitters.pFree = gAudInstances;
    gAudEmitters.pFree->pPrev = NULL;
    gAudEmitters.pFreeTail = &gAudInstances[EMI_NUM_INSTANCES - 1];
    gAudEmitters.pFreeTail->pNext = NULL;
    gAudEmitters.pActive = NULL;
    gAudEmitters.pActiveTail = NULL;
    gAudEmitters.nActive = 0;
    for (i = 0; i < EMI_NUM_ALIASES; i++) {
        gAudEmitters.apAliases[i] = NULL;
        gAudEmitters.aAliasSounds[i] = 0;
    }
    gAudEmitters.uFlags |= AUDEMITTERS_SET_UP;
    return 1;
}

// A new sound session: frees the instances the last one left and empties every alias. Always 1.
u8 Aud_EmiInitSession(void) {
    TAudEmitInst* pemit;
    TAudEmitInst* pnext;
    s32 i;

    for (pemit = gAudEmitters.pActive; pemit != NULL; pemit = pnext) {
        pnext = pemit->pNext;
        Aud_EmiDel(pemit->nId);
    }
    for (i = 0; i < EMI_NUM_ALIASES; i++) {
        gAudEmitters.apAliases[i] = NULL;
        gAudEmitters.aAliasSounds[i] = 0;
    }
    return 1;
}

// The instances' part of ending a sound session (Aud_ExitSession): nothing to do.
void Aud_EmiExitSession(void) {
}

// The sound engine's frame (Gaud_Cycle): applies what the game queued on each instance (tracks on and
// off, controller values, position), then runs the tracks and the voices.
void Aud_EmiCycle(void) {
    TAudEmitInst* pemit;

    for (pemit = gAudEmitters.pActive; pemit != NULL; pemit = pemit->pNext) {
        Emi_UpdInstance(pemit->nId, pemit->pSource->uTracksOn, pemit->pSource->uTracksOff,
                        pemit->pSource->auParams, pemit->pSource->aPos, pemit->pSource->uChanged);
        pemit->pSource->uTracksOn = 0;
        pemit->pSource->uTracksOff = 0;
        pemit->pSource->uChanged = 0;
        // a world position is heard from elsewhere as the camera moves: work it out for the next frame
        if (pemit->nPosType == AUD_POSTYPE_EVERY_FRAME) {
            Aud_EmiSet3DPos(pemit->nId, pemit->vPos, NULL, 0);
        }
    }
    Trk_Cycle();
    Voc_Cycle();
    Rvb_Cycle_Empty();
    HwVoice_Cycle();
    gAudFrameCount++;
}

// Takes a free instance for bank sound tmplID and returns its id (EMI_NONE: all are in use). The sound's
// tracks that don't wait to be switched on start here. With an alias (not EMI_ALIAS_NONE) the instance
// joins the end of that alias's list; the first in an empty list sets the alias's sound. cb (or NULL)
// is told when a track reports.
u8 Aud_EmiAdd(s16 tmplID, s16 alias, EAudPosType type, EAudPosMode mode, FAudEmiTrkCB cb) {
    TAudEmitInst* pemit;
    TAudEmitInst* pemitalias;

    if (gAudEmitters.nActive >= EMI_NUM_INSTANCES) {
        return EMI_NONE;
    }
    pemit = gAudEmitters.pFree;
    gAudEmitters.pFree = pemit->pNext;
    if (gAudEmitters.pFree != NULL) {
        gAudEmitters.pFree->pPrev = NULL;
    } else {
        gAudEmitters.pFreeTail = NULL;
    }
    pemit->pSource = Emi_AddInstance(pemit->nId, tmplID, 0, 0, NULL, NULL, 0);
    pemit->pSource->uTracksOn = 0;
    pemit->pSource->uTracksOff = 0;
    pemit->pSource->uChanged = 0;
    pemit->uTracksPlaying = 0;
    pemit->nUnread = 0;
    pemit->nPosType = type;
    pemit->nPosMode = mode;
    pemit->pfnCallback = cb;
    vec4flt_Zero3(pemit->vPos);
    pemit->pPrev = gAudEmitters.pActiveTail;
    pemit->pNext = NULL;
    if (pemit->pPrev != NULL) {
        pemit->pPrev->pNext = pemit;
    } else {
        gAudEmitters.pActive = pemit;
    }
    gAudEmitters.pActiveTail = pemit;
    gAudEmitters.nActive++;
    if (alias >= 0) {
        pemitalias = gAudEmitters.apAliases[alias];
        if (pemitalias == NULL) {
            gAudEmitters.apAliases[alias] = pemit;
            gAudEmitters.aAliasSounds[alias] = tmplID;
        } else {
            for (; pemitalias != NULL; pemitalias = pemitalias->pNextAlias) {
                if (pemitalias->pNextAlias == NULL) {
                    pemitalias->pNextAlias = pemit;
                    break;
                }
            }
        }
    }
    pemit->nAlias = alias;
    pemit->pNextAlias = NULL;
    Mem_set(pemit->pSource->auParams, 0, sizeof(pemit->pSource->auParams));
    Mem_set(pemit->pSource->aPos, 0, sizeof(pemit->pSource->aPos));
    Emi_UpdInstance(pemit->nId, 0, 0, pemit->pSource->auParams, pemit->pSource->aPos, 0);
    return pemit->nId;
}

// Stops instance instID's sound and frees it, taking it out of its alias's list; the alias's sound is
// cleared with its last instance.
void Aud_EmiDel(u8 instID) {
    TAudEmitInst* pemit = &gAudInstances[instID];
    TAudEmitInst* pemitalias;
    TAudEmitInst* prevalias;

    if (instID != EMI_NONE && (gAudEmitters.uFlags & AUDEMITTERS_SET_UP)) {
        Emi_DelInstance(instID);
        if (pemit == gAudEmitters.pActiveTail) {
            if (pemit->pPrev != NULL) {
                gAudEmitters.pActiveTail = pemit->pPrev;
                pemit->pPrev->pNext = NULL;
            } else {
                gAudEmitters.pActive = NULL;
                gAudEmitters.pActiveTail = NULL;
            }
        } else if (pemit == gAudEmitters.pActive) {
            if (pemit->pNext != NULL) {
                gAudEmitters.pActive = pemit->pNext;
                pemit->pNext->pPrev = NULL;
            } else {
                gAudEmitters.pActive = NULL;
                gAudEmitters.pActiveTail = NULL;
            }
        } else {
            pemit->pPrev->pNext = pemit->pNext;
            pemit->pNext->pPrev = pemit->pPrev;
        }
        if (gAudEmitters.pFree != NULL) {
            gAudEmitters.pFree->pPrev = pemit;
        } else {
            gAudEmitters.pFreeTail = pemit;
        }
        pemit->pNext = gAudEmitters.pFree;
        pemit->pPrev = NULL;
        gAudEmitters.pFree = pemit;
        gAudEmitters.nActive--;
        if (pemit->nAlias >= 0) {
            prevalias = NULL;
            for (pemitalias = gAudEmitters.apAliases[pemit->nAlias]; pemitalias != NULL;
                 pemitalias = pemitalias->pNextAlias) {
                if (pemitalias == pemit) {
                    if (prevalias != NULL) {
                        prevalias->pNextAlias = pemit->pNextAlias;
                    } else {
                        gAudEmitters.apAliases[pemit->nAlias] = pemit->pNextAlias;
                    }
                    break;
                }
                prevalias = pemitalias;
            }
            if (gAudEmitters.apAliases[pemit->nAlias] == NULL) {
                gAudEmitters.aAliasSounds[pemit->nAlias] = 0;
            }
        }
        pemit->nAlias = EMI_ALIAS_NONE;
        pemit->pNextAlias = NULL;
    }
}

// Whether track trackID of an instance was switched on and has not reported back since (Aud_EmiTrkCB).
// A track reports only if its template asks (TRACK_CB_ON_FREE, TRACK_CB_ON_LOOP). Being switched off
// counts as well when Aud_EmiSetAllTrackStatus does it, but not when Aud_EmiSetTrackStatus does.
u8 Aud_EmiGetTrackStatus(u8 instID, u8 trackID) {
    TAudEmitInst* pemit = CheckEmitterInstance(instID);
    if (pemit == NULL) {
        return 0;
    }
    return (pemit->uTracksPlaying & (1 << trackID)) != 0;
}

// The instance with an id, NULL for EMI_NONE. Does not check that it is in use.
static TAudEmitInst* CheckEmitterInstance(u8 instID) {
    TAudEmitInst* pemit = &gAudInstances[instID];
    if (instID == EMI_NONE) {
        return NULL;
    }
    return pemit;
}

// Switches track trackID of an instance on (status 1) or off, from the next Aud_EmiCycle.
void Aud_EmiSetTrackStatus(u8 instID, u8 trackID, u8 status) {
    TAudEmitInst* pemit = CheckEmitterInstance(instID);
    u8 trackMask = 1 << trackID;
    if (pemit != NULL) {
        if (status == 1) {
            pemit->pSource->uTracksOn |= trackMask;
            pemit->uTracksPlaying |= trackMask;
        } else {
            pemit->pSource->uTracksOff |= trackMask;
        }
        pemit->pSource->uChanged |= EMITINST_CHANGED_STATUS;
    }
}

// Switches every track of an instance, from the next Aud_EmiCycle: on where its bit in trackStatus is
// set, off where it is not.
void Aud_EmiSetAllTrackStatus(u8 instID, u8 trackStatus) {
    TAudEmitInst* pemit = CheckEmitterInstance(instID);
    if (pemit != NULL) {
        pemit->pSource->uTracksOn = trackStatus;
        pemit->pSource->uTracksOff = ~trackStatus;
        pemit->pSource->uChanged |= EMITINST_CHANGED_STATUS;
        pemit->uTracksPlaying = trackStatus;
    }
}

// Sets the controller value of track ctrlID of an instance, from the next Aud_EmiCycle. Only streamed
// tracks use theirs: it picks the stream, the play list and the play mode (TEmitInst.auParams).
void Aud_EmiSetControllerInt(u8 instID, u8 ctrlID, s32 val) {
    TAudEmitInst* pemit = CheckEmitterInstance(instID);
    if (pemit != NULL) {
        pemit->pSource->auParams[ctrlID] = val;
        pemit->pSource->uChanged |= (u8)(1 << ctrlID);
    }
}

// Moves an instance to pos (NULL: where it is), handing back its old place in lastpos (when not NULL),
// and works out where the listener of each view in use hears it, for the next Aud_EmiCycle. A world
// position is turned into the view's camera space; one given in view space (AUD_POSMODE_VIEW) is for
// view micID alone, and the other view has it far above.
void Aud_EmiSet3DPos(u8 instID, const f32* pos, f32* lastpos, u8 micID) {
    int i;
    TAudEmitInst* pemit;
    CA_SCamera* pcam;
    const f32* vec;
    Vec4 localpos;

    pemit = CheckEmitterInstance(instID);
    if (pemit != NULL) {
        for (i = 0; i < EMITINST_NUM_MICS; i++) {
            if ((gSession.nGameType == GAMESTATE_FE_RUN || ViewController_IsActive(i))
                && ViewController_GetRenderContext(i) != NULL) {
                pcam = ((Camera*)ViewController_GetRenderContext(i))->pLens;
                if (pos == NULL) {
                    pos = pemit->vPos;
                }
                if (pemit->nPosMode == AUD_POSMODE_WORLD) {
                    LLMath_mat44fltMultiply(pcam->mWorldToView, (Vec4*)pos, &localpos);
                    vec = &localpos.x;
                } else if (i == micID) {
                    vec = pos;
                } else {
                    vec = &localpos.x;
                    localpos.x = 0.0f;
                    localpos.y = 10000.0f;
                    localpos.z = 0.0f;
                }
                pemit->pSource->aPos[i][0] = vec[0];
                pemit->pSource->aPos[i][1] = vec[1];
                pemit->pSource->aPos[i][2] = vec[2];
            }
        }
        if (lastpos != NULL) {
            vec4flt_Copy3(pemit->vPos, lastpos);
        }
        vec4flt_Copy3(pos, pemit->vPos);
        pemit->pSource->uChanged |= EMITINST_CHANGED_POS;
    }
}

// Sets the variation a track of an instance plays. This one, Aud_EmiSetTrackVarRange,
// Aud_EmiSetTrackStep, Aud_EmiSetTrackAttenuation and Aud_EmiSetTrackPitchFactor change the track itself
// at once: nothing is queued for the next Aud_EmiCycle.
void Aud_EmiSetTrackVariation(u8 instID, u8 trackID, u8 varID) {
    if (CheckEmitterInstance(instID) != NULL) {
        Emi_SetTrackVariation(instID, trackID, varID);
    }
}

// Switches a track of an instance to set rangeID of its variations.
void Aud_EmiSetTrackVarRange(u8 instID, u8 trackID, u8 rangeID) {
    if (CheckEmitterInstance(instID) != NULL) {
        Emi_SetTrackVarRange(instID, trackID, rangeID);
    }
}

// Forces set rangeID of its variations on a track of bank sound tmplID, for every instance that plays
// the sound.
void Aud_EmiSetTrackVarRangeTmpl(s16 tmplID, u8 trackID, u8 rangeID) {
    Emi_SetTrackVarRangeTmpl(tmplID, trackID, rangeID);
}

// Asks a stepped track (TRACK_STEPPED) of an instance to run event step of its variation next.
void Aud_EmiSetTrackStep(u8 instID, u8 trackID, u8 step, EAudStepMode mode) {
    if (CheckEmitterInstance(instID) != NULL) {
        Emi_SetTrackStep(instID, trackID, step, mode);
    }
}

// Sets the volume of a track of an instance (1 as it starts).
void Aud_EmiSetTrackAttenuation(u8 instID, u8 trackID, f32 attn) {
    if (CheckEmitterInstance(instID) != NULL) {
        Emi_SetTrackAttenuation(instID, trackID, attn);
    }
}

// Sets the pitch factor of a track of an instance (1 as it starts).
void Aud_EmiSetTrackPitchFactor(u8 instID, u8 trackID, f32 pitch) {
    if (CheckEmitterInstance(instID) != NULL) {
        Emi_SetTrackPitchFactor(instID, trackID, pitch);
    }
}

// Switches a track on or off on every instance that shares an alias, as do the calls below with their
// own settings.
void Aud_EmiAliasSetTrackStatus(s16 alias, u8 trackID, u8 status) {
    TAudEmitInst* pemit;
    for (pemit = gAudEmitters.apAliases[alias]; pemit != NULL; pemit = pemit->pNextAlias) {
        Aud_EmiSetTrackStatus(pemit->nId, trackID, status);
    }
}

void Aud_EmiAliasSet3DPos(s16 alias, f32* pos, f32* lastpos, u8 micID) {
    TAudEmitInst* pemit;
    for (pemit = gAudEmitters.apAliases[alias]; pemit != NULL; pemit = pemit->pNextAlias) {
        Aud_EmiSet3DPos(pemit->nId, pos, lastpos, micID);
    }
}

// Also forces the set on the alias's sound, so a track that picks its next variation stays in it.
void Aud_EmiAliasSetTrackVarRange(s16 alias, u8 trackID, u8 rangeID) {
    TAudEmitInst* pemit = gAudEmitters.apAliases[alias];
    if (pemit != NULL) {
        Aud_EmiSetTrackVarRangeTmpl(gAudEmitters.aAliasSounds[alias], trackID, rangeID);
    }
    for (; pemit != NULL; pemit = pemit->pNextAlias) {
        Aud_EmiSetTrackVarRange(pemit->nId, trackID, rangeID);
    }
}

void Aud_EmiAliasSetTrackStep(s16 alias, u8 trackID, u8 step, EAudStepMode mode) {
    TAudEmitInst* pemit;
    for (pemit = gAudEmitters.apAliases[alias]; pemit != NULL; pemit = pemit->pNextAlias) {
        Aud_EmiSetTrackStep(pemit->nId, trackID, step, mode);
    }
}

void Aud_EmiAliasSetTrackAttenuation(s16 alias, u8 trackID, f32 attn) {
    TAudEmitInst* pemit;
    for (pemit = gAudEmitters.apAliases[alias]; pemit != NULL; pemit = pemit->pNextAlias) {
        Aud_EmiSetTrackAttenuation(pemit->nId, trackID, attn);
    }
}

// A track of an instance reports that it was freed or looped: it no longer counts as playing
// (Aud_EmiGetTrackStatus), and the instance's own callback, if it has one, is told.
void Aud_EmiTrkCB(u8 instID, u8 trkID, EAudTrkCBReason reason) {
    TAudEmitInst* pemit;
    FAudEmiTrkCB pfnCallback;

    pemit = CheckEmitterInstance(instID);
    if (pemit != NULL) {
        pemit->uTracksPlaying &= (u8)~(1 << trkID);
        pfnCallback = pemit->pfnCallback;
        if (pfnCallback != NULL) {
            pfnCallback(instID, trkID, reason);
        }
    }
}

// Sets a four-float vector to (0, 0, 0, 1).
static void vec4flt_Zero3(f32* vec) {
    vec[2] = 0.0f;
    vec[1] = 0.0f;
    vec[0] = 0.0f;
    vec[3] = 1.0f;
}
