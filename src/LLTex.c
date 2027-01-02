// LLTex.c: texture banks, made from the 'txf ' objects of the stream files, and the byte-code
// scripts that drive the texture items (RPN_RunScript).

#include "engine.h"
#include "gx.h"
#include "dynobj.h"

static void fn_80010114(int nDst, int nFunc, int nSrc, int nMtx);

// fake match: EA's .sbss has 4 zero bytes before gbRPNDisabled and before gbConstantAlphaActive, which
// one object does not make (the u8s pack after the words); aligned(8) stands in for them.
static u8 gbConstantAlphaActive __attribute__((aligned(8)));
int* gpRPNExtraVars;
int* gpRPNVarsTimes5;
int* gpRPNLookupTable;
int* gpRPNVars;
u8 gbRPNDisabled __attribute__((aligned(8)));
ObjCounterList* gpObjCounterList;
int gRPNStack[8];

u8* gpConstantAlphaActive = &gbConstantAlphaActive;

// Builds a bank from a 'txf ' object's data, into pInto or, when it is NULL, a new allocation.
static TX_STextureGroup* TX_spParseTextureGroupFromStream(u8* pData, TX_STextureGroup* pInto, int n);

// A DynObj is going: every item whose def has its id counts one fewer (nLive).
void ObjCounter_UncountObject(DynObj* pObj) {
    ObjCounter** ppItem;
    ObjCounterState* pState;
    int n;
    int nId;

    if (gpObjCounterList != NULL) {
        ppItem = (ObjCounter**)(gpObjCounterList + 1);
        nId = pObj->nActorId;
        for (n = gpObjCounterList->nItems; n > 0; n--) {
            pState = (*ppItem++)->pState;
            if (pState->pDef->nActorId == nId) {
                pState->nLive--;
            }
        }
    }
}

// Message 0x46 turns uFlags bit 0 on (bOn 0) or off, clearing uUnread; message 0x47 counts one of
// uFlags's two 4-bit counters up (bits 8-11 when bOn, else 12-15) while nLive is below nMaxLive and
// bStepAllowed is set.
static void fn_8000E884(ObjCounter* pItem, int nMsg, int bOn) {
    ObjCounterState* pState = pItem->pState;
    int n;

    switch (nMsg) {
    case 0x46:
        if (bOn) {
            if (pState->uFlags & 1) {
                pState->uFlags &= ~1;
                pState->uUnread = 0;
            }
        } else {
            pState->uFlags |= 1;
        }
        break;
    case 0x47:
        if (pState->nLive < pState->nMaxLive && pState->bStepAllowed != 0) {
            if (bOn) {
                n = (pState->uFlags >> 8) & 0xF;
                pState->uFlags &= 0xF0FF;
                pState->uFlags |= (n + 1) << 8;
            } else {
                n = (pState->uFlags >> 12) & 0xF;
                pState->uFlags &= 0xFFF;
                pState->uFlags |= (n + 1) << 12;
            }
        }
        break;
    }
}

// Sends a message to the first item whose def has this id.
static void fn_8000E948(int nId, int nMsg, int bOn) {
    ObjCounter** ppItem = (ObjCounter**)(gpObjCounterList + 1);
    ObjCounter* pItem;
    int n;

    for (n = gpObjCounterList->nItems; n > 0; n--) {
        pItem = *ppItem++;
        if (pItem->pState->pDef->nActorId == nId) {
            fn_8000E884(pItem, nMsg, bOn);
            return;
        }
    }
}

// Sends a message to every item whose def's nGroup is this id.
static void fn_8000E9A8(int nId, int nMsg, int bOn) {
    ObjCounter** ppItem = (ObjCounter**)(gpObjCounterList + 1);
    ObjCounter* pItem;
    int n;

    for (n = gpObjCounterList->nItems; n > 0; n--) {
        pItem = *ppItem++;
        if (pItem->pState->pDef->nGroup == nId) {
            fn_8000E884(pItem, nMsg, bOn);
        }
    }
}

