// hlaudsession.c: the sound engine's sessions (the front end, a round, a hole): started, paused and
// ended. UStream.c loads the two sound banks and the stream file's header into the memory given here; the
// stream file itself is opened here for hlaudtrackstm.c, which reads its blocks into the one buffer kept.

#include "core/audtrack.h"
#include "core/audhardware.h"

s32 gSesStreamFile = -1;                // the stream file's handle, -1 until it is opened

u8 gSesUnread4;                         // these four are only ever cleared
u8 gSesUnread3;
s32 gSesUnread2;
s32 gSesUnread1;
u8* gpSesStreamBuffer;                  // the read buffer all streamed tracks share
s32 gSesUnreadSubsession;               // AUD_SUBSESSION_*
s32 gSesSession;                        // AUD_SESSION_*
u32 gSesFlags;                          // SES_*
TSesHdr* gpSesBank0;                    // the two sound banks' headers, NULL while not loaded
TSesHdr* gpSesBank1;
TStmFileHdr* gpSesStreamFileHdr;        // the stream file's header, NULL until it is loaded

static void Ses_ResetModule(void);

// Takes the read buffer all streamed tracks share from the sound engine's memory.
static void Ses_AllocStreamBuffer(void) {
    gpSesStreamBuffer = AudMem_Alloc(Ses_GetStreamBufferSize(0));
}

// The sessions' start-up step in Aud_InitOnce. Always 1, even when the stream buffer could not be had.
u8 Ses_InitModule(void) {
    Ses_ResetModule();
    Ses_AllocStreamBuffer();
    return 1;
}

static void Ses_ResetModule(void) {
    gpSesStreamFileHdr = NULL;
    gpSesBank1 = NULL;
    gpSesBank0 = NULL;
    gSesFlags = 0;
    gSesSession = 0;
    gSesUnreadSubsession = 0;
    gpSesStreamBuffer = NULL;
    gSesUnread1 = 0;
    gSesUnread2 = 0;
    gSesUnread3 = 0;
    gSesUnread4 = 0;
}

// Ends a sound session: each part of the sound engine in turn. Most have nothing to do; the last one
// releases every hardware voice. The banks stay loaded. subsessID is not read.
void Ses_Exit(u8 subsessID) {
    Mas_ExitSession();
    Voc_ExitSession();
    Trk_ExitSession();
    Emi_ExitSession();
    Mic_ExitSession();
    Rvb_ExitSession_Empty();
    AudAram_ExitSession();
    AudDma_ExitSession_Empty();
    HwVoice_ExitSession();
}

// Starts sound session sessionID (AUD_SESSION_*) with nmics listeners. Bank 1, the last session's, is
// dropped; then each part of the sound engine starts its session, up to the first that fails
// (none ever does). AUD_SUBSESSION_ALL (the front end, or a round) drops bank 0 too; a hole keeps it.
// nUnused is not read. Returns 0 when a part failed, else 1.
u8 Ses_Init(u8 sessionID, u8 subsessID, u8 nmics, int nUnused) {
    u8 ok;

    gSesSession = sessionID;
    gSesUnreadSubsession = subsessID;
    if (gpSesBank1 != NULL) {
        if (gpSesBank1->uAram != 0) {
            AudAram_Free(gpSesBank1->uAram);
            gpSesBank1->uAram = 0;
        }
        AudMem_Free(gpSesBank1);
        gpSesBank1 = NULL;
    }
    gSesFlags &= ~(SES_BANK1_HDR | SES_BANK1_SAMPLES);
    if ((ok = HwVoice_InitSession()) && (ok = AudDma_InitSession()) && (ok = AudAram_InitSession()) &&
        (ok = Rvb_InitSession(sessionID, subsessID)) &&
        (ok = Mic_InitSession(sessionID, subsessID, nmics)) && (ok = Emi_InitSession()) &&
        (ok = Trk_InitSession(sessionID, subsessID)) && (ok = Voc_InitSession()) &&
        (ok = Mas_InitSession())) {
        if (subsessID == AUD_SUBSESSION_ALL) {
            if (gpSesBank0 != NULL) {
                if (gpSesBank0->uAram != 0) {
                    AudAram_Free(gpSesBank0->uAram);
                    gpSesBank0->uAram = 0;
                }
                AudMem_Free(gpSesBank0);
                gpSesBank0 = NULL;
            }
            gSesFlags = 0;
        }
        gSesFlags |= SES_SET_UP;
    }
    return ok;
}

