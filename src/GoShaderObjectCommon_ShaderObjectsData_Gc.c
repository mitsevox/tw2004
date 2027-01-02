// GoShaderObjectCommon_ShaderObjectsData_Gc.c: turns a model part's drawing commands (shaderdata.h) into the
// GX display list it is drawn from, and sets up the texture stages (TEV) for its textures.

#include "engine.h"
#include "gx.h"
#include "core/startup.h"
#include "dynobj.h"
#include "shaderdata.h"

// Which vertex arrays the list being built has. An array it has needs an index in every vertex.
u8 gbShaderDataHasColors;
u8 gbShaderDataHasNormals;
u8 gbShaderDataHasTexCoords;
// What ShaderData_SetTexture last set up: the stages for a TX_TEXTURE_PAIRED or GX_TF_C8 texture, or for any
// other, and with the latter whether for GX_TF_I4 and GX_TF_I8; and the texture.
u8 gbShaderDataPairedStagesSet;
u8 gbShaderDataSingleStageSet;
u8 gbShaderDataIntensityStageSet;
TX_STextureGroup* gpShaderDataTexBank;
TX_STextureGroupTexture* gpShaderDataTex;
int gShaderDataPaletteTexMap;       // the texture map a GX_TF_C8 texture is loaded into: always 0
MorphAnim* gpShaderDataMorphAnim;   // records the morph offsets of the list's vertices; NULL until a
                                    // SHADERCMD_MORPH

static inline int ShaderData_Abs(int nValue) {
    int nSign = nValue >> 31;

    return (nSign + nValue) ^ nSign;
}

// fake match: an inline that only reads one u16 of the command, to move nFormat to another register.
static inline u16 ShaderData_ReadHalfword(u16* pCmd, int nIndex) {
    return pCmd[nIndex];
}

static int ShaderData_FindPairedTexture(TX_STextureGroup* pBank, TX_STextureGroupTexture* pTex);
static void ShaderData_SetTwoTextures(TX_STextureGroup* pBank, TX_STextureGroupTexture* pTex,
                                      TX_STextureGroup* pBank2, TX_STextureGroupTexture* pTex2);
static u16* ShaderData_ProcessPrimitiveCmd(u16* pCmd, u16* pEnd);
static u16* ShaderData_ProcessTextureCmd(u16* pCmd, u16* pEnd, u8 bSecond, u8* pbFirst);
static u16* ShaderData_ProcessTexAnimCmd(u16* pCmd, u16* pEnd);
static u16* ShaderData_ProcessSkippedCmd(u16* pCmd, u16* pEnd);
static u16* ShaderData_ProcessBlendModeCmd(u16* pCmd, u16* pEnd);
static void ShaderData_GXTexCoord1x16(u16 nIndex);
static void ShaderData_GXColor1x16(u16 nIndex);
static void ShaderData_GXNormal1x16(u16 nIndex);
static void ShaderData_GXPosition1x16(u16 nIndex);

// The texture that goes with pTex, another of its bank with the same name: its index, or -1.
static int ShaderData_FindPairedTexture(TX_STextureGroup* pBank, TX_STextureGroupTexture* pTex) {
    int i;

    for (i = 0; i < pBank->nTextures; i++) {
        if (pBank->pTextures[i].uName == pTex->uName && pTex != &pBank->pTextures[i]) return i;
    }
    return -1;
}

