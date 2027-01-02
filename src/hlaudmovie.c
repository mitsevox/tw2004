// hlaudmovie.c: the movie player's sound. Two voices, left and right, each loop over a ring of blocks
// in ARAM, which the movie's sound chunks fill as they are read from the disc.

#include "core/audtrack.h"
#include "core/audhardware.h"

MovieSound gMovieSound;                 // the movie's two voices and their rings

static void Mov_BlockSentCallback(u32 nChannel);

// Channel nChannel (MOVIE_CHANNEL_*) of a block Mov_SendSoundBlock sent while the movie plays has
// reached ARAM. The left channel's arrival moves nSendBlock on round the ring.
static void Mov_BlockSentCallback(u32 nChannel) {
    if (gMovieSound.nState == MOVIESOUND_PLAYING && nChannel == MOVIE_CHANNEL_LEFT) {
        gMovieSound.nUnreadSent += MOVIE_BLOCK_SIZE;
        if (++gMovieSound.nSendBlock >= MOVIE_NUM_BLOCKS) {
            gMovieSound.nSendBlock = 0;
        }
    }
}

// The movie sound's start-up step in Aud_InitOnce: nothing to set up. Always 1.
u8 Mov_InitModule(void) {
    return 1;
}

// Gets the sound ready for a movie: takes its two voices and gives each its ring in ARAM, the right
// one's after the left one's. The rings then fill until Mov_Start. If a voice can't be had the sound
// stays off.
void Mov_Init(void) {
    TVocAlloc request;

    request.vols.nVolume = VOLUME_MAX;
    request.flags.n = 0;
    request.nStealLevel = VOC_STEAL_NEVER;
    request.flags.b.bNoReverb = 1;
    request.flags.b.bUnreadMovie = 1;
    request.flags.b.bLoops = 1;
    request.pfnCallback = NULL;
    request.pUser = NULL;
    request.nIndex = 0;
    AudLock_Lock("Mov_Init");
    gMovieSound.pLeft = Voc_Alloc(&request);
    gMovieSound.pRight = Voc_Alloc(&request);
    if (gMovieSound.pLeft != NULL && gMovieSound.pRight != NULL) {
        gMovieSound.pLeft->uAram = AudAram_GetMovieBuffer();
        gMovieSound.pRight->uAram = gMovieSound.pLeft->uAram + MOVIE_NUM_BLOCKS * MOVIE_BLOCK_SIZE;
        gMovieSound.nUnreadPlayed = 0;
        gMovieSound.nUnreadSent = 0;
        gMovieSound.nPlayBlock = 0;
        gMovieSound.nSendBlock = 0;
        gMovieSound.nState = MOVIESOUND_FILLING;
    }
    AudLock_Unlock("Mov_Init");
}

// Ends the movie's sound: gives its two voices back and sets the rings back to their start.
void Mov_Exit(void) {
    AudLock_Lock("Mov_Exit");
    if (gMovieSound.pLeft != NULL) {
        gMovieSound.pLeft->uAram = 0;
        Voc_Delete(gMovieSound.pLeft);
        gMovieSound.pLeft = NULL;
    }
    if (gMovieSound.pRight != NULL) {
        gMovieSound.pRight->uAram = 0;
        Voc_Delete(gMovieSound.pRight);
        gMovieSound.pRight = NULL;
    }
    gMovieSound.nUnreadPlayed = 0;
    gMovieSound.nUnreadSent = 0;
    gMovieSound.nPlayBlock = 0;
    gMovieSound.nSendBlock = 0;
    gMovieSound.nState = MOVIESOUND_OFF;
    AudLock_Unlock("Mov_Exit");
}

