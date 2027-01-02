// GoShaderObjectCommon_ShaderObjectsData_Gc.c: builds the display lists that draw the shader
// objects through GX texture and colour stages.

#include "engine.h"
#include "gx.h"
#include "core/startup.h"
#include "shaderdata.h"

// The vertex-array flags described with lbl_80281EA0 below.
u8 lbl_80281EB5;
u8 lbl_80281EB4;
u8 lbl_80281EB3;
// ShaderData_SetTexture's state: the texture map a palettized texture loads into (always 0), the
// texture last set up, and which stage setup is loaded (EB2 two-texture or palettized, EB1 one texture,
// EB0 with it the one for formats 0 and 1).
u8 lbl_80281EB2;
u8 lbl_80281EB1;
u8 lbl_80281EB0;
TX_STextureGroup* lbl_80281EAC;
TX_STextureGroupTexture* lbl_80281EA8;
int lbl_80281EA4;
// The morph the list being built records its vertices for (a command 6 sets it), and which
// vertex arrays the list has: texture coordinates, normals, colours.
MorphAnim* lbl_80281EA0;

// An int's absolute value.
static inline int AbsAddXor(int v) {
    int nSign = v >> 31;

    return (nSign + v) ^ nSign;
}

// fake match: fn_80074628 reads the command's layout through this, which moves it to r31 as in
// the original (read straight from p[1] it lands in r27).
static inline u16 fn_80074628_Read(u16* p, int i) {
    return p[i];
}

static int fn_80073878(TX_STextureGroup* pBank, TX_STextureGroupTexture* pTex);
static void fn_800740F4(TX_STextureGroup* pBank, TX_STextureGroupTexture* pTex, TX_STextureGroup* pBank2,
                        TX_STextureGroupTexture* pTex2);
static u16* fn_80074628(u16* p, u16* pEnd);
static u16* fn_80074A24(u16* p, u16* pEnd, u8 bSecond, u8* pbFirst);
static u16* fn_80074BE0(u16* p, u16* pEnd);
static u16* fn_80074CEC(u16* p, u16* pEnd);
static u16* fn_80074CF4(u16* p, u16* pEnd);
static void fn_80075250(u16 nIndex);
static void fn_8007525C(u16 nIndex);
static void fn_80075268(u16 nIndex);
static void fn_80075274(u16 nIndex);

// Another texture in pTex's bank with the same name as pTex: its index, or -1.
static int fn_80073878(TX_STextureGroup* pBank, TX_STextureGroupTexture* pTex) {
    int i;
    for (i = 0; i < pBank->nTextures; i++) {
        if (pBank->pTextures[i].uName == pTex->uName && pTex != &pBank->pTextures[i]) return i;
    }
    return -1;
}

