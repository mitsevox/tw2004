// uiEATrax.c: the EA Trax music display. It loads the song list and the EA Trax logo (the 'TRAX' and
// 'TRXT' stream objects) and, when a song starts, shows its artist, title and album for a while in a box
// that slides in from the left and fades out.

#include "engine.h"
#include "golfer.h"
#include "terrain.h"
#include "frontend/fe.h"
#include "trax.h"

// How long a song is shown, in frames: the whole time, sliding in at its start, fading out at its end.
#define TRAX_SHOW_FRAMES  240
#define TRAX_SLIDE_FRAMES 30
#define TRAX_FADE_FRAMES  15

TraxTrack gEATraxSongs[TRAX_NUM_TRACKS];
TraxState gEATraxDisplay;

static u8 UI_EATraxIsLogoLoaded(void);
static void UI_vEATraxLoadfromStream(TStreamData* pStream);
static void UI_vEATraxLoadLogoFromStream(TStreamData* pStream);
static f32 UI_EATraxGetBoxHeight(void);
static f32 UI_EATraxGetBoxWidth(void);
static f32 UI_EATraxGetBoxTop(void);
static f32 UI_EATraxGetBoxLeft(void);
static f32 UI_EATraxFadeAlpha(f32 fAlpha);
static void UI_EATraxDrawSongNames(void);
static f32 UI_EATraxGetTextOffsetY(void);
static f32 UI_EATraxGetTextOffsetX(void);

// Starts with no song shown and no logo, and picks the font: the menus have their own.
void UI_EATraxReset(void) {
    gEATraxDisplay.bShow = 0;
    gEATraxDisplay.nFrames = 0;
    gEATraxDisplay.nTrack = 0;
    gEATraxDisplay.nLogo = -1;
    if (gSession.nGameType == GAMESTATE_FE_SETUP) {
        gEATraxDisplay.nFont = 2;
        return;
    }
    gEATraxDisplay.nFont = 1;
}

void UI_EATraxFreeLogo(void) {
    if (UI_EATraxIsLogoLoaded()) {
        TG_vFreeTextureGroupID(gEATraxDisplay.nLogo);
    }
    gEATraxDisplay.nLogo = -1;
}

static u8 UI_EATraxIsLogoLoaded(void) {
    return gEATraxDisplay.nLogo != -1;
}

void UI_vEATraxRegisterStreamClients(void) {
    Stream_RegisterLoadChunkCallback('TRAX', UI_vEATraxLoadfromStream);
    Stream_RegisterLoadChunkCallback('TRXT', UI_vEATraxLoadLogoFromStream);
}

void UI_vEATraxUnRegisterStreamClients(void) {
    Stream_UnregisterLoadChunkCallback('TRAX');
    Stream_UnregisterLoadChunkCallback('TRXT');
}

// The 'TRAX' loader: keeps a copy of the song list.
static void UI_vEATraxLoadfromStream(TStreamData* pStream) {
    Mem_cpy(gEATraxSongs, pStream->pData, sizeof(gEATraxSongs));
    Circular_MemFreeFunc(pStream);
}

// The 'TRXT' loader: the EA Trax logo's texture bank.
static void UI_vEATraxLoadLogoFromStream(TStreamData* pStream) {
    gEATraxDisplay.nLogo = TG_iAddTextureGroupFromStreamData(pStream, NULL, 0);
    Circular_MemFreeFunc(pStream);
}

// Draws the song display and counts its frames: the box (the EA Trax logo when it is loaded, else plain
// light gray) with the song's names in it, until its time is up. It waits while the screen fades to
// black, and never shows in the demo set-up.
void UI_EATraxDraw(void) {
    f32 vColor[4];
    f32 aXY[8];
    f32 aUV[8];
    TX_STextureGroup* pBank;
    TX_STextureGroupTexture* pTex;

    if (gUIState.bFadeToBlack || (gSession.uFlags & SESSION_DEMO_SETUP)) {
        return;
    }
    if (gEATraxDisplay.bShow && gEATraxDisplay.nFrames < TRAX_SHOW_FRAMES) {
        if (UI_EATraxIsLogoLoaded()) {
            pBank = TG_spGetTextureGroup(gEATraxDisplay.nLogo);
            pTex = UI_GetTexBankFirstTexture(pBank);
        }
        RenderState_SetBlendFactors(GX_BL_SRCALPHA, GX_BL_INVSRCALPHA);
        DS_vSetAlphaTestMode(0, DS_COMPARE_GEQUAL, 0x80);
        DS_vSetZBufferMode(DS_COMPARE_ALWAYS);
        PR_vSetCurrentUsage(PR_USAGE_2D);
        DS_vEnableZBufferUpdate(0);
        if (UI_EATraxIsLogoLoaded()) {
            RenderState_SetBankTexture(pBank, pTex);
            RenderState_SetDrawFlags(DS_DRAW_TEXTURED | DS_DRAW_BLENDED);
        } else {
            RenderState_SetDrawFlags(DS_DRAW_BLENDED);
        }
        RenderState_Flush();
        if (UI_EATraxIsLogoLoaded()) {
            vColor[0] = 0.5f;
            vColor[1] = 0.5f;
            vColor[2] = 0.5f;
            vColor[3] = UI_EATraxFadeAlpha(0.5f);
        } else {
            vColor[0] = 0.9f;
            vColor[1] = 0.9f;
            vColor[2] = 0.9f;
            vColor[3] = UI_EATraxFadeAlpha(0.15f);
        }
        PR_vSetCurrentColor(vColor);
        PR_vFillVerticesWith2DRect(aXY, aUV, UI_EATraxGetBoxLeft(), UI_EATraxGetBoxTop(),
                            UI_EATraxGetBoxLeft() + UI_EATraxGetBoxWidth(),
                            UI_EATraxGetBoxTop() + UI_EATraxGetBoxHeight());
        PR_vAddPrimsToDisplayList(PR_RECTANGLES, aXY, NULL, aUV, 2);
        UI_EATraxDrawSongNames();
        gEATraxDisplay.nFrames++;
        return;
    }
    gEATraxDisplay.bShow = 0;
    gEATraxDisplay.nFrames = 0;
}