// Starts the movie's sound, at its first frame: both voices loop over their rings at 22050 Hz, one
// panned hard left and the other hard right.
void Mov_Start(void) {
    TVocMod params;

    AudLock_Lock("Mov_Start");
    Voc_StartStream(gMovieSound.pLeft, MOVIE_NUM_BLOCKS * MOVIE_BLOCK_SIZE, 22050, 1);
    Voc_StartStream(gMovieSound.pRight, MOVIE_NUM_BLOCKS * MOVIE_BLOCK_SIZE, 22050, 1);
    params.flags.n = 0;
    params.flags.b.bVolume = 1;
    params.nVolume = 0x2FFF;
    params.nPan = 0;
    params.nSPan = 0x7F;
    Voc_Render(gMovieSound.pLeft, &params);
    params.nVolume = 0x2FFF;
    params.nPan = 0x7F;
    params.nSPan = 0x7F;
    Voc_Render(gMovieSound.pRight, &params);
    gMovieSound.nState = MOVIESOUND_PLAYING;
    AudLock_Unlock("Mov_Start");
}

// Takes a chunk of the movie's sound as the stream loader reads it: sets each voice's decoder from it
// and sends each channel's data to the next block of its ring. Nothing while the sound is off.
void Mov_SendSoundBlock(MovieSoundBlock* pBlock) {
    int nPlace;
    u8* pDataL;
    u8* pDataR;
    u32 uAramL;
    u32 uAramR;

    if (gMovieSound.nState == MOVIESOUND_OFF) return;
    if (gMovieSound.nSendBlock == 0) {
        nPlace = MOVIE_PLACE_FIRST;
    } else {
        nPlace = MOVIE_PLACE_MIDDLE;
        if (gMovieSound.nSendBlock == MOVIE_NUM_BLOCKS - 1) {
            nPlace = MOVIE_PLACE_LAST;
        }
    }
    pDataL = pBlock->aDataL;
    pDataR = pDataL + MOVIE_BLOCK_SIZE;
    uAramL = gMovieSound.pLeft->uAram + gMovieSound.nSendBlock * MOVIE_BLOCK_SIZE;
    uAramR = gMovieSound.pRight->uAram + gMovieSound.nSendBlock * MOVIE_BLOCK_SIZE;
    HwVoice_SetMovieDecoder(gMovieSound.pLeft->nHwVoice, pBlock, MOVIE_CHANNEL_LEFT, nPlace);
    HwVoice_SetMovieDecoder(gMovieSound.pRight->nHwVoice, pBlock, MOVIE_CHANNEL_RIGHT, nPlace);
    if (gMovieSound.nState == MOVIESOUND_FILLING) {
        AudDma_ToAram(uAramL, pDataL, MOVIE_BLOCK_SIZE, NULL, MOVIE_CHANNEL_LEFT);
        AudDma_ToAram(uAramR, pDataR, MOVIE_BLOCK_SIZE, NULL, MOVIE_CHANNEL_RIGHT);
    } else {
        AudDma_ToAram(uAramL, pBlock->aDataL, MOVIE_BLOCK_SIZE, Mov_BlockSentCallback, MOVIE_CHANNEL_LEFT);
        AudDma_ToAram(uAramR, pDataR, MOVIE_BLOCK_SIZE, Mov_BlockSentCallback, MOVIE_CHANNEL_RIGHT);
    }
    // while filling, no callback moves the ring on, so it is done here
    if (gMovieSound.nState == MOVIESOUND_FILLING) {
        gMovieSound.nUnreadSent += MOVIE_BLOCK_SIZE;
        if (++gMovieSound.nSendBlock >= MOVIE_NUM_BLOCKS) {
            gMovieSound.nSendBlock = 0;
        }
    }
}

// Once per movie update: moves nPlayBlock on once the left voice has played past that block.
void Mov_Tick(void) {
    u32 uStart;

    AudLock_Lock("Mov_Tick");
    switch (gMovieSound.nState) {
    case MOVIESOUND_PLAYING:
        uStart = gMovieSound.nPlayBlock * MOVIE_BLOCK_SIZE;
        if (HwVoice_GetPlayPos(gMovieSound.pLeft->nHwVoice) - gMovieSound.pLeft->uAram - uStart >=
            MOVIE_BLOCK_SIZE) {
            gMovieSound.nUnreadPlayed += MOVIE_BLOCK_SIZE;
            if (++gMovieSound.nPlayBlock >= MOVIE_NUM_BLOCKS) {
                gMovieSound.nPlayBlock = 0;
            }
        }
        break;
    }
    AudLock_Unlock("Mov_Tick");
}