// Set up the texture stages for one texture (NULL pBank: none), skipped when it is the texture
// already set up. bFirst forgets what was set up. A texture with a pair (TX_TEXTURE_PAIRED) loads
// both, in the order its nFormat says; GX_TF_C8 is palettized (its palette loaded, alpha-tested and blended),
// 0 and 1 and the others each have their own stage setup. A texture outside its bank decodes its
// name, which nothing uses, and draws untextured.
void ShaderData_SetTexture(TX_STextureGroup* pBank, TX_STextureGroupTexture* pTex, u8 bFirst) {
    char szName[20];
    TX_STextureGroupTextureExtra* pObj;
    int nPair;

    if (bFirst) {
        lbl_80281EB0 = lbl_80281EB1 = lbl_80281EB2 = 0;
        // An address no bank or texture has, so the test below fails.
        lbl_80281EAC = (TX_STextureGroup*)&bFirst;
        lbl_80281EA8 = (TX_STextureGroupTexture*)&bFirst;
        lbl_80281EA4 = 0;
    }
    if (pBank != lbl_80281EAC || pTex != lbl_80281EA8) {
        lbl_80281EAC = pBank;
        lbl_80281EA8 = pTex;
        if (pBank != NULL) {
            if (pTex->nGXObj >= pBank->nTextures) {
                SKA_UnpackSwappedName(&pTex->uName, szName);
            } else {
                pObj = &pBank->pGXObjs[pTex->nGXObj];
                if (pTex->uFlags & TX_TEXTURE_PAIRED) {
                    nPair = fn_80073878(pBank, pTex);
                    if (nPair != -1) {
                        if (pTex->nFormat == GX_TF_I4) {
                            GXLoadTexObj((GXTexObj*)pObj, 1);
                            GXLoadTexObj((GXTexObj*)&pBank->pGXObjs[nPair], 0);
                        } else {
                            GXLoadTexObj((GXTexObj*)pObj, 0);
                            GXLoadTexObj((GXTexObj*)&pBank->pGXObjs[nPair], 1);
                        }
                        if (!lbl_80281EB2) {
                            lbl_80281EB2 = 1;
                            lbl_80281EB1 = 0;
                            lbl_80281EB0 = 0;
                            GXSetNumTexGens(1);
                            GXSetNumTevStages(2);
                            GXSetTevOrder(0, 0, 0, 4);
                            GXSetTevOrder(1, 0, 1, 4);
                            if (*gpConstantAlphaActive) {
                                GXSetTevColorIn(0, 0xF, 8, 0xA, 0xF);
                                GXSetTevColorOp(0, 0, 0, 1, 1, 0);
                                GXSetTevAlphaIn(0, 7, 6, 6, 7);
                                GXSetTevAlphaOp(0, 0, 0, 1, 1, 0);
                                GXSetTevColorIn(1, 0xF, 0, 0xC, 0xF);
                                GXSetTevColorOp(1, 0, 0, 0, 1, 0);
                                GXSetTevAlphaIn(1, 4, 7, 6, 7);
                                GXSetTevAlphaOp(1, GX_TEV_COMP_A8_GT, 0, 1, 1, 0);
                            } else {
                                GXSetTevColorIn(0, 0xF, 8, 0xA, 0xF);
                                GXSetTevColorOp(0, 0, 0, 1, 1, 0);
                                GXSetTevAlphaIn(0, 7, 6, 6, 7);
                                GXSetTevAlphaOp(0, 0, 0, 1, 1, 0);
                                GXSetTevColorIn(1, 0xF, 0, 0xC, 0xF);
                                GXSetTevColorOp(1, 0, 0, 0, 1, 0);
                                GXSetTevAlphaIn(1, 7, 4, 5, 7);
                                GXSetTevAlphaOp(1, 0, 0, 1, 1, 0);
                            }
                        }
                    }
                } else {
                    if (pTex->nFormat == GX_TF_I4 || pTex->nFormat == GX_TF_I8) {
                        GXLoadTexObj((GXTexObj*)pObj, 0);
                        if (!lbl_80281EB1 || !lbl_80281EB0) {
                            lbl_80281EB2 = 0;
                            lbl_80281EB1 = 1;
                            lbl_80281EB0 = 1;
                            GXSetNumTexGens(1);
                            GXSetTevOrder(0, 0, 0, 4);
                            GXSetNumTevStages(1);
                            if (*gpConstantAlphaActive) {
                                GXSetTevColorIn(0, 0xF, 0xA, 0xC, 0xF);
                                GXSetTevColorOp(0, 0, 0, 1, 1, 0);
                                GXSetTevAlphaIn(0, 7, 4, 6, 7);
                                GXSetTevAlphaOp(0, 0, 0, 1, 1, 0);
                            } else {
                                GXSetTevColorIn(0, 0xF, 0xA, 0xC, 0xF);
                                GXSetTevColorOp(0, 0, 0, 1, 1, 0);
                                GXSetTevAlphaIn(0, 7, 4, 5, 7);
                                GXSetTevAlphaOp(0, 0, 0, 1, 1, 0);
                            }
                        }
                    } else if (pTex->nFormat == GX_TF_C8) {
                        if (pTex->nPalette != -1) {
                            GXLoadTlut((GXTlutObj*)&pBank->pGXTluts[pTex->nGXObj], 0);
                        }
                        GXLoadTexObj((GXTexObj*)pObj, lbl_80281EA4);
                        if (!lbl_80281EB2) {
                            lbl_80281EB2 = 1;
                            lbl_80281EB1 = 0;
                            lbl_80281EB0 = 0;
                            GXSetNumTexGens(1);
                            GXSetNumTevStages(1);
                            GXSetTevOrder(0, 0, 0, 4);
                            GXSetTevColorIn(1, 0xF, 0xF, 0xF, 8);
                            GXSetTevColorOp(1, 0, 0, 0, 1, 0);
                            GXSetTevAlphaIn(1, 7, 7, 7, 4);
                            GXSetTevAlphaOp(1, 0, 0, 1, 1, 0);
                            GXSetBlendMode(1, 4, 5, 0);
                            GXSetAlphaCompare(7, 0, 0, 7, 0x7F);
                            GXSetZCompLoc(1);
                        }
                    } else {
                        GXLoadTexObj((GXTexObj*)pObj, 0);
                        if (!lbl_80281EB1 || lbl_80281EB0) {
                            lbl_80281EB2 = 0;
                            lbl_80281EB1 = 1;
                            lbl_80281EB0 = 0;
                            GXSetNumTexGens(1);
                            GXSetTevOrder(0, 0, 0, 4);
                            GXSetNumTevStages(1);
                            if (*gpConstantAlphaActive) {
                                GXSetTevColorIn(0, 0xF, 8, 0xA, 0xF);
                                GXSetTevColorOp(0, 0, 0, 1, 1, 0);
                                GXSetTevAlphaIn(0, 7, 4, 6, 7);
                                GXSetTevAlphaOp(0, 0, 0, 1, 1, 0);
                            } else {
                                GXSetTevColorIn(0, 0xF, 8, 0xA, 0xF);
                                GXSetTevColorOp(0, 0, 0, 1, 1, 0);
                                GXSetTevAlphaIn(0, 7, 4, 5, 7);
                                GXSetTevAlphaOp(0, 0, 0, 1, 1, 0);
                            }
                        }
                    }
                }
                return;
            }
        }
            GXSetNumTexGens(0);
            GXSetNumTevStages(1);
            GXSetTevOrder(0, 0xFF, 0xFF, 4);
            if (*gpConstantAlphaActive) {
                GXSetTevColorIn(0, 0xF, 0xF, 0xF, 0xA);
                GXSetTevColorOp(0, 0, 0, 0, 1, 0);
                GXSetTevAlphaIn(0, 7, 7, 7, 6);
                GXSetTevAlphaOp(0, 0, 0, 1, 1, 0);
            } else {
                GXSetTevColorIn(0, 0xF, 0xF, 0xF, 0xA);
                GXSetTevColorOp(0, 0, 0, 0, 1, 0);
                GXSetTevAlphaIn(0, 7, 7, 7, 5);
                GXSetTevAlphaOp(0, 0, 0, 1, 1, 0);
            }
            lbl_80281EB2 = 0;
            lbl_80281EB1 = 0;
            lbl_80281EB0 = 0;
    }
}

