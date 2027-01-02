// fe_hints.c: sends the menus the messages ("hints") that fill the EA Sports Bio screens (EASportsBio.c).
// There is a function for each set of values a message can carry.

#include "game_types.h"
#include "platform.h"
#include "frontend/fe.h"
#include "game/frontend.h"
#include "frontend/uistudio.h"

static int FE_SetHintString(MsgArg* pArg, char* sz);

// Sends the menus message nMsg with one number, when there is a front end.
void FE_SendHintInt(int nMsg, s32 nA) {
    MsgArg arg;

    if (gpFrontEnd != NULL) {
        arg.i = nA;
        UISProcessHint(gpFrontEnd->pHandler, nMsg, 1, (s32*)&arg);
    }
}

// Sends the menus message nMsg with a number and a string, when there is a front end.
void FE_SendHintIntString(int nMsg, s32 nA, char* szB) {
    MsgString str;
    MsgArg args[2];

    if (gpFrontEnd != NULL) {
        args[0].i = nA;
        args[1].p = &str;
        FE_SetHintString(&args[1], szB);
        UISProcessHint(gpFrontEnd->pHandler, nMsg, 2, (s32*)args);
    }
}

// Sends the menus message nMsg with a number, a string and a number, when there is a front end.
void FE_SendHintIntStringInt(int nMsg, s32 nA, char* szB, s32 nC) {
    MsgArg args[3];
    MsgString str;

    if (gpFrontEnd != NULL) {
        args[0].i = nA;
        args[1].p = &str;
        FE_SetHintString(&args[1], szB);
        args[2].i = nC;
        UISProcessHint(gpFrontEnd->pHandler, nMsg, 3, (s32*)args);
    }
}

// Points the string that the message argument pArg holds at sz. Always 0.
static int FE_SetHintString(MsgArg* pArg, char* sz) {
    ((MsgString*)pArg->p)->pStr = sz;
    ((MsgString*)pArg->p)->nLen = strlen(sz);
    return 0;
}

// Sends the menus message nMsg with a string (which comes first here); -1 when there is no front end, else 0.
int FE_SendHintString(char* sz, int nMsg) {
    MsgArg arg;
    MsgString str;

    if (gpFrontEnd == NULL) {
        return -1;
    }
    arg.p = &str;
    FE_SetHintString(&arg, sz);
    UISProcessHint(gpFrontEnd->pHandler, nMsg, 1, (s32*)&arg);
    return 0;
}

// Sends the menus message nMsg with six numbers and a float, when there is a front end.
void FE_SendHint7Args(int nMsg, s32 nA, s32 nB, s32 nC, s32 nD, s32 nE, s32 nF, f32 fG) {
    MsgArg args[7];

    if (gpFrontEnd != NULL) {
        args[0].i = nA;
        args[1].i = nB;
        args[2].i = nC;
        args[3].i = nD;
        args[4].i = nE;
        args[5].i = nF;
        args[6].f = fG;
        UISProcessHint(gpFrontEnd->pHandler, nMsg, 7, (s32*)args);
    }
}

// Sends the menus message nMsg with ten numbers, when there is a front end.
void FE_SendHint10Args(int nMsg, s32 nA, s32 nB, s32 nC, s32 nD, s32 nE, s32 nF, s32 nG, s32 nH, s32 nI,
                       s32 nJ) {
    MsgArg args[10];

    if (gpFrontEnd != NULL) {
        args[0].i = nA;
        args[1].i = nB;
        args[2].i = nC;
        args[3].i = nD;
        args[4].i = nE;
        args[5].i = nF;
        args[6].i = nG;
        args[7].i = nH;
        args[8].i = nI;
        args[9].i = nJ;
        UISProcessHint(gpFrontEnd->pHandler, nMsg, 10, (s32*)args);
    }
}