// Pauses or resumes the sound: every voice, and the reverb. With spinupDelay (a disc error) resuming
// leaves the streamed voices paused until the drive is fine (Stm_Tick).
void Ses_Pause(u8 on, u8 spinupDelay) {
    Voc_PauseAll(on, spinupDelay);
    Rvb_Pause(on);
    if (on) {
        gSesFlags |= SES_PAUSED;
    } else {
        gSesFlags &= ~SES_PAUSED;
    }
}

// Takes uSize bytes of the sound engine's memory for the header of bank restype and returns where to
// load it, NULL when there is no room.
void* Ses_AllocBankHdr(u32 uSize, u32 restype) {
    switch (restype) {
    case 0:
        return gpSesBank0 = AudMem_Alloc(uSize);
    case 1:
        return gpSesBank1 = AudMem_Alloc(uSize);
    }
}

// The header of bank restype is loaded (bank 1 for any number but 0): turns its offsets into pointers.
// These are its instruments and their tones' samples, and each sound's tracks: what they play and
// their events. Then it prepares each sound (Emi_CheckTemplate).
void Ses_ProcessArticulationData(u32 restype) {
    TSesHdr* psesbase;
    u8 i;
    u8* pemitpool;
    u8 nInstr;
    u8* pInstrData;
    u8* ptrackcmdpool;
    u8 global;
    TEmitter* ptmpl;
    u32 j;
    TInstr* pInstr;
    TTrack* ptrk;
    TTrack* ptrkend;

    global = restype == 0;
    if (global) {
        psesbase = gpSesBank0;
    } else {
        psesbase = gpSesBank1;
    }
    pemitpool = (u8*)&psesbase->apSounds[psesbase->nSounds];
    pInstrData = pemitpool + psesbase->nSoundDataSize + psesbase->nInstrs * sizeof(TInstr*);
    ptrackcmdpool = pInstrData + psesbase->nInstrDataSize;
    // the offsets are stored in the pointer fields
    psesbase->ppInstrs = (TInstr**)((u8*)psesbase + (uptr)psesbase->ppInstrs);
    psesbase->pSamples = (SoundHeader*)(ptrackcmdpool + psesbase->nSamplesOffset);
    for (nInstr = 0; nInstr < psesbase->nInstrs; nInstr++) {
        pInstr = (TInstr*)(pInstrData + (uptr)psesbase->ppInstrs[nInstr]);
        for (j = 0; j < pInstr->nTones; j++) {
            pInstr->aTones[j].pHeader =
                (SoundHeader*)((u8*)psesbase->pSamples + (uptr)pInstr->aTones[j].pHeader);
        }
        psesbase->ppInstrs[nInstr] = pInstr;
    }
    for (i = 0; i < psesbase->nSounds; i++) {
        ptmpl = (TEmitter*)(pemitpool + (uptr)psesbase->apSounds[i]);
        ptrk = ptmpl->aTracks;
        ptrkend = ptrk + ptmpl->nTracks;
        for (; ptrk < ptrkend; ptrk++) {
            // a streamed track's play list is the same kind of offset
            ptrk->data.pInstr = (TInstr*)(pInstrData + (uptr)ptrk->data.pInstr);
            ptrk->pEvents = (TTrackCmd*)(ptrackcmdpool + (uptr)ptrk->pEvents);
        }
        Emi_CheckTemplate(ptmpl, i);
        psesbase->apSounds[i] = ptmpl;
    }
    if (global) {
        gSesFlags |= SES_BANK0_HDR;
    } else {
        gSesFlags |= SES_BANK1_HDR;
    }
}

// Takes uSize bytes of ARAM for the samples of bank restype (bank 1 for any number but 0) and returns
// their address. The bank's header is loaded first.
u32 Ses_AllocSampleAram(u32 uSize, u32 restype) {
    TSesHdr* psesbase;

    if (restype == 0) {
        psesbase = gpSesBank0;
    } else {
        psesbase = gpSesBank1;
    }
    return psesbase->uAram = AudAram_Alloc(uSize);
}