// Set up the texture stages for two textures: three stages, or four when pTex2 has a second GX
// object (TX_TEXTURE_PAIRED), loaded as texture map 2. With no textures, or a first texture that has a
// second object, one untextured stage draws the vertex colour, its alpha from the vertex colour
// or, while *gpConstantAlphaActive is set, from the constant colour.
static void fn_800740F4(TX_STextureGroup* pBank, TX_STextureGroupTexture* pTex, TX_STextureGroup* pBank2,
                        TX_STextureGroupTexture* pTex2) {
    TX_STextureGroupTextureExtra* pObj;
    TX_STextureGroupTextureExtra* pObj2;

    if (pBank != NULL && pBank2 != NULL && !(pTex->uFlags & TX_TEXTURE_PAIRED)) {
        pObj = &pBank->pGXObjs[pTex->nGXObj];
        pObj2 = &pBank2->pGXObjs[pTex2->nGXObj];
        if (!(pTex2->uFlags & TX_TEXTURE_PAIRED)) {
            GXLoadTexObj((GXTexObj*)pObj, 0);
            GXLoadTexObj((GXTexObj*)pObj2, 1);
            GXSetNumTexGens(2);
            GXSetNumTevStages(3);
            GXSetTevOrder(0, 0, 0, 4);
            GXSetTevOrder(1, 1, 1, 4);
            GXSetTevOrder(GX_TEVSTAGE2, 0xFF, 0xFF, 4);
            GXSetTevColorIn(0, 0xF, 8, 0xA, 0xF);
            GXSetTevColorOp(0, 0, 0, 1, 1, 1);
            GXSetTevAlphaIn(0, 7, 4, 5, 7);
            GXSetTevAlphaOp(0, 0, 0, 1, 1, 1);
            GXSetTevColorIn(1, 0xF, 8, 0xA, 0xF);
            GXSetTevColorOp(1, 0, 0, 1, 1, 2);
            GXSetTevAlphaIn(1, 7, 4, 5, 7);
            GXSetTevAlphaOp(1, 0, 0, 1, 1, 2);
            GXSetTevColorIn(GX_TEVSTAGE2, 2, 4, 5, 0xF);
            GXSetTevColorOp(GX_TEVSTAGE2, 0, 0, 0, 1, 0);
            GXSetTevAlphaIn(GX_TEVSTAGE2, 7, 6, 1, 7);
            GXSetTevAlphaOp(GX_TEVSTAGE2, 0, 0, 0, 1, 0);
        } else {
            GXLoadTexObj((GXTexObj*)pObj, 0);
            GXLoadTexObj((GXTexObj*)pObj2, 1);
            GXLoadTexObj((GXTexObj*)(pObj2 + 1), 2);
            GXSetNumTexGens(2);
            GXSetNumTevStages(4);
            GXSetTevOrder(0, 1, 2, 4);
            GXSetTevOrder(1, 1, 1, 4);
            GXSetTevOrder(GX_TEVSTAGE2, 0, 0, 4);
            GXSetTevOrder(3, 0xFF, 0xFF, 4);
            GXSetTevColorIn(0, 0xF, 0xF, 0xF, 0xF);
            GXSetTevColorOp(0, 0, 0, 0, 1, 1);
            GXSetTevAlphaIn(0, 7, 4, 5, 7);
            GXSetTevAlphaOp(0, 0, 0, 1, 1, 1);
            GXSetTevColorIn(1, 0xF, 8, 0xA, 0xF);
            GXSetTevColorOp(1, 0, 0, 1, 1, 2);
            GXSetTevAlphaIn(1, 7, 6, 6, 7);
            GXSetTevAlphaOp(1, 0, 0, 0, 1, 2);
            GXSetTevColorIn(GX_TEVSTAGE2, 0xF, 8, 0xA, 0xF);
            GXSetTevColorOp(GX_TEVSTAGE2, 0, 0, 1, 1, 3);
            GXSetTevAlphaIn(GX_TEVSTAGE2, 7, 4, 5, 7);
            GXSetTevAlphaOp(GX_TEVSTAGE2, 0, 0, 1, 1, 3);
            GXSetTevColorIn(3, 6, 4, 3, 0xF);
            GXSetTevColorOp(3, 0, 0, 0, 1, 0);
            GXSetTevAlphaIn(3, 7, 6, 3, 7);
            GXSetTevAlphaOp(3, 0, 0, 0, 1, 0);
        }
    } else {
        GXSetNumTexGens(0);
        GXSetNumTevStages(1);
        GXSetTevOrder(0, 0xFF, 0xFF, 4);
        if (*gpConstantAlphaActive) {
            GXSetTevColorIn(0, 0xF, 0xF, 0xF, 0xA);
            GXSetTevColorOp(0, 0, 0, 0, 1, 0);
            GXSetTevAlphaIn(0, 7, 7, 7, 6);
            GXSetTevAlphaOp(0, 0, 0, 1, 1, 0);
        } else {
            GXSetTevColorIn(0, 0xF, 0xF, 0xF, 0xA);
            GXSetTevColorOp(0, 0, 0, 0, 1, 0);
            GXSetTevAlphaIn(0, 7, 7, 7, 5);
            GXSetTevAlphaOp(0, 0, 0, 1, 1, 0);
        }
    }
}