// Runs a byte-code script on a value stack and returns what is left on top (1 for an empty
// script, 0 while gbRPNDisabled stops scripts). nPush, when not negative, starts on the stack
// above a 1. An opcode with bit 7 set pushes its low 7 bits; opcodes 9 and up pop one operand (a,
// the top), 0x1D and up a second (b), 0x38 and up a third (c). Every opcode that makes a value
// pushes it.
int RPN_RunScript(u8* pCode, int nArg, int nPush, DynObj* pObj) {
    int a;
    int b;
    int nSp;
    int c;
    int nOp;

    a = 0;
    b = a;
    c = 0;
    if ((s8)*pCode == 0) {
        return 1;
    }
    if (gbRPNDisabled) {
        return 0;
    }
    gRPNStack[0] = 1;
    nSp = 1;
    if (nPush >= 0) {
        gRPNStack[1] = nPush;
        nSp = 2;
    }
    do {
        nOp = (s8)*pCode++;
        if (nOp & 0x80) {
            a = nOp & 0x7F;
        } else {
            if (nOp >= 9) {
                a = gRPNStack[--nSp];
                if (nOp >= 0x1D) {
                    b = gRPNStack[--nSp];
                    if (nOp >= 0x38) {
                        c = gRPNStack[--nSp];
                    }
                }
            }
            switch (nOp) {
            case 1:
                a = -(*pCode++ + 1);
                break;
            case 2:
                a = *pCode;
                pCode++;
                a += 0x80;
                break;
            case 3:
                a = pCode[1] | ((s8)pCode[0] << 8);
                pCode += 2;
                break;
            case 4:
                a = (s8)*pCode++ << 8;
                a = (a | *pCode++) << 8;
                a = (a | *pCode++) << 8;
                a |= *pCode++;
                break;
            case 5:
                a = nArg;
                break;
            case 8:
                pCode += *pCode;
                continue;
            case 16:
                a = gpRPNVars[a];
                break;
            case 17:
                // entries from 7 on hold addresses (also in case 30)
                a = *(int*)gpRPNVars[a + 7];
                break;
            case 18:
                a = gpRPNVarsTimes5[a] / 5;
                break;
            case 19:
                a = gpRPNExtraVars[a];
                break;
            case 29:
                gpRPNVars[a] = b;
                continue;
            case 30:
                *(int*)gpRPNVars[a + 7] = b;
                continue;
            case 31:
                gpRPNVarsTimes5[a] = b * 5;
                continue;
            case 32:
                gpRPNExtraVars[a] = b;
                continue;
            // The steps below change the entry itself, also for the entries from 7 on that hold
            // addresses, and leave the index on the stack.
            case 21:
                gpRPNVars[a]++;
                break;
            case 22:
                gpRPNVars[a + 7]++;
                break;
            case 23:
                gpRPNVarsTimes5[a] += 5;
                break;
            case 24:
                gpRPNExtraVars[a]++;
                break;
            case 25:
                gpRPNVars[a]--;
                break;
            case 26:
                gpRPNVars[a + 7]--;
                break;
            case 27:
                gpRPNVarsTimes5[a] -= 5;
                break;
            case 28:
                gpRPNExtraVars[a]--;
                break;
            case 48:
                gpRPNVars[a] += b;
                break;
            case 49:
                gpRPNVars[a + 7] += b;
                break;
            case 50:
                gpRPNVarsTimes5[a] += b * 5;
                break;
            case 51:
                gpRPNExtraVars[a] += b;
                break;
            case 52:
                gpRPNVars[a] -= b;
                break;
            case 53:
                gpRPNVars[a + 7] -= b;
                break;
            case 54:
                gpRPNVarsTimes5[a] -= b * 5;
                break;
            case 55:
                gpRPNExtraVars[a] -= b;
                break;
            case 9:
                a = a == 0;
                break;
            case 11:
                // a random number below -a, or entry a of the 32 in gpRPNLookupTable
                if (a >= 0) {
                    a %= 32;
                    a = gpRPNLookupTable[a];
                } else {
                    int nSign;

                    b = (int)Misc_RandFunc(RANDOM_GAME);
                    nSign = b >> 31;
                    b = (nSign + b) ^ nSign;   // abs(b)
                    a = b % -a;
                }
                break;
            case 20:
                // a jump taken when a is 0
                if (a == 0) {
                    pCode += *pCode;
                } else {
                    pCode++;
                }
                continue;
            case 33:
                a = b == a;
                break;
            case 34:
                a = b != a;
                break;
            case 35:
                a = b > a;
                break;
            case 36:
                a = b >= a;
                break;
            case 37:
                a = b < a;
                break;
            case 38:
                a = b <= a;
                break;
            case 39:
                a += b;
                break;
            case 40:
                a = b - a;
                break;
            case 41:
                a *= b;
                break;
            case 42:
                a = b / a;
                break;
            case 43:
                if (a <= 0) {
                    a = b & -a;
                } else {
                    a = b % a;
                }
                break;
            case 44:
                a = b != 0 && a != 0;
                break;
            case 45:
                a = b != 0 || a != 0;
                break;
            case 46:
                if (b == 0) {
                    return a;
                }
                continue;
            case 47:
                // b 0: ask this object for its value a; b above 0: the first object with id b
                if (b == 0) {
                    a = pObj->pfnHandler(DYNOBJ_MSG_GET_VALUE, pObj, (void*)a, NULL);
                } else if (b >= 0) {
                    a = Kernel_QueryActorById(b, a);
                }
                break;
            case 56:
                if (c == 0) {
                    Kernel_PostPairByActorId(pObj->nActorId, b, a);
                } else {
                    Kernel_PostPairByActorId(c, b, a);
                }
                continue;
            case 58:
                Kernel_PostPairByKey(c, b, a);
                continue;
            case 57:
                Kernel_PostPairByGroup(c, b, a);
                continue;
            case 60:
                fn_8000E948(c, b, a);
                continue;
            case 61:
                fn_8000E9A8(c, b, a);
                continue;
            case 10:
            case 14:
            case 15:
                break;
            default:
                continue;
            }
        }
        gRPNStack[nSp++] = a;
    } while ((s8)*pCode != 0);
    return gRPNStack[--nSp];
}