// Sets up the texture stages for one texture (no bank: the vertex color alone) and loads it. Nothing is
// done when it is the texture already set up; bFirst forgets what was set up. A TX_TEXTURE_PAIRED texture
// is loaded with the one it goes with, which gives the alpha, unless pTex is the GX_TF_I4 one of the two:
// then pTex does. Alone, a GX_TF_I4 or GX_TF_I8 texture gives only alpha, a GX_TF_C8 one is drawn blended,
// and any other gives color and alpha. Stages set up while *gpConstantAlphaActive is set use the constant
// color's alpha, not the vertices', except a GX_TF_C8 texture's. A texture whose nGXObj is past its bank's
// textures draws the vertex color alone.
void ShaderData_SetTexture(TX_STextureGroup* pBank, TX_STextureGroupTexture* pTex, u8 bFirst) {
    char szName[20];
    TX_STextureGroupTextureExtra* pObj;
    int nPair;

    if (bFirst) {
        gbShaderDataIntensityStageSet = gbShaderDataSingleStageSet = gbShaderDataPairedStagesSet = 0;
        // An address no bank or texture has, so the test below fails.
        gpShaderDataTexBank = (TX_STextureGroup*)&bFirst;
        gpShaderDataTex = (TX_STextureGroupTexture*)&bFirst;
        gShaderDataPaletteTexMap = 0;
    }
    if (pBank != gpShaderDataTexBank || pTex != gpShaderDataTex) {
        gpShaderDataTexBank = pBank;
        gpShaderDataTex = pTex;
        if (pBank != NULL) {
            if (pTex->nGXObj >= pBank->nTextures) {
                SKA_UnpackSwappedName(&pTex->uName, szName);
            } else {
                pObj = &pBank->pGXObjs[pTex->nGXObj];
                if (pTex->uFlags & TX_TEXTURE_PAIRED) {
                    nPair = ShaderData_FindPairedTexture(pBank, pTex);
                    if (nPair != -1) {
                        if (pTex->nFormat == GX_TF_I4) {
                            GXLoadTexObj(&pObj->tex, GX_TEXMAP1);
                            GXLoadTexObj(&pBank->pGXObjs[nPair].tex, GX_TEXMAP0);
                        } else {
                            GXLoadTexObj(&pObj->tex, GX_TEXMAP0);
                            GXLoadTexObj(&pBank->pGXObjs[nPair].tex, GX_TEXMAP1);
                        }
                        if (!gbShaderDataPairedStagesSet) {
                            gbShaderDataPairedStagesSet = 1;
                            gbShaderDataSingleStageSet = 0;
                            gbShaderDataIntensityStageSet = 0;
                            GXSetNumTexGens(1);
                            GXSetNumTevStages(2);
                            GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
                            GXSetTevOrder(GX_TEVSTAGE1, GX_TEXCOORD0, GX_TEXMAP1, GX_COLOR0A0);
                            if (*gpConstantAlphaActive) {
                                GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_ZERO);
                                GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1,
                                                GX_TEVPREV);
                                GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_KONST, GX_CA_KONST,
                                                GX_CA_ZERO);
                                GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1,
                                                GX_TEVPREV);
                                GXSetTevColorIn(GX_TEVSTAGE1, GX_CC_ZERO, GX_CC_CPREV, GX_CC_ONE, GX_CC_ZERO);
                                GXSetTevColorOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1,
                                                GX_TEVPREV);
                                GXSetTevAlphaIn(GX_TEVSTAGE1, GX_CA_TEXA, GX_CA_ZERO, GX_CA_KONST,
                                                GX_CA_ZERO);
                                GXSetTevAlphaOp(GX_TEVSTAGE1, GX_TEV_COMP_A8_GT, GX_TB_ZERO, GX_CS_SCALE_2, 1,
                                                GX_TEVPREV);
                            } else {
                                GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_ZERO);
                                GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1,
                                                GX_TEVPREV);
                                GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_KONST, GX_CA_KONST,
                                                GX_CA_ZERO);
                                GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1,
                                                GX_TEVPREV);
                                GXSetTevColorIn(GX_TEVSTAGE1, GX_CC_ZERO, GX_CC_CPREV, GX_CC_ONE, GX_CC_ZERO);
                                GXSetTevColorOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1,
                                                GX_TEVPREV);
                                GXSetTevAlphaIn(GX_TEVSTAGE1, GX_CA_ZERO, GX_CA_TEXA, GX_CA_RASA, GX_CA_ZERO);
                                GXSetTevAlphaOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1,
                                                GX_TEVPREV);
                            }
                        }
                    }
                } else {
                    if (pTex->nFormat == GX_TF_I4 || pTex->nFormat == GX_TF_I8) {
                        GXLoadTexObj(&pObj->tex, GX_TEXMAP0);
                        if (!gbShaderDataSingleStageSet || !gbShaderDataIntensityStageSet) {
                            gbShaderDataPairedStagesSet = 0;
                            gbShaderDataSingleStageSet = 1;
                            gbShaderDataIntensityStageSet = 1;
                            GXSetNumTexGens(1);
                            GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
                            GXSetNumTevStages(1);
                            if (*gpConstantAlphaActive) {
                                GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_RASC, GX_CC_ONE, GX_CC_ZERO);
                                GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1,
                                                GX_TEVPREV);
                                GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_TEXA, GX_CA_KONST,
                                                GX_CA_ZERO);
                                GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1,
                                                GX_TEVPREV);
                            } else {
                                GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_RASC, GX_CC_ONE, GX_CC_ZERO);
                                GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1,
                                                GX_TEVPREV);
                                GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_TEXA, GX_CA_RASA, GX_CA_ZERO);
                                GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1,
                                                GX_TEVPREV);
                            }
                        }
                    } else if (pTex->nFormat == GX_TF_C8) {
                        if (pTex->nPalette != -1) {
                            GXLoadTlut(&pBank->pGXTluts[pTex->nGXObj].tlut, GX_TLUT0);
                        }
                        GXLoadTexObj(&pObj->tex, gShaderDataPaletteTexMap);
                        if (!gbShaderDataPairedStagesSet) {
                            gbShaderDataPairedStagesSet = 1;
                            gbShaderDataSingleStageSet = 0;
                            gbShaderDataIntensityStageSet = 0;
                            GXSetNumTexGens(1);
                            GXSetNumTevStages(1);
                            GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
                            GXSetTevColorIn(GX_TEVSTAGE1, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_TEXC);
                            GXSetTevColorOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1,
                                            GX_TEVPREV);
                            GXSetTevAlphaIn(GX_TEVSTAGE1, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_TEXA);
                            GXSetTevAlphaOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1,
                                            GX_TEVPREV);
                            GXSetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
                            GXSetAlphaCompare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 0x7F);
                            GXSetZCompLoc(1);
                        }
                    } else {
                        GXLoadTexObj(&pObj->tex, GX_TEXMAP0);
                        if (!gbShaderDataSingleStageSet || gbShaderDataIntensityStageSet) {
                            gbShaderDataPairedStagesSet = 0;
                            gbShaderDataSingleStageSet = 1;
                            gbShaderDataIntensityStageSet = 0;
                            GXSetNumTexGens(1);
                            GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
                            GXSetNumTevStages(1);
                            if (*gpConstantAlphaActive) {
                                GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_ZERO);
                                GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1,
                                                GX_TEVPREV);
                                GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_TEXA, GX_CA_KONST,
                                                GX_CA_ZERO);
                                GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1,
                                                GX_TEVPREV);
                            } else {
                                GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_ZERO);
                                GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1,
                                                GX_TEVPREV);
                                GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_TEXA, GX_CA_RASA, GX_CA_ZERO);
                                GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1,
                                                GX_TEVPREV);
                            }
                        }
                    }
                }
                return;
            }
        }
        GXSetNumTexGens(0);
        GXSetNumTevStages(1);
        GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR0A0);
        if (*gpConstantAlphaActive) {
            GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_RASC);
            GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
            GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_KONST);
            GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
        } else {
            GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_RASC);
            GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
            GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_RASA);
            GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
        }
        gbShaderDataPairedStagesSet = 0;
        gbShaderDataSingleStageSet = 0;
        gbShaderDataIntensityStageSet = 0;
    }
}