// A command of the display list: a primitive (0 points, 1 a line strip, 2 triangles, 3 a triangle
// strip), its vertex layout and its vertex count, then the vertices as u16 array indexes. An array
// the list has but a layout leaves out gets index 0. Layouts 1 and 2 carry a morph offset (three
// s8s packed in two u16s), recorded for the vertex (layout 2 only when one of them is above 2).
// Every command handler takes the commands' end (pEnd), which this one does not use.
static u16* fn_80074628(u16* p, u16* pEnd) {
    u16 auDelta[2];
    u16 ePrim;
    u16 eLayout;
    u16 nVerts;
    u16 nPos;
    u16 nTex;
    u16 nColour;
    u16 nNormal;
    u16 nTex2;

    ePrim = p[0];
    eLayout = fn_80074628_Read(p, 1);    // fake match: see fn_80074628_Read
    nVerts = p[2];
    p += 3;
    switch (ePrim) {
    case 0:
        GxUtil_Begin(0xB8, 0, nVerts);
        break;
    case 1:
        GxUtil_Begin(0xB0, 0, nVerts);
        break;
    case 2:
        GxUtil_Begin(0x90, 0, nVerts);
        break;
    case 3:
        GxUtil_Begin(0x98, 0, nVerts);
        break;
    }
    switch (eLayout) {
    case 4:
        while (nVerts != 0) {
            nPos = p[0];
            nColour = p[1];
            p += 2;
            fn_80075274(nPos);
            if (lbl_80281EB4) {
                fn_80075268(0);
            }
            fn_8007525C(nColour);
            if (lbl_80281EB3) {
                fn_80075250(0);
            }
            nVerts--;
        }
        break;
    case 0:
    case 3:
        while (nVerts != 0) {
            nPos = p[0];
            nTex = p[1];
            nColour = p[2];
            p += 3;
            fn_80075274(nPos);
            if (lbl_80281EB4) {
                fn_80075268(0);
            }
            fn_8007525C(nColour);
            fn_80075250(nTex);
            nVerts--;
        }
        break;
    case 1:
        while (nVerts != 0) {
            nPos = p[0];
            auDelta[0] = p[1];
            auDelta[1] = p[2];
            nTex = p[3];
            nColour = p[4];
            p += 5;
            fn_80075274(nPos);
            if (lbl_80281EB4) {
                fn_80075268(0);
            }
            fn_8007525C(nColour);
            fn_80075250(nTex);
            MorphAnim_RecordVertex(lbl_80281EA0, nPos, (s8*)auDelta);
            nVerts--;
        }
        break;
    case 2:
        while (nVerts != 0) {
            nPos = p[0];
            auDelta[0] = p[1];
            auDelta[1] = p[2];
            nColour = p[3];
            p += 4;
            fn_80075274(nPos);
            if (lbl_80281EB4) {
                fn_80075268(0);
            }
            fn_8007525C(nColour);
            if (lbl_80281EB3) {
                fn_80075250(0);
            }
            if (AbsAddXor(((s8*)auDelta)[0]) > 2 || AbsAddXor(((s8*)auDelta)[1]) > 2 ||
                AbsAddXor(((s8*)auDelta)[2]) > 2) {
                MorphAnim_RecordVertex(lbl_80281EA0, nPos, (s8*)auDelta);
            }
            nVerts--;
        }
        break;
    case 5:
        while (nVerts != 0) {
            nNormal = p[0];
            nPos = p[1];
            nTex = p[2];
            p += 3;
            fn_80075274(nPos);
            fn_80075268(nNormal);
            if (lbl_80281EB5) {
                fn_8007525C(0);
            }
            fn_80075250(nTex);
            nVerts--;
        }
        break;
    case 6:
        while (nVerts != 0) {
            nPos = p[0];
            nNormal = p[1];
            p += 2;
            fn_80075274(nPos);
            fn_80075268(nNormal);
            if (lbl_80281EB5) {
                fn_8007525C(0);
            }
            if (lbl_80281EB3) {
                fn_80075250(0);
            }
            nVerts--;
        }
        break;
    case 7:
        while (nVerts != 0) {
            nPos = *p;
            p += 1;
            fn_80075274(nPos);
            if (lbl_80281EB4) {
                fn_80075268(0);
            }
            if (lbl_80281EB5) {
                fn_8007525C(0);
            }
            if (lbl_80281EB3) {
                fn_80075250(0);
            }
            nVerts--;
        }
        break;
    case 11:
        while (nVerts != 0) {
            nPos = p[0];
            nTex = p[1];
            nColour = p[2];
            nTex2 = p[3];
            p += 4;
            fn_80075274(nPos);
            if (lbl_80281EB4) {
                fn_80075268(0);
            }
            fn_8007525C(nColour);
            fn_80075250(nTex);
            fn_80075250(nTex2);
            nVerts--;
        }
        break;
    }
    GxUtil_End();
    return p;
}