// Resets the constant-alpha flag, TEV stages 0-2's constant alpha selector (0x1C) and texture
// coordinates 0-2 (from texture coordinate 0 through matrix 0x3C).
void TX_vInitModule(void) {
    *gpConstantAlphaActive = 0;
    GXSetTevKAlphaSel(0, 0x1C);
    GXSetTevKAlphaSel(1, 0x1C);
    GXSetTevKAlphaSel(2, 0x1C);
    fn_80010114(0, 1, 4, 0x3C);
    fn_80010114(1, 1, 4, 0x3C);
    fn_80010114(2, 1, 4, 0x3C);
}

void TX_vCloseModule(void) {
}

// Set up the texture stages for one of a bank's textures, after the stage GxUtil_SetAlphaMaskStage
// sets up when GxUtil_IsAlphaMaskOn says so. A TX_TEXTURE_PAIRED texture (two GX objects) gets two
// stages; a palettized one loads its palette. With no bank, one untextured stage draws the vertex colour.
void TX_vSetupTexture(TX_STextureGroup* pBank, TX_STextureGroupTexture* pTex) {
    // The second texture's map and stage, or a palettized texture's. fake match: s32, so the copy
    // of the int nStage keeps its own register.
    s32 nMap;
    GXTexObj* pObj;
    int nStage;

    nStage = 0;
    if (GxUtil_IsAlphaMaskOn()) {
        nStage = 1;
    }
    if (pBank != NULL) {
        pObj = (GXTexObj*)&pBank->pGXObjs[pTex->nGXObj];
        if (pTex->uFlags & TX_TEXTURE_PAIRED) {
            GXSetNumTexGens(nStage + 1);
            GXSetTevOrder(nStage, nStage, nStage, 4);
            nMap = nStage + 1;
            GXSetTevOrder(nMap, nStage, nMap, 4);
            if (pTex->nPalette != -1) {
                GXLoadTlut((GXTlutObj*)&pBank->pGXTluts[pTex->nGXObj], nStage);
            }
            GXLoadTexObj(pObj, nStage);
            GXLoadTexObj((GXTexObj*)((TX_STextureGroupTextureExtra*)pObj + 1), nMap);
            GXSetNumTevStages(nStage + 2);
            if (*gpConstantAlphaActive) {
                if (GxUtil_IsAlphaMaskOn()) {
                    GxUtil_SetAlphaMaskStage(*gpConstantAlphaActive);
                    GXSetTevColorIn(nStage, 0xF, 8, 0xA, 0xF);
                    GXSetTevColorOp(nStage, 0, 0, 1, 1, 0);
                    GXSetTevAlphaIn(nStage, 7, 0, 6, 7);
                    GXSetTevAlphaOp(nStage, 0, 0, 1, 1, 0);
                } else {
                    GXSetTevColorIn(nStage, 0xF, 8, 0xA, 0xF);
                    GXSetTevColorOp(nStage, 0, 0, 1, 1, 0);
                    GXSetTevAlphaIn(nStage, 7, 6, 6, 7);
                    GXSetTevAlphaOp(nStage, 0, 0, 1, 1, 0);
                }
                GXSetTevColorIn(nMap, 0xF, 0, 0xC, 0xF);
                GXSetTevColorOp(nMap, 0, 0, 0, 1, 0);
                GXSetTevAlphaIn(nMap, 4, 7, 6, 7);
                GXSetTevAlphaOp(nMap, 0xE, 0, 1, 1, 0);
            } else {
                if (GxUtil_IsAlphaMaskOn()) {
                    GxUtil_SetAlphaMaskStage(*gpConstantAlphaActive);
                    GXSetTevColorIn(nStage, 0xF, 8, 0xA, 0xF);
                    GXSetTevColorOp(nStage, 0, 0, 1, 1, 0);
                    GXSetTevAlphaIn(nStage, 7, 0, 6, 7);
                    GXSetTevAlphaOp(nStage, 0, 0, 1, 1, 0);
                } else {
                    GXSetTevColorIn(nStage, 0xF, 8, 0xA, 0xF);
                    GXSetTevColorOp(nStage, 0, 0, 1, 1, 0);
                    GXSetTevAlphaIn(nStage, 7, 6, 6, 7);
                    GXSetTevAlphaOp(nStage, 0, 0, 1, 1, 0);
                }
                GXSetTevColorIn(nMap, 0xF, 0, 0xC, 0xF);
                GXSetTevColorOp(nMap, 0, 0, 0, 1, 0);
                GXSetTevAlphaIn(nMap, 7, 4, 5, 7);
                GXSetTevAlphaOp(nMap, 0, 0, 1, 1, 0);
            }
            return;
        }
        if (pTex->nFormat == GX_TF_I4 || pTex->nFormat == GX_TF_I8) {
            GXSetNumTexGens(nStage + 1);
            GXSetTevOrder(nStage, nStage, nStage, 4);
            GXLoadTexObj(pObj, nStage);
            GXSetNumTevStages(nStage + 1);
            if (*gpConstantAlphaActive) {
                if (GxUtil_IsAlphaMaskOn()) {
                    GxUtil_SetAlphaMaskStage(*gpConstantAlphaActive);
                    return;
                }
                GXSetTevColorIn(nStage, 0xF, 0xA, 0xC, 0xF);
                GXSetTevColorOp(nStage, 0, 0, 1, 1, 0);
                GXSetTevAlphaIn(nStage, 7, 4, 6, 7);
                GXSetTevAlphaOp(nStage, 0, 0, 1, 1, 0);
            } else {
                if (GxUtil_IsAlphaMaskOn()) {
                    GxUtil_SetAlphaMaskStage(*gpConstantAlphaActive);
                    return;
                }
                GXSetTevColorIn(nStage, 0xF, 0xA, 0xC, 0xF);
                GXSetTevColorOp(nStage, 0, 0, 1, 1, 0);
                GXSetTevAlphaIn(nStage, 7, 4, 5, 7);
                GXSetTevAlphaOp(nStage, 0, 0, 1, 1, 0);
            }
        } else if (pTex->nFormat == GX_TF_C8) {
            GXSetNumTexGens(nStage + 1);
            nMap = nStage;
            GXSetTevOrder(nStage, nStage, nStage, 4);
            if (pTex->nPalette != -1) {
                GXLoadTlut((GXTlutObj*)&pBank->pGXTluts[pTex->nGXObj], nStage);
            }
            GXLoadTexObj(pObj, nMap);
            GXSetNumTevStages(nStage + 1);
            if (*gpConstantAlphaActive) {
                if (GxUtil_IsAlphaMaskOn()) {
                    GxUtil_SetAlphaMaskStage(*gpConstantAlphaActive);
                    GXSetTevColorIn(nMap, 0xF, 8, 0xA, 0xF);
                    GXSetTevColorOp(nMap, 0, 0, 1, 1, 0);
                    GXSetTevAlphaIn(nMap, 7, 4, 0, 7);
                    GXSetTevAlphaOp(nMap, 0, 0, 1, 1, 0);
                } else {
                    GXSetTevColorIn(nMap, 0xF, 8, 0xA, 0xF);
                    GXSetTevColorOp(nMap, 0, 0, 1, 1, 0);
                    GXSetTevAlphaIn(nMap, 7, 4, 6, 7);
                    GXSetTevAlphaOp(nMap, 0, 0, 1, 1, 0);
                }
            } else {
                if (GxUtil_IsAlphaMaskOn()) {
                    GxUtil_SetAlphaMaskStage(*gpConstantAlphaActive);
                    GXSetTevColorIn(nMap, 0xF, 8, 0xA, 0xF);
                    GXSetTevColorOp(nMap, 0, 0, 1, 1, 0);
                    GXSetTevAlphaIn(nMap, 7, 4, 0, 7);
                    GXSetTevAlphaOp(nMap, 0, 0, 1, 1, 0);
                } else {
                    GXSetTevColorIn(nMap, 0xF, 8, 0xA, 0xF);
                    GXSetTevColorOp(nMap, 0, 0, 1, 1, 0);
                    GXSetTevAlphaIn(nMap, 7, 4, 6, 7);
                    GXSetTevAlphaOp(nMap, 0, 0, 1, 1, 0);
                }
            }
        } else {
            GXSetNumTexGens(nStage + 1);
            GXSetTevOrder(nStage, nStage, nStage, 4);
            GXLoadTexObj(pObj, nStage);
            GXSetNumTevStages(nStage + 1);
            if (*gpConstantAlphaActive) {
                if (GxUtil_IsAlphaMaskOn()) {
                    GxUtil_SetAlphaMaskStage(*gpConstantAlphaActive);
                    GXSetTevColorIn(nStage, 0xF, 8, 0xA, 0xF);
                    GXSetTevColorOp(nStage, 0, 0, 1, 1, 0);
                    GXSetTevAlphaIn(nStage, 7, 4, 0, 7);
                    GXSetTevAlphaOp(nStage, 0, 0, 1, 1, 0);
                } else {
                    GXSetTevColorIn(nStage, 0xF, 8, 0xA, 0xF);
                    GXSetTevColorOp(nStage, 0, 0, 1, 1, 0);
                    GXSetTevAlphaIn(nStage, 7, 4, 6, 7);
                    GXSetTevAlphaOp(nStage, 0, 0, 1, 1, 0);
                }
            } else {
                if (GxUtil_IsAlphaMaskOn()) {
                    GxUtil_SetAlphaMaskStage(*gpConstantAlphaActive);
                    GXSetTevColorIn(nStage, 0xF, 8, 0xA, 0xF);
                    GXSetTevColorOp(nStage, 0, 0, 1, 1, 0);
                    GXSetTevAlphaIn(nStage, 7, 4, 0, 7);
                    GXSetTevAlphaOp(nStage, 0, 0, 1, 1, 0);
                } else {
                    GXSetTevColorIn(nStage, 0xF, 8, 0xA, 0xF);
                    GXSetTevColorOp(nStage, 0, 0, 1, 1, 0);
                    GXSetTevAlphaIn(nStage, 7, 4, 5, 7);
                    GXSetTevAlphaOp(nStage, 0, 0, 1, 1, 0);
                }
            }
        }
        return;
    }
    if (*gpConstantAlphaActive) {
        GXSetTevColorIn(nStage, 0xF, 0xF, 0xF, 0xA);
        GXSetTevColorOp(nStage, 0, 0, 0, 1, 0);
        GXSetTevAlphaIn(nStage, 7, 7, 7, 6);
        GXSetTevAlphaOp(nStage, 0, 0, 1, 1, 0);
        return;
    }
    GXSetNumTexGens(0);
    GXSetNumTevStages(1);
    GXSetTevOrder(0, 0xFF, 0xFF, 4);
    GXSetTevColorIn(nStage, 0xF, 0xF, 0xF, 0xA);
    GXSetTevColorOp(nStage, 0, 0, 0, 1, 0);
    GXSetTevAlphaIn(nStage, 7, 7, 7, 5);
    GXSetTevAlphaOp(nStage, 0, 0, 1, 1, 0);
}