// Sets up the texture stages for two textures, each with its own texture coordinates: the second drawn over
// the first by its alpha or, when it is TX_TEXTURE_PAIRED, by the alpha of the GX object after its own. The
// result's alpha is the first's times the constant color's. With either texture missing, or a first one that
// is TX_TEXTURE_PAIRED, the vertex color alone is drawn, with the constant color's alpha while
// *gpConstantAlphaActive is set.
static void ShaderData_SetTwoTextures(TX_STextureGroup* pBank, TX_STextureGroupTexture* pTex,
                                      TX_STextureGroup* pBank2, TX_STextureGroupTexture* pTex2) {
    TX_STextureGroupTextureExtra* pObj;
    TX_STextureGroupTextureExtra* pObj2;

    if (pBank != NULL && pBank2 != NULL && !(pTex->uFlags & TX_TEXTURE_PAIRED)) {
        pObj = &pBank->pGXObjs[pTex->nGXObj];
        pObj2 = &pBank2->pGXObjs[pTex2->nGXObj];
        if (!(pTex2->uFlags & TX_TEXTURE_PAIRED)) {
            GXLoadTexObj(&pObj->tex, GX_TEXMAP0);
            GXLoadTexObj(&pObj2->tex, GX_TEXMAP1);
            GXSetNumTexGens(2);
            GXSetNumTevStages(3);
            GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
            GXSetTevOrder(GX_TEVSTAGE1, GX_TEXCOORD1, GX_TEXMAP1, GX_COLOR0A0);
            GXSetTevOrder(GX_TEVSTAGE2, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR0A0);
            GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_ZERO);
            GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVREG0);
            GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_TEXA, GX_CA_RASA, GX_CA_ZERO);
            GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVREG0);
            GXSetTevColorIn(GX_TEVSTAGE1, GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_ZERO);
            GXSetTevColorOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVREG1);
            GXSetTevAlphaIn(GX_TEVSTAGE1, GX_CA_ZERO, GX_CA_TEXA, GX_CA_RASA, GX_CA_ZERO);
            GXSetTevAlphaOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVREG1);
            GXSetTevColorIn(GX_TEVSTAGE2, GX_CC_C0, GX_CC_C1, GX_CC_A1, GX_CC_ZERO);
            GXSetTevColorOp(GX_TEVSTAGE2, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
            GXSetTevAlphaIn(GX_TEVSTAGE2, GX_CA_ZERO, GX_CA_KONST, GX_CA_A0, GX_CA_ZERO);
            GXSetTevAlphaOp(GX_TEVSTAGE2, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
        } else {
            GXLoadTexObj(&pObj->tex, GX_TEXMAP0);
            GXLoadTexObj(&pObj2->tex, GX_TEXMAP1);
            GXLoadTexObj(&pObj2[1].tex, GX_TEXMAP2);
            GXSetNumTexGens(2);
            GXSetNumTevStages(4);
            GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD1, GX_TEXMAP2, GX_COLOR0A0);
            GXSetTevOrder(GX_TEVSTAGE1, GX_TEXCOORD1, GX_TEXMAP1, GX_COLOR0A0);
            GXSetTevOrder(GX_TEVSTAGE2, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
            GXSetTevOrder(GX_TEVSTAGE3, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR0A0);
            GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO);
            GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVREG0);
            GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_TEXA, GX_CA_RASA, GX_CA_ZERO);
            GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVREG0);
            GXSetTevColorIn(GX_TEVSTAGE1, GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_ZERO);
            GXSetTevColorOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVREG1);
            GXSetTevAlphaIn(GX_TEVSTAGE1, GX_CA_ZERO, GX_CA_KONST, GX_CA_KONST, GX_CA_ZERO);
            GXSetTevAlphaOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVREG1);
            GXSetTevColorIn(GX_TEVSTAGE2, GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, GX_CC_ZERO);
            GXSetTevColorOp(GX_TEVSTAGE2, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVREG2);
            GXSetTevAlphaIn(GX_TEVSTAGE2, GX_CA_ZERO, GX_CA_TEXA, GX_CA_RASA, GX_CA_ZERO);
            GXSetTevAlphaOp(GX_TEVSTAGE2, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVREG2);
            GXSetTevColorIn(GX_TEVSTAGE3, GX_CC_C2, GX_CC_C1, GX_CC_A0, GX_CC_ZERO);
            GXSetTevColorOp(GX_TEVSTAGE3, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
            GXSetTevAlphaIn(GX_TEVSTAGE3, GX_CA_ZERO, GX_CA_KONST, GX_CA_A2, GX_CA_ZERO);
            GXSetTevAlphaOp(GX_TEVSTAGE3, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
        }
    } else {
        GXSetNumTexGens(0);
        GXSetNumTevStages(1);
        GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR0A0);
        if (*gpConstantAlphaActive) {
            GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_RASC);
            GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
            GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_KONST);
            GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
        } else {
            GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_RASC);
            GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
            GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_RASA);
            GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, 1, GX_TEVPREV);
        }
    }
}