// A command of the display list: a texture by its 64-bit id (four u16s, high first), with
// bSecond a second one; both found (TG_iFindTextureGroupAndTexture) set up the texture stages
// (fn_800740F4 for two, ShaderData_SetTexture for one, which also gets *pbFirst). A NULL p sets up
// no texture.
static u16* fn_80074A24(u16* p, u16* pEnd, u8 bSecond, u8* pbFirst) {
    u64 uId;
    u64 uId2;
    TX_STextureGroup* pBank;
    TX_STextureGroupTexture* pTex;
    TX_STextureGroup* pBank2;
    TX_STextureGroupTexture* pTex2;
    int i;

    uId = 0;
    uId2 = 1;
    if (p != NULL) {
        for (i = 0; i < 4; i++) {
            uId <<= 16;
            uId |= p[i];
        }
        p += 4;
    }
    if (bSecond) {
        uId2 = 0;
        if (p != NULL) {
            for (i = 0; i < 4; i++) {
                uId2 <<= 16;
                uId2 |= p[i];
            }
            p += 4;
        }
    }
    if (uId != 0 && uId2 != 0) {
        if (bSecond) {
            TG_iFindTextureGroupAndTexture(uId, &pBank, &pTex);
            TG_iFindTextureGroupAndTexture(uId2, &pBank2, &pTex2);
            fn_800740F4(pBank, pTex, pBank2, pTex2);
        } else {
            TG_iFindTextureGroupAndTexture(uId, &pBank, &pTex);
            ShaderData_SetTexture(pBank, pTex, *pbFirst);
        }
    } else {
        ShaderData_SetTexture(NULL, NULL, *pbFirst);
    }
    *pbFirst = 0;
    return p;
}

