// char_skin.c: in a single view, one golfer at a time has its body skin's render data (what
// SKN_AllocRenderData gives a skin for posing and drawing): the player readied for its turn
// (Character_PrepareForRendering). When a hole ends (Character_ExitHole), every golfer's is freed.
//
// The first six functions are empty: the skin's steps in the characters' life, each called beside
// the matching step of the character textures (CharacterTex_*) or of the characters' set-up, do
// nothing in this game.

#include "golfer.h"
#include "character.h"
#include "charstate.h"

void CharacterSkin_PostExitHole(void) {
}

void CharacterSkin_Update(void) {
}

void CharacterSkin_PreHoleInit(void) {
}

void CharacterSkin_PostInit(void) {
}

void CharacterSkin_Init(void) {
}

void CharacterSkin_Close(void) {
}

// In a single view (no split screen), frees the render data of every player's golfer's body skin
// and takes the skinning matrices back from the golfer's model.
void CharacterSkin_FreeAll(void) {
    int i;

    if (gSession.nSplitScreen == 0) {
        for (i = 0; i < gSession.nNumPlayers; i++) {
            SKN_FreeRenderData(gPlayers[i].pCharacterAnim->pSkin);
            SKEL_SetSkinningMatrices(gPlayers[i].pCharacterAnim->pSkeleton, NULL, 0);
        }
    }
}

// In a single view, makes nPlayer's golfer the only one whose body skin has its render data. When
// that is not so already, every other player's skin's render data is freed, nPlayer's is allocated,
// its character loses CHARACTER_CLEARED_ON_SKIN_LOAD, and its model is handed the skin's skinning
// matrices, one per bone, which are then filled in from the model's bone matrices.
void CharacterSkin_LoadOnlyPlayer(int nPlayer) {
    int i;

    if (gSession.nSplitScreen == 0) {
        for (i = 0; i < gSession.nNumPlayers; i++) {
            if (i == nPlayer && !(gPlayers[i].pCharacterAnim->pSkin->uFlags & SKIN_HAS_RENDER_DATA)) {
                break;
            }
            if (i != nPlayer && (gPlayers[i].pCharacterAnim->pSkin->uFlags & SKIN_HAS_RENDER_DATA)) {
                break;
            }
        }
        if (i != gSession.nNumPlayers) {
            for (i = 0; i < gSession.nNumPlayers; i++) {
                if (i != nPlayer) {
                    SKN_FreeRenderData(gPlayers[i].pCharacterAnim->pSkin);
                    SKEL_SetSkinningMatrices(gPlayers[nPlayer].pCharacterAnim->pSkeleton, NULL, 0);
                }
            }
            SKN_AllocRenderData(gPlayers[nPlayer].pCharacterAnim->pSkin, 1);
            gPlayers[nPlayer].pCharacterAnim->uCharFlags &= ~CHARACTER_CLEARED_ON_SKIN_LOAD;
            SKEL_SetSkinningMatrices(gPlayers[nPlayer].pCharacterAnim->pSkeleton,
                                     gPlayers[nPlayer].pCharacterAnim->pSkin->pSkinMatrices,
                                     gPlayers[nPlayer].pCharacterAnim->pSkin->pModel->nBones);
            SKEL_UpdateAllSkinningMatrices(gPlayers[nPlayer].pCharacterAnim->pSkeleton);
        }
    }
}