// The box's place and size are fractions of the screen. It is the same height with and without the logo.
static f32 UI_EATraxGetBoxHeight(void) {
    if (UI_EATraxIsLogoLoaded()) {
        return 0.13f;
    }
    return 0.13f;
}

static f32 UI_EATraxGetBoxWidth(void) {
    if (UI_EATraxIsLogoLoaded()) {
        return 0.4f;
    }
    return 0.3f;
}

static f32 UI_EATraxGetBoxTop(void) {
    if (UI_EATraxIsLogoLoaded()) {
        return 0.79f;
    }
    return 0.83f;
}

// The box starts just off the screen, its own width to the left, and slides in to its place.
static f32 UI_EATraxGetBoxLeft(void) {
    if (UI_EATraxIsLogoLoaded()) {
        if (gEATraxDisplay.nFrames <= TRAX_SLIDE_FRAMES) {
            return (0.02f - -0.4f) * (gEATraxDisplay.nFrames / (f32)TRAX_SLIDE_FRAMES) + -0.4f;
        }
        return 0.02f;
    }
    if (gEATraxDisplay.nFrames <= TRAX_SLIDE_FRAMES) {
        return (0.02f - -0.3f) * (gEATraxDisplay.nFrames / (f32)TRAX_SLIDE_FRAMES) + -0.3f;
    }
    return 0.02f;
}

// fAlpha, faded out as the display's time runs out.
static f32 UI_EATraxFadeAlpha(f32 fAlpha) {
    int nFramesLeft = TRAX_SHOW_FRAMES - gEATraxDisplay.nFrames;

    if (nFramesLeft <= TRAX_FADE_FRAMES) {
        fAlpha *= nFramesLeft / (f32)TRAX_FADE_FRAMES;
    }
    return fAlpha;
}

// Writes the artist, the title in quotes and the album under each other in the box, in black. The text
// color goes back to white after it.
static void UI_EATraxDrawSongNames(void) {
    f32 vColor[4] = {0.0f, 0.0f, 0.0f, 0.5f};
    s8 nTrack = gEATraxDisplay.nTrack;
    char szQuotedTitle[0xA0];

    vColor[3] = UI_EATraxFadeAlpha(0.5f);
    FO_vSetCurrentAddMode(FO_ADD_AT_ONCE);
    FO_vSetCurrentScaleFactor(0.8f, 0.8f);
    FO_vSetCurrentColorRGB(vColor);
    FO_SetCurrentFont(gEATraxDisplay.nFont);
    FO_vAddStringToDisplayList(UI_EATraxGetBoxLeft() + UI_EATraxGetTextOffsetX(),
                               UI_EATraxGetBoxTop() + UI_EATraxGetTextOffsetY(),
                               gEATraxSongs[nTrack].szArtist);
    sprintf(szQuotedTitle, "\"%s\"", gEATraxSongs[nTrack].szTitle);
    FO_vAddStringToDisplayList(UI_EATraxGetBoxLeft() + UI_EATraxGetTextOffsetX(),
                               0.029f + (UI_EATraxGetBoxTop() + UI_EATraxGetTextOffsetY()), szQuotedTitle);
    FO_vAddStringToDisplayList(UI_EATraxGetBoxLeft() + UI_EATraxGetTextOffsetX(),
                               0.058f + (UI_EATraxGetBoxTop() + UI_EATraxGetTextOffsetY()),
                               gEATraxSongs[nTrack].szAlbum);
    FO_vSetCurrentAddMode(FO_ADD_QUEUED);
    FO_vSetCurrentColor(FO_COLOR_WHITE);
}

// The first line's place down from the box's top, the same with and without the logo.
static f32 UI_EATraxGetTextOffsetY(void) {
    if (UI_EATraxIsLogoLoaded()) {
        return 0.025f;
    }
    return 0.025f;
}

// The text's place right from the box's left: farther in when the box has the logo.
static f32 UI_EATraxGetTextOffsetX(void) {
    if (UI_EATraxIsLogoLoaded()) {
        return 0.1f;
    }
    return 0.02f;
}

// Shows song nTrack's names from the start as it begins to play, or hides the display (bShow 0) before
// a movie.
void UI_EATraxShowSong(int bShow, s8 nTrack) {
    gEATraxDisplay.bShow = bShow;
    gEATraxDisplay.nTrack = nTrack;
    gEATraxDisplay.nFrames = 0;
}

// How many Displ_DisableInterrupts calls are open (LLDisp_Gc.c).
s32 gInterruptsOffDepth;
s32* gpInterruptsOffDepth = &gInterruptsOffDepth;