// A command of the display list: three s16s give a texture animation (TexAnim_FindOrAdd), whose
// matrix is loaded as GX_TEXMTX9 (the first two, its speeds: 0 for none, else 0.5 + 10000 / n; the
// third: its steps, made positive, and their inverse, which keeps the sign).
static u16* fn_80074BE0(u16* p, u16* pEnd) {
    f32 fU;
    f32 fV;
    f32 fScale;
    f32 fInv;
    u16* pNext;

    fInv = fV = fU = 0.0f;
    if (p[0] != 0) {
        fU = 0.5f + 10000.0f / (s16)p[0];
    }
    if (p[1] != 0) {
        fV = 0.5f + 10000.0f / (s16)p[1];
    }
    fScale = (s16)p[2];
    pNext = p + 3;
    if (fScale) {
        fInv = 1.0f / fScale;
    }
    if (fScale < 0.0f) {
        fScale *= -1.0f;
    }
    GXLoadTexMtxIndx(TexAnim_FindOrAdd(fU, fV, fScale, fInv), GX_TEXMTX9, GX_MTX2x4);
    return pNext;
}

// A command of the display list with one u16 argument, which the list skips.
static u16* fn_80074CEC(u16* p, u16* pEnd) {
    return p + 1;
}

// A command of the display list: the blend mode (0 none, 1 alpha blend, 2 source times alpha
// replacing what is drawn there, 3 subtract).
static u16* fn_80074CF4(u16* p, u16* pEnd) {
    switch (*p++) {
    case 0:
        GXSetBlendMode(0, 4, 5, 0);
        break;
    case 1:
        GXSetBlendMode(1, 4, 5, 0);
        break;
    case 2:
        GXSetBlendMode(1, 4, 0, 0);
        break;
    case 3:
        GXSetBlendMode(3, 1, 1, 0);
        break;
    }
    return p;
}