TX_STextureGroup* TX_spDownloadData(TStreamData* pObject, TX_STextureGroup* pBank, int n) {
    return TX_spParseTextureGroupFromStream(pObject->pData, pBank, n);
}

// Called for a character's dynamic textures once its skins' materials use them; does nothing.
void TX_OnMaterialsSetUp_Empty(TX_STextureGroup* pTextureGroup) {
}

// The data (after a 0x10-byte header) is the bank's first 8 bytes, then four sections: the
// textures, the palette rows, the pixels and the palette colours. With n -2 the bank keeps
// pointing into the data; otherwise it copies the pixels and colours and sets up the GX objects.
// n is added to every level's and every palette's nUnreadVRAMAddress.
static TX_STextureGroup* TX_spParseTextureGroupFromStream(u8* p, TX_STextureGroup* pInto, int n) {
    int k;
    TX_STextureGroupHeader* pHead;
    TX_SFileChukHeader* pSection;
    TX_SFileChukHeader* pPixels;
    u8* pTables;
    u8* pColors;
    TX_STextureGroupTexture* pTex;
    TX_STextureGroupCLUT* pPalette;
    int nSize;
    int i;
    TX_STextureGroup* pBank;
    int j;

    // `((T*)p)++` gives the T at p and moves p past it
    p += 0x10;
    pHead = ((TX_STextureGroupHeader*)p)++;
    nSize = sizeof(TX_STextureGroup) + pHead->nTextures * sizeof(TX_STextureGroupTexture) +
            pHead->nPalettes * sizeof(TX_STextureGroupCLUT);
    nSize += pHead->nTextures * sizeof(TX_STextureGroupTextureExtra) +
             pHead->nPalettes * sizeof(TX_STextureGroupCLUTExtra);
    if (pInto != NULL) {
        pBank = pInto;
    } else {
        pBank = Circular_MemAllocFunc(nSize, MEMTYPE_LOW, 0x10, "LLTex.c", 0x717);
        pInto = pBank;
    }
    // the bank's first 8 bytes, its counts with them, as the data has them
    *(TX_STextureGroupHeader*)pBank = *pHead;
    pTables = (u8*)(pInto + 1);
    pBank->pTextures = (TX_STextureGroupTexture*)pTables;
    pTables += pBank->nTextures * sizeof(TX_STextureGroupTexture);
    pBank->pPalettes = (TX_STextureGroupCLUT*)pTables;
    pTables += pBank->nPalettes * sizeof(TX_STextureGroupCLUT);
    pBank->pGXObjs = (TX_STextureGroupTextureExtra*)pTables;
    pTables += pBank->nTextures * sizeof(TX_STextureGroupTextureExtra);
    pBank->pGXTluts = (TX_STextureGroupCLUTExtra*)pTables;

    pSection = ((TX_SFileChukHeader*)p)++;
    Mem_cpy(pBank->pTextures, p, pBank->nTextures * sizeof(TX_STextureGroupTexture));
    p += pSection->nSize;
    pSection = ((TX_SFileChukHeader*)p)++;
    Mem_cpy(pBank->pPalettes, p, pBank->nPalettes * sizeof(TX_STextureGroupCLUT));
    p += pSection->nSize;
    pPixels = ((TX_SFileChukHeader*)p)++;
    if (n != -2) {
        pBank->pPixels = Circular_MemAllocFunc(pPixels->nSize, MEMTYPE_LOW, 0x20, "LLTex.c", 0x77A);
        pBank->nUnreadPixelSize = pPixels->nSize;
        Mem_cpy(pBank->pPixels, p, pPixels->nSize);
    } else {
        pBank->pPixels = p;
    }
    pBank->nVRAMOffset = n;
    pBank->bUnread = 0;
    if (n == -1) {
        pBank->bNoFree = 1;
    } else {
        pBank->bNoFree = 0;
    }

    for (i = 0; i < pBank->nTextures; i++) {
        pTex = &pBank->pTextures[i];
        for (j = 0; j < pTex->nMips; j++) {
            pTex->aMips[j].nUnreadVRAMAddress += (s16)pBank->nVRAMOffset;
        }
        if (n != -2) {
            if (pTex->nPalette == -1) {
                GXInitTexObj(&pBank->pGXObjs[pTex->nGXObj].tex, pBank->pPixels + pTex->aMips[0].uPixels,
                             pTex->nWidth, pTex->nHeight, pTex->nFormat,
                             (pTex->uWrapFlags & TX_TEXTURE_CLAMP_S) ? GX_CLAMP : GX_REPEAT,
                             (pTex->uWrapFlags & TX_TEXTURE_CLAMP_T) ? GX_CLAMP : GX_REPEAT,
                             pTex->nMips > 1 ? 1 : 0);
            } else {
                GXInitTexObjCI(&pBank->pGXObjs[pTex->nGXObj].tex, pBank->pPixels + pTex->aMips[0].uPixels,
                               pTex->nWidth, pTex->nHeight, pTex->nFormat,
                               (pTex->uWrapFlags & TX_TEXTURE_CLAMP_S) ? GX_CLAMP : GX_REPEAT,
                               (pTex->uWrapFlags & TX_TEXTURE_CLAMP_T) ? GX_CLAMP : GX_REPEAT, 0, GX_TLUT0);
            }
            if (pTex->nMips > 1) {
                GXInitTexObjLOD(&pBank->pGXObjs[pTex->nGXObj].tex, GX_LIN_MIP_LIN, GX_LINEAR, 0.0f,
                                pTex->nMips - 1.0f, -2.0f, 0, 0, GX_ANISO_1);
            }
        }
    }

    p += pPixels->nSize;
    pSection = ((TX_SFileChukHeader*)p)++;
    if (pSection->nSize > 0) {
        if (n != -2) {
            pBank->pColors = Circular_MemAllocFunc(pSection->nSize, MEMTYPE_LOW, 0x20, "LLTex.c", 0x7FB);
            pBank->nColorsSize = pSection->nSize;
            Mem_cpy(pBank->pColors, p, pSection->nSize);
        } else {
            pBank->pColors = p;
        }
    } else {
        pBank->pColors = NULL;
    }
    if (pBank->nColorsSize == 0x200) {
        pColors = pBank->pColors;
    } else {
        pColors = p;
    }

    for (k = 0; k < pBank->nPalettes; k++) {
        pPalette = &pBank->pPalettes[k];
        pPalette->nUnreadVRAMAddress += (s16)pBank->nVRAMOffset;
        if (n != -2) {
            // every row is set up into the bank's first GX palette object
            GXInitTlutObj((GXTlutObj*)pBank->pGXTluts, pColors + pPalette->uColors, pPalette->nFormat,
                          pPalette->nEntries);
        }
    }
    return pBank;
}