// The samples of bank restype (bank 1 for any number but 0) are loaded: makes each sample's addresses,
// counted from the start of the bank's samples, ARAM addresses. They are in 4-bit units, two to a
// byte. A sample that does not loop goes on to the silent block at its end. With no ARAM block the
// addresses stay as they are.
void Ses_ProcessSampleData(u32 restype) {
    TSesHdr* psesbase;
    u8 i;
    u8 global;
    SoundHeader* pSample;

    global = restype == 0;
    if (global) {
        psesbase = gpSesBank0;
    } else {
        psesbase = gpSesBank1;
    }
    pSample = psesbase->pSamples;
    if (psesbase->uAram == 0) {
        if (global) {
            gSesFlags |= SES_BANK0_SAMPLES;
        } else {
            gSesFlags |= SES_BANK1_SAMPLES;
        }
        return;
    }
    for (i = 0; i < psesbase->nSamples; pSample++, i++) {
        pSample->uStart += psesbase->uAram * 2;
        pSample->uEnd += psesbase->uAram * 2;
        if (pSample->bLoop != 0) {
            pSample->uLoop += psesbase->uAram * 2;
        } else {
            pSample->uLoop = ARAM_SILENCE_LOOP;
        }
    }
    if (global) {
        gSesFlags |= SES_BANK0_SAMPLES;
    } else {
        gSesFlags |= SES_BANK1_SAMPLES;
    }
}

// Takes uSize bytes of the sound engine's memory for the stream file's header and returns where to
// load it, NULL when there is no room or a header is loaded already.
TStmFileHdr* Ses_AllocStreamFileHdr(u32 uSize) {
    if (gpSesStreamFileHdr == NULL) {
        return gpSesStreamFileHdr = AudMem_Alloc(uSize);
    }
    return NULL;
}

// The stream file's header is loaded: opens the stream file and turns the header's offsets into
// pointers to its play lists. Nothing when the file is open already.
void Ses_ProcessStreamFileHdr(void) {
    s32 hFile;
    u8* pLists;
    u32 i;

    if (gSesStreamFile == -1) {
        hFile = File_Open("/AudioStm_GC.sab");
        pLists = (u8*)gpSesStreamFileHdr->apLists + gpSesStreamFileHdr->nPlayLists * sizeof(TStmPlayList*);
        for (i = 0; i < gpSesStreamFileHdr->nPlayLists; i++) {
            // the offsets are stored in the pointer fields
            gpSesStreamFileHdr->apLists[i] = (TStmPlayList*)(pLists + (uptr)gpSesStreamFileHdr->apLists[i]);
        }
        gSesStreamFile = hFile;
    }
}

// The read buffer for a streamed track: the same one whatever the size and play list.
u8* Ses_GetStreamBuffer(u32 uSize, u8 playlistID) {
    return gpSesStreamBuffer;
}

// A streamed track is done with its read buffer: empty, as the tracks share one that is never freed.
void Ses_FreeStreamBuffer_Empty(u8* pBuffer, u32 uSize, u8 playlistID) {
}

// Stream streamID of a play list (the last one when it is past the end). With psize, also its length:
// up to the next stream, the next play list's first, or the end of the file.
TStmPlayListEntry* Ses_GetStreamFromPlayList(TStmPlayList* plist, u16 streamID, u32* psize) {
    TStmPlayListEntry* pentry;
    u32 endoffset;

    if (streamID >= plist->nStreams) {
        streamID = plist->nStreams - 1;
    }
    pentry = &plist->aStreams[streamID];
    if (psize != NULL) {
        if (streamID < (u16)(plist->nStreams - 1)) {
            endoffset = pentry[1].uOffset;
        } else if (plist->nIndex < gpSesStreamFileHdr->nPlayLists - 1) {
            endoffset = Ses_GetStreamPlayList(plist->nIndex + 1)->aStreams[0].uOffset;
        } else {
            endoffset = File_GetLength(gSesStreamFile);
        }
        *psize = endoffset - pentry->uOffset;
    }
    return pentry;
}

// Turns reverb on or off for track trackID of sound tmplID, in the bank itself, so for every instance
// of the sound.
void Ses_TmplOvrTrackRvbMode(s16 tmplID, u8 trackID, u8 reverbOn) {
    TTrack* ptrk;

    ptrk = &Ses_GetEmitterTemplateFromID(tmplID)->aTracks[trackID];
    if (reverbOn == 0) {
        ptrk->uFlags |= TRACK_NO_REVERB;
    } else {
        ptrk->uFlags &= (u8)~TRACK_NO_REVERB;
    }
}

// The size of the read buffer play list playlistID needs. Every one gets a block for each of two
// channels.
u32 Ses_GetStreamBufferSize(u8 playlistID) {
    return 2 * sizeof(StmBlock);
}

// Play list playlistID of the stream file (the last one when it is past the end).
TStmPlayList* Ses_GetStreamPlayList(u8 playlistID) {
    if (playlistID >= gpSesStreamFileHdr->nPlayLists) {
        playlistID = gpSesStreamFileHdr->nPlayLists - 1;
    }
    return gpSesStreamFileHdr->apLists[playlistID];
}