// Build pAnim's display list from pCmds's commands (1 a primitive, 2 and 7 one or two textures,
// 3 skipped, 4 the blend mode, 5 a texture matrix, 6 the morph and its f32), in a buffer then
// copied over the commands. SD_TYPE_ values 1, 3 and 10 draw untextured, 2 and 3 morph, 4 and 5 use a
// texture matrix; 10 has no colours or normals either.
void ShaderData_BuildDisplayList(SD_SContainerData_OBFData* pArrays, int eType, MorphAnim* pAnim,
                                 ShaderCmds* pCmds) {
    void* pList;
    u8 bFirst;
    u16* p;
    u16* pEnd;
    u32 nWords;
    u8 bArrays;
    u32 nSize;
    u8 bTexMtx;

    bTexMtx = 0;
    lbl_80281EA0 = NULL;
    lbl_80281EB3 = lbl_80281EB4 = lbl_80281EB5 = 0;
    bFirst = 1;
    if (pCmds->nParts > 1) {
        pAnim->bNoPosArray = 1;
    } else {
        pAnim->bNoPosArray = 0;
    }
    nWords = pCmds->nWords;
    p = pCmds->pCmds;
    nSize = (((nWords << 1) + 0x1F) & ~0x1F) + 0x800;   // the commands' bytes, rounded up, + 2 KB
    pList = Circular_MemAllocFunc(nSize, MEMTYPE_HIGH, 32,
                                  "GoShaderObjectCommon_ShaderObjectsData_Gc.c", 1039);
    DCInvalidateRange(pList, nSize);
    GXBeginDisplayList(pList, nSize);
    GXResetWriteGatherPipe();
    bArrays = 0;
    GXClearVtxDesc();
    if (eType != SD_TYPE_PRELIT_NON_TEXTURED && eType != SD_TYPE_PRELIT_NON_TEXTURED_MORPH &&
        eType != SD_TYPE_SHADOW_MASK && pArrays->pTexCoords != NULL) {
        GXSetVtxDesc(13, 3);
        GXSetArray(13, pArrays->pTexCoords, 4);
        bArrays = 1;
        lbl_80281EB3 = 1;
    }
    if (pArrays->apPos[pCmds->nFrame] != NULL) {
        GXSetVtxDesc(GX_VA_POS, 3);
        if (pAnim->bNoPosArray == 0) {
            GXSetArray(GX_VA_POS, pArrays->apPos[pCmds->nFrame], 12);
        }
        bArrays = 1;
    }
    if (eType != SD_TYPE_SHADOW_MASK && pArrays->pColors != NULL) {
        GXSetVtxDesc(11, 3);
        GXSetArray(11, pArrays->pColors, 4);
        bArrays = 1;
        lbl_80281EB5 = 1;
    }
    if (eType != SD_TYPE_SHADOW_MASK && pArrays->pNormals != NULL) {
        GXSetVtxDesc(10, 3);
        GXSetArray(10, pArrays->pNormals, 12);
        bArrays = 1;
        lbl_80281EB4 = 1;
    }
    if (eType == SD_TYPE_PRELIT_UV_ANIMATION || eType == SD_TYPE_PRELIT_RGBA_UV_ANIMATION) {
        GXSetTexCoordGen2(0, 1, 4, 0x39, 0, 0x7D);
        TexAnim_SetMatrixArray();
        bArrays = 1;
        bTexMtx = 1;
    } else if (eType != SD_TYPE_SHADOW_MASK) {
        GXSetTexCoordGen2(0, 1, 4, 0x3C, 0, 0x7D);
    }
    if (bArrays) {
        GXInvalidateVtxCache();
    }
    if (pCmds->uFlags & 1) {
        RenderState_SetConstantAlphaActive(1);
    }
    if (eType == SD_TYPE_PRELIT_NON_TEXTURED || eType == SD_TYPE_PRELIT_NON_TEXTURED_MORPH) {
        fn_80074A24(NULL, NULL, 0, &bFirst);
    }
    if (eType == SD_TYPE_PRELIT_TEXTURED_MORPH || eType == SD_TYPE_PRELIT_NON_TEXTURED_MORPH) {
        MorphAnim_StartRecording(pAnim);
    }
    pEnd = p + nWords;
    while (p < pEnd) {
        switch (*p++) {
        case 1:
            p = fn_80074628(p, pEnd);
            break;
        case 2:
            if (eType != SD_TYPE_PRELIT_NON_TEXTURED && eType != SD_TYPE_PRELIT_NON_TEXTURED_MORPH &&
                eType != SD_TYPE_SHADOW_MASK) {
                p = fn_80074A24(p, pEnd, 0, &bFirst);
            } else {
                p += 4;
            }
            break;
        case 7:
            if (eType != SD_TYPE_PRELIT_NON_TEXTURED && eType != SD_TYPE_PRELIT_NON_TEXTURED_MORPH &&
                eType != SD_TYPE_SHADOW_MASK) {
                if (bFirst) {
                    GXSetVtxDesc(14, 3);
                    GXSetTexCoordGen2(1, 1, 5, 0x3C, 0, 0x7D);
                    GXSetArray(14, pArrays->pTexCoords, 4);
                    GXInvalidateVtxCache();
                }
                p = fn_80074A24(p, pEnd, 1, &bFirst);
            } else {
                p += 8;
            }
            break;
        case 3:
            p = fn_80074CEC(p, pEnd);
            break;
        case 4:
            p = fn_80074CF4(p, pEnd);
            break;
        case 5:
            if (eType == SD_TYPE_PRELIT_UV_ANIMATION || eType == SD_TYPE_PRELIT_RGBA_UV_ANIMATION) {
                p = fn_80074BE0(p, pEnd);
            } else {
                p += 3;
            }
            break;
        case 6:
            if (lbl_80281EA0 == NULL) {
                lbl_80281EA0 = pAnim;
            }
            // an f32 stored in two of the u16 commands
            lbl_80281EA0->fScale = *(f32*)p;
            p += 2;
            lbl_80281EA0->pPositions = pArrays->apPos[pCmds->nFrame];
            break;
        }
    }
    if (bTexMtx) {
        GXSetTexCoordGen2(0, 1, 4, 0x3C, 0, 0x7D);
    }
    pAnim->nListSize = GXEndDisplayList();
    // the commands' address rounded up to 32 bytes
    pAnim->pList = (void*)(((uptr)pCmds->pCmds + 0x1F) & ~(uptr)0x1F);
    Mem_cpy(pAnim->pList, pList, pAnim->nListSize);
    DCFlushRange(pAnim->pList, pAnim->nListSize);
    Circular_MemFreeFunc(pList);
    if (eType == SD_TYPE_PRELIT_TEXTURED_MORPH || eType == SD_TYPE_PRELIT_NON_TEXTURED_MORPH) {
        MorphAnim_StopRecording(pAnim);
    }
    RenderState_SetConstantAlphaActive(0);
}

// Nothing: a static shader object's display list sits in its own commands (copied over them by
// ShaderData_BuildDisplayList), so closing it frees nothing.
void ShaderData_CloseDisplayList(MorphAnim* pAnim) {
}

// Write a vertex's texture coordinate, colour, normal and position index to GX's FIFO (the GX
// index writes).
static void fn_80075250(u16 nIndex) {
    *(volatile u16*)0xCC008000 = nIndex;
}

static void fn_8007525C(u16 nIndex) {
    *(volatile u16*)0xCC008000 = nIndex;
}

static void fn_80075268(u16 nIndex) {
    *(volatile u16*)0xCC008000 = nIndex;
}

static void fn_80075274(u16 nIndex) {
    *(volatile u16*)0xCC008000 = nIndex;
}