// SHADERCMD_PRIMITIVE: writes the primitive to the display list. An array the list has but the vertex format
// leaves out gets index 0. The morph offset of a vertex is recorded; without texture coordinates, only when
// one of its three parts is above 2 either way. Each of these functions takes a command's arguments and the
// commands' end, which none of them reads, and returns where the next command starts.
static u16* ShaderData_ProcessPrimitiveCmd(u16* pCmd, u16* pEnd) {
    u16 aOffset[2];
    u16 nPrim;
    u16 nFormat;
    u16 nVerts;
    u16 nPos;
    u16 nTex;
    u16 nColor;
    u16 nNormal;
    u16 nTex2;

    nPrim = pCmd[0];
    nFormat = ShaderData_ReadHalfword(pCmd, 1);
    nVerts = pCmd[2];
    pCmd += 3;
    switch (nPrim) {
    case SHADERCMD_PRIM_POINTS:
        GxUtil_Begin(GX_POINTS, GX_VTXFMT0, nVerts);
        break;
    case SHADERCMD_PRIM_LINE_STRIP:
        GxUtil_Begin(GX_LINESTRIP, GX_VTXFMT0, nVerts);
        break;
    case SHADERCMD_PRIM_TRIANGLES:
        GxUtil_Begin(GX_TRIANGLES, GX_VTXFMT0, nVerts);
        break;
    case SHADERCMD_PRIM_TRIANGLE_STRIP:
        GxUtil_Begin(GX_TRIANGLESTRIP, GX_VTXFMT0, nVerts);
        break;
    }
    switch (nFormat) {
    case SD_FORMAT_POS_RGBA:
        while (nVerts != 0) {
            nPos = pCmd[0];
            nColor = pCmd[1];
            pCmd += 2;
            ShaderData_GXPosition1x16(nPos);
            if (gbShaderDataHasNormals) {
                ShaderData_GXNormal1x16(0);
            }
            ShaderData_GXColor1x16(nColor);
            if (gbShaderDataHasTexCoords) {
                ShaderData_GXTexCoord1x16(0);
            }
            nVerts--;
        }
        break;
    case SD_FORMAT_POS_UV_RGBA:
    case SD_FORMAT_POS_UV_RGBA_3:
        while (nVerts != 0) {
            nPos = pCmd[0];
            nTex = pCmd[1];
            nColor = pCmd[2];
            pCmd += 3;
            ShaderData_GXPosition1x16(nPos);
            if (gbShaderDataHasNormals) {
                ShaderData_GXNormal1x16(0);
            }
            ShaderData_GXColor1x16(nColor);
            ShaderData_GXTexCoord1x16(nTex);
            nVerts--;
        }
        break;
    case SD_FORMAT_POS_DELTAPOS_UV_RGBA:
        while (nVerts != 0) {
            nPos = pCmd[0];
            aOffset[0] = pCmd[1];
            aOffset[1] = pCmd[2];
            nTex = pCmd[3];
            nColor = pCmd[4];
            pCmd += 5;
            ShaderData_GXPosition1x16(nPos);
            if (gbShaderDataHasNormals) {
                ShaderData_GXNormal1x16(0);
            }
            ShaderData_GXColor1x16(nColor);
            ShaderData_GXTexCoord1x16(nTex);
            MorphAnim_RecordVertex(gpShaderDataMorphAnim, nPos, (s8*)aOffset);
            nVerts--;
        }
        break;
    case SD_FORMAT_POS_DELTAPOS_RGBA:
        while (nVerts != 0) {
            nPos = pCmd[0];
            aOffset[0] = pCmd[1];
            aOffset[1] = pCmd[2];
            nColor = pCmd[3];
            pCmd += 4;
            ShaderData_GXPosition1x16(nPos);
            if (gbShaderDataHasNormals) {
                ShaderData_GXNormal1x16(0);
            }
            ShaderData_GXColor1x16(nColor);
            if (gbShaderDataHasTexCoords) {
                ShaderData_GXTexCoord1x16(0);
            }
            if (ShaderData_Abs(((s8*)aOffset)[0]) > 2 || ShaderData_Abs(((s8*)aOffset)[1]) > 2 ||
                ShaderData_Abs(((s8*)aOffset)[2]) > 2) {
                MorphAnim_RecordVertex(gpShaderDataMorphAnim, nPos, (s8*)aOffset);
            }
            nVerts--;
        }
        break;
    case SD_FORMAT_NORMAL_POS_UV:
        while (nVerts != 0) {
            nNormal = pCmd[0];
            nPos = pCmd[1];
            nTex = pCmd[2];
            pCmd += 3;
            ShaderData_GXPosition1x16(nPos);
            ShaderData_GXNormal1x16(nNormal);
            if (gbShaderDataHasColors) {
                ShaderData_GXColor1x16(0);
            }
            ShaderData_GXTexCoord1x16(nTex);
            nVerts--;
        }
        break;
    case SD_FORMAT_POS_NORMAL:
        while (nVerts != 0) {
            nPos = pCmd[0];
            nNormal = pCmd[1];
            pCmd += 2;
            ShaderData_GXPosition1x16(nPos);
            ShaderData_GXNormal1x16(nNormal);
            if (gbShaderDataHasColors) {
                ShaderData_GXColor1x16(0);
            }
            if (gbShaderDataHasTexCoords) {
                ShaderData_GXTexCoord1x16(0);
            }
            nVerts--;
        }
        break;
    case SD_FORMAT_POS:
        while (nVerts != 0) {
            nPos = *pCmd;
            pCmd += 1;
            ShaderData_GXPosition1x16(nPos);
            if (gbShaderDataHasNormals) {
                ShaderData_GXNormal1x16(0);
            }
            if (gbShaderDataHasColors) {
                ShaderData_GXColor1x16(0);
            }
            if (gbShaderDataHasTexCoords) {
                ShaderData_GXTexCoord1x16(0);
            }
            nVerts--;
        }
        break;
    case SD_FORMAT_POS_UV_RGBA_UV2:
        while (nVerts != 0) {
            nPos = pCmd[0];
            nTex = pCmd[1];
            nColor = pCmd[2];
            nTex2 = pCmd[3];
            pCmd += 4;
            ShaderData_GXPosition1x16(nPos);
            if (gbShaderDataHasNormals) {
                ShaderData_GXNormal1x16(0);
            }
            ShaderData_GXColor1x16(nColor);
            ShaderData_GXTexCoord1x16(nTex);
            ShaderData_GXTexCoord1x16(nTex2);
            nVerts--;
        }
        break;
    }
    GxUtil_End();
    return pCmd;
}