// Frees a bank's pixel and palette data, unless they are not its own.
void TX_vFreeTextureDataInTextureGroup(TX_STextureGroup* pBank) {
    if (pBank->pPixels != NULL && pBank->bNoFree != 1) {
        Circular_MemFreeFunc(pBank->pPixels);
        pBank->pPixels = NULL;
    }
    if (pBank->pColors != NULL && pBank->pColors != pBank->pPixels && pBank->bNoFree != 1) {
        Circular_MemFreeFunc(pBank->pColors);
        pBank->pColors = NULL;
    }
}

// Frees a texture bank: its pixel data, then the bank itself.
void TX_vFreeTextureGroup(TX_STextureGroup* pBank) {
    TX_vFreeTextureDataInTextureGroup(pBank);
    Circular_MemFreeFunc(pBank);
}

// The index of the bank's texture with this packed name, or TX_NO_TEXTURE_INDEX.
int TX_uiFindTextureIndexFromID(TX_STextureGroup* pBank, u64 uHash) {
    u32 i;
    u64 uEntryHash;

    for (i = 0; i < pBank->nTextures; i++) {
        uEntryHash = pBank->pTextures[i].uName;
        if (uEntryHash == uHash) return i;
    }
    return TX_NO_TEXTURE_INDEX;
}

void fn_800100B0(TX_STextureGroup* pBank, TX_STextureGroupTexture* p8, TX_STextureGroupCLUT* pC, void* p10,
                 void* p14, int nNumTex, int nNumPalettes) {
    Mem_set(pBank, 0, sizeof(TX_STextureGroup));
    pBank->pTextures = p8;
    pBank->pPalettes = pC;
    pBank->pGXObjs = p10;
    pBank->pGXTluts = p14;
    pBank->nTextures = nNumTex;
    pBank->nPalettes = nNumPalettes;
}

static void fn_80010114(int nDst, int nFunc, int nSrc, int nMtx) {
    GXSetTexCoordGen2(nDst, nFunc, nSrc, nMtx, 0, 125);   // no normalizing, GX_PTIDENTITY
}