// SHADERCMD_TEXTURE, or with bSecond SHADERCMD_TWO_TEXTURES: finds the textures by their packed names and
// sets up their stages. *pbFirst, cleared here, is ShaderData_SetTexture's bFirst. A NULL pCmd sets up the
// vertex color alone.
static u16* ShaderData_ProcessTextureCmd(u16* pCmd, u16* pEnd, u8 bSecond, u8* pbFirst) {
    u64 uName;
    u64 uName2;
    TX_STextureGroup* pBank;
    TX_STextureGroupTexture* pTex;
    TX_STextureGroup* pBank2;
    TX_STextureGroupTexture* pTex2;
    int i;

    uName = 0;
    uName2 = 1;
    if (pCmd != NULL) {
        for (i = 0; i < SHADERCMD_TEXTURE_ARGS; i++) {
            uName <<= 16;
            uName |= pCmd[i];
        }
        pCmd += SHADERCMD_TEXTURE_ARGS;
    }
    if (bSecond) {
        uName2 = 0;
        if (pCmd != NULL) {
            for (i = 0; i < SHADERCMD_TEXTURE_ARGS; i++) {
                uName2 <<= 16;
                uName2 |= pCmd[i];
            }
            pCmd += SHADERCMD_TEXTURE_ARGS;
        }
    }
    if (uName != 0 && uName2 != 0) {
        if (bSecond) {
            TG_iFindTextureGroupAndTexture(uName, &pBank, &pTex);
            TG_iFindTextureGroupAndTexture(uName2, &pBank2, &pTex2);
            ShaderData_SetTwoTextures(pBank, pTex, pBank2, pTex2);
        } else {
            TG_iFindTextureGroupAndTexture(uName, &pBank, &pTex);
            ShaderData_SetTexture(pBank, pTex, *pbFirst);
        }
    } else {
        ShaderData_SetTexture(NULL, NULL, *pbFirst);
    }
    *pbFirst = 0;
    return pCmd;
}

// SHADERCMD_TEX_ANIM: how the texture scrolls, three s16s, which find or add a texture animation whose matrix
// the list loads. The first two give how long a repeat of the texture across and down takes, in tens of
// frames (0: it doesn't move); the third the steps in a repeat, below 0 to scroll the other way.
static u16* ShaderData_ProcessTexAnimCmd(u16* pCmd, u16* pEnd) {
    f32 fSpeedU;
    f32 fSpeedV;
    f32 fSteps;
    f32 fStepSize;
    u16* pNext;

    fStepSize = fSpeedV = fSpeedU = 0.0f;
    if (pCmd[0] != 0) {
        fSpeedU = 0.5f + 10000.0f / (s16)pCmd[0];
    }
    if (pCmd[1] != 0) {
        fSpeedV = 0.5f + 10000.0f / (s16)pCmd[1];
    }
    fSteps = (s16)pCmd[2];
    pNext = pCmd + SHADERCMD_TEX_ANIM_ARGS;
    if (fSteps) {
        fStepSize = 1.0f / fSteps;
    }
    if (fSteps < 0.0f) {
        fSteps *= -1.0f;
    }
    GXLoadTexMtxIndx(TexAnim_FindOrAdd(fSpeedU, fSpeedV, fSteps, fStepSize), GX_TEXMTX9, GX_MTX2x4);
    return pNext;
}

static u16* ShaderData_ProcessSkippedCmd(u16* pCmd, u16* pEnd) {
    return pCmd + 1;
}

static u16* ShaderData_ProcessBlendModeCmd(u16* pCmd, u16* pEnd) {
    switch (*pCmd++) {
    case SHADERCMD_BLEND_NONE:
        GXSetBlendMode(GX_BM_NONE, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
        break;
    case SHADERCMD_BLEND_ALPHA:
        GXSetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
        break;
    case SHADERCMD_BLEND_REPLACE:
        GXSetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_ZERO, GX_LO_CLEAR);
        break;
    case SHADERCMD_BLEND_SUBTRACT:
        GXSetBlendMode(GX_BM_SUBTRACT, GX_BL_ONE, GX_BL_ONE, GX_LO_CLEAR);
        break;
    }
    return pCmd;
}

// Builds an object's display list from its commands, in a buffer of its own, then copies it over the commands
// and has pAnim point at it. The list first sets which vertex arrays it draws from: an untextured type has no
// texture coordinates, a shadow mask only positions. The two types that scroll their texture put the texture
// coordinates through a texture animation's matrix, and the two that morph record the offsets.
void ShaderData_BuildDisplayList(SD_SContainerData_OBFData* pArrays, int nType, MorphAnim* pAnim,
                                 SD_SCommonInitShaderObjectData_Static* pInit) {
    void* pList;
    u8 bFirst;
    u16* pCmd;
    u16* pEnd;
    u32 nHalfwords;
    u8 bArraysSet;
    u32 nSize;
    u8 bTexMtx;

    bTexMtx = 0;
    gpShaderDataMorphAnim = NULL;
    gbShaderDataHasTexCoords = gbShaderDataHasNormals = gbShaderDataHasColors = 0;
    bFirst = 1;
    if (pInit->nParts > 1) {
        pAnim->bNoPosArray = 1;
    } else {
        pAnim->bNoPosArray = 0;
    }
    nHalfwords = pInit->nCmdHalfwords;
    pCmd = pInit->pCmds;
    // the commands' size and 2 KB more
    nSize = (((nHalfwords << 1) + 31) & ~31) + 0x800;
    pList = Circular_MemAllocFunc(nSize, MEMTYPE_HIGH, 32,
                                  "GoShaderObjectCommon_ShaderObjectsData_Gc.c", 1039);
    DCInvalidateRange(pList, nSize);
    GXBeginDisplayList(pList, nSize);
    GXResetWriteGatherPipe();
    bArraysSet = 0;
    GXClearVtxDesc();
    if (nType != SD_TYPE_PRELIT_NON_TEXTURED && nType != SD_TYPE_PRELIT_NON_TEXTURED_MORPH &&
        nType != SD_TYPE_SHADOW_MASK && pArrays->pTexCoords != NULL) {
        GXSetVtxDesc(GX_VA_TEX0, GX_INDEX16);
        GXSetArray(GX_VA_TEX0, pArrays->pTexCoords, 4);
        bArraysSet = 1;
        gbShaderDataHasTexCoords = 1;
    }
    if (pArrays->apPos[pInit->nFrame] != NULL) {
        GXSetVtxDesc(GX_VA_POS, GX_INDEX16);
        if (pAnim->bNoPosArray == 0) {
            GXSetArray(GX_VA_POS, pArrays->apPos[pInit->nFrame], 12);
        }
        bArraysSet = 1;
    }
    if (nType != SD_TYPE_SHADOW_MASK && pArrays->pColors != NULL) {
        GXSetVtxDesc(GX_VA_CLR0, GX_INDEX16);
        GXSetArray(GX_VA_CLR0, pArrays->pColors, 4);
        bArraysSet = 1;
        gbShaderDataHasColors = 1;
    }
    if (nType != SD_TYPE_SHADOW_MASK && pArrays->pNormals != NULL) {
        GXSetVtxDesc(GX_VA_NRM, GX_INDEX16);
        GXSetArray(GX_VA_NRM, pArrays->pNormals, 12);
        bArraysSet = 1;
        gbShaderDataHasNormals = 1;
    }
    if (nType == SD_TYPE_PRELIT_UV_ANIMATION || nType == SD_TYPE_PRELIT_RGBA_UV_ANIMATION) {
        GXSetTexCoordGen2(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_TEXMTX9, 0, GX_PTIDENTITY);
        TexAnim_SetMatrixArray();
        bArraysSet = 1;
        bTexMtx = 1;
    } else if (nType != SD_TYPE_SHADOW_MASK) {
        GXSetTexCoordGen2(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY, 0, GX_PTIDENTITY);
    }
    if (bArraysSet) {
        GXInvalidateVtxCache();
    }
    if (pInit->uFlags & UOBJMESH_DRAW_CONSTANT_ALPHA) {
        RenderState_SetConstantAlphaActive(1);
    }
    if (nType == SD_TYPE_PRELIT_NON_TEXTURED || nType == SD_TYPE_PRELIT_NON_TEXTURED_MORPH) {
        ShaderData_ProcessTextureCmd(NULL, NULL, 0, &bFirst);
    }
    if (nType == SD_TYPE_PRELIT_TEXTURED_MORPH || nType == SD_TYPE_PRELIT_NON_TEXTURED_MORPH) {
        MorphAnim_StartRecording(pAnim);
    }
    pEnd = pCmd + nHalfwords;
    while (pCmd < pEnd) {
        switch (*pCmd++) {
        case SHADERCMD_PRIMITIVE:
            pCmd = ShaderData_ProcessPrimitiveCmd(pCmd, pEnd);
            break;
        case SHADERCMD_TEXTURE:
            if (nType != SD_TYPE_PRELIT_NON_TEXTURED && nType != SD_TYPE_PRELIT_NON_TEXTURED_MORPH &&
                nType != SD_TYPE_SHADOW_MASK) {
                pCmd = ShaderData_ProcessTextureCmd(pCmd, pEnd, 0, &bFirst);
            } else {
                pCmd += SHADERCMD_TEXTURE_ARGS;
            }
            break;
        case SHADERCMD_TWO_TEXTURES:
            if (nType != SD_TYPE_PRELIT_NON_TEXTURED && nType != SD_TYPE_PRELIT_NON_TEXTURED_MORPH &&
                nType != SD_TYPE_SHADOW_MASK) {
                if (bFirst) {
                    GXSetVtxDesc(GX_VA_TEX1, GX_INDEX16);
                    GXSetTexCoordGen2(GX_TEXCOORD1, GX_TG_MTX2x4, GX_TG_TEX1, GX_IDENTITY, 0, GX_PTIDENTITY);
                    GXSetArray(GX_VA_TEX1, pArrays->pTexCoords, 4);
                    GXInvalidateVtxCache();
                }
                pCmd = ShaderData_ProcessTextureCmd(pCmd, pEnd, 1, &bFirst);
            } else {
                pCmd += 2 * SHADERCMD_TEXTURE_ARGS;
            }
            break;
        case SHADERCMD_SKIPPED:
            pCmd = ShaderData_ProcessSkippedCmd(pCmd, pEnd);
            break;
        case SHADERCMD_BLEND_MODE:
            pCmd = ShaderData_ProcessBlendModeCmd(pCmd, pEnd);
            break;
        case SHADERCMD_TEX_ANIM:
            if (nType == SD_TYPE_PRELIT_UV_ANIMATION || nType == SD_TYPE_PRELIT_RGBA_UV_ANIMATION) {
                pCmd = ShaderData_ProcessTexAnimCmd(pCmd, pEnd);
            } else {
                pCmd += SHADERCMD_TEX_ANIM_ARGS;
            }
            break;
        case SHADERCMD_MORPH:
            if (gpShaderDataMorphAnim == NULL) {
                gpShaderDataMorphAnim = pAnim;
            }
            gpShaderDataMorphAnim->fScale = *(f32*)pCmd;
            pCmd += sizeof(f32) / sizeof(u16);
            gpShaderDataMorphAnim->pPositions = pArrays->apPos[pInit->nFrame];
            break;
        }
    }
    if (bTexMtx) {
        GXSetTexCoordGen2(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY, 0, GX_PTIDENTITY);
    }
    pAnim->nListSize = GXEndDisplayList();
    // GX reads a list from a 32-byte boundary
    pAnim->pList = (void*)(((uptr)pInit->pCmds + 31) & ~(uptr)31);
    Mem_cpy(pAnim->pList, pList, pAnim->nListSize);
    DCFlushRange(pAnim->pList, pAnim->nListSize);
    Circular_MemFreeFunc(pList);
    if (nType == SD_TYPE_PRELIT_TEXTURED_MORPH || nType == SD_TYPE_PRELIT_NON_TEXTURED_MORPH) {
        MorphAnim_StopRecording(pAnim);
    }
    RenderState_SetConstantAlphaActive(0);
}

// Does nothing: the list is in the model's data, over the commands it was built from.
void ShaderData_CloseDisplayList(MorphAnim* pAnim) {
}

// The SDK's GXTexCoord1x16, GXColor1x16, GXNormal1x16 and GXPosition1x16, compiled out of line: each writes a
// vertex's index in that array.
static void ShaderData_GXTexCoord1x16(u16 nIndex) {
    GXWGFifo.u16 = nIndex;
}

static void ShaderData_GXColor1x16(u16 nIndex) {
    GXWGFifo.u16 = nIndex;
}

static void ShaderData_GXNormal1x16(u16 nIndex) {
    GXWGFifo.u16 = nIndex;
}

static void ShaderData_GXPosition1x16(u16 nIndex) {
    GXWGFifo.u16 = nIndex;
}
