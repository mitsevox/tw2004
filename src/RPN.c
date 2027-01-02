// RPN.c: the interpreter of the byte-code scripts in the stream files, which work on a stack of values
// (RPN: reverse Polish notation). They say which of a file's objects to load, and run as a course object
// is hit or released.

#include "engine.h"
#include "dynobj.h"

int* gpRPNExtraVars;
int* gpRPNVarsTimes5;
int* gpRPNLookupTable;
int* gpRPNVars;
u8 gbRPNDisabled;
int gRPNStack[RPN_STACK_SIZE];

// Runs a script and returns the value left on top: 1 for an empty one, 0 while gbRPNDisabled is set.
// The stack starts with a 1 and, when it is not negative, nFirstValue above it. nArgument is for
// RPN_OP_PUSH_ARGUMENT; pObj is the object the script belongs to.
int RPN_RunScript(u8* pCode, int nArgument, int nFirstValue, DynObj* pObj) {
    int nTop;
    int nSecond;
    int nSize;
    int nThird;
    int nOp;

    nTop = 0;
    nSecond = nTop;
    nThird = 0;
    if ((s8)*pCode == RPN_OP_END) {
        return 1;
    }
    if (gbRPNDisabled) {
        return 0;
    }
    gRPNStack[0] = 1;
    nSize = 1;
    if (nFirstValue >= 0) {
        gRPNStack[1] = nFirstValue;
        nSize = 2;
    }
    do {
        nOp = (s8)*pCode++;
        if (nOp & RPN_OP_PUSH_LOW_BITS) {
            nTop = nOp & 0x7F;
        } else {
            if (nOp >= RPN_OP_NOT) {
                nTop = gRPNStack[--nSize];
                if (nOp >= RPN_OP_SET_VAR) {
                    nSecond = gRPNStack[--nSize];
                    if (nOp >= RPN_OP_POST_PAIR_TO_ACTOR) {
                        nThird = gRPNStack[--nSize];
                    }
                }
            }
            switch (nOp) {
            case RPN_OP_PUSH_NEGATIVE:
                nTop = -(*pCode++ + 1);
                break;
            case RPN_OP_PUSH_BYTE:
                nTop = *pCode;
                pCode++;
                nTop += 0x80;
                break;
            case RPN_OP_PUSH_SHORT:
                nTop = pCode[1] | ((s8)pCode[0] << 8);
                pCode += 2;
                break;
            case RPN_OP_PUSH_LONG:
                nTop = (s8)*pCode++ << 8;
                nTop = (nTop | *pCode++) << 8;
                nTop = (nTop | *pCode++) << 8;
                nTop |= *pCode++;
                break;
            case RPN_OP_PUSH_ARGUMENT:
                nTop = nArgument;
                break;
            case RPN_OP_JUMP:
                pCode += *pCode;
                continue;
            case RPN_OP_GET_VAR:
                nTop = gpRPNVars[nTop];
                break;
            case RPN_OP_GET_POINTED:
                nTop = *(int*)gpRPNVars[nTop + RPN_FIRST_POINTER_VAR];
                break;
            case RPN_OP_GET_VAR_TIMES5:
                nTop = gpRPNVarsTimes5[nTop] / 5;
                break;
            case RPN_OP_GET_EXTRA_VAR:
                nTop = gpRPNExtraVars[nTop];
                break;
            case RPN_OP_SET_VAR:
                gpRPNVars[nTop] = nSecond;
                continue;
            case RPN_OP_SET_POINTED:
                *(int*)gpRPNVars[nTop + RPN_FIRST_POINTER_VAR] = nSecond;
                continue;
            case RPN_OP_SET_VAR_TIMES5:
                gpRPNVarsTimes5[nTop] = nSecond * 5;
                continue;
            case RPN_OP_SET_EXTRA_VAR:
                gpRPNExtraVars[nTop] = nSecond;
                continue;
            case RPN_OP_INCREMENT_VAR:
                gpRPNVars[nTop]++;
                break;
            case RPN_OP_INCREMENT_POINTER:
                gpRPNVars[nTop + RPN_FIRST_POINTER_VAR]++;
                break;
            case RPN_OP_INCREMENT_VAR_TIMES5:
                gpRPNVarsTimes5[nTop] += 5;
                break;
            case RPN_OP_INCREMENT_EXTRA_VAR:
                gpRPNExtraVars[nTop]++;
                break;
            case RPN_OP_DECREMENT_VAR:
                gpRPNVars[nTop]--;
                break;
            case RPN_OP_DECREMENT_POINTER:
                gpRPNVars[nTop + RPN_FIRST_POINTER_VAR]--;
                break;
            case RPN_OP_DECREMENT_VAR_TIMES5:
                gpRPNVarsTimes5[nTop] -= 5;
                break;
            case RPN_OP_DECREMENT_EXTRA_VAR:
                gpRPNExtraVars[nTop]--;
                break;
            case RPN_OP_ADD_TO_VAR:
                gpRPNVars[nTop] += nSecond;
                break;
            case RPN_OP_ADD_TO_POINTER:
                gpRPNVars[nTop + RPN_FIRST_POINTER_VAR] += nSecond;
                break;
            case RPN_OP_ADD_TO_VAR_TIMES5:
                gpRPNVarsTimes5[nTop] += nSecond * 5;
                break;
            case RPN_OP_ADD_TO_EXTRA_VAR:
                gpRPNExtraVars[nTop] += nSecond;
                break;
            case RPN_OP_SUBTRACT_FROM_VAR:
                gpRPNVars[nTop] -= nSecond;
                break;
            case RPN_OP_SUBTRACT_FROM_POINTER:
                gpRPNVars[nTop + RPN_FIRST_POINTER_VAR] -= nSecond;
                break;
            case RPN_OP_SUBTRACT_FROM_VAR_TIMES5:
                gpRPNVarsTimes5[nTop] -= nSecond * 5;
                break;
            case RPN_OP_SUBTRACT_FROM_EXTRA_VAR:
                gpRPNExtraVars[nTop] -= nSecond;
                break;
            case RPN_OP_NOT:
                nTop = nTop == 0;
                break;
            case RPN_OP_RANDOM:
                if (nTop >= 0) {
                    nTop %= RPN_LOOKUP_TABLE_SIZE;
                    nTop = gpRPNLookupTable[nTop];
                } else {
                    int nSign;

                    nSecond = (int)Misc_RandFunc(RANDOM_GAME);
                    nSign = nSecond >> 31;
                    nSecond = (nSign + nSecond) ^ nSign;   // nSecond's absolute value
                    nTop = nSecond % -nTop;
                }
                break;
            case RPN_OP_JUMP_IF_ZERO:
                if (nTop == 0) {
                    pCode += *pCode;
                } else {
                    pCode++;
                }
                continue;
            case RPN_OP_EQUAL:
                nTop = nSecond == nTop;
                break;
            case RPN_OP_NOT_EQUAL:
                nTop = nSecond != nTop;
                break;
            case RPN_OP_GREATER:
                nTop = nSecond > nTop;
                break;
            case RPN_OP_GREATER_EQUAL:
                nTop = nSecond >= nTop;
                break;
            case RPN_OP_LESS:
                nTop = nSecond < nTop;
                break;
            case RPN_OP_LESS_EQUAL:
                nTop = nSecond <= nTop;
                break;
            case RPN_OP_ADD:
                nTop += nSecond;
                break;
            case RPN_OP_SUBTRACT:
                nTop = nSecond - nTop;
                break;
            case RPN_OP_MULTIPLY:
                nTop *= nSecond;
                break;
            case RPN_OP_DIVIDE:
                nTop = nSecond / nTop;
                break;
            case RPN_OP_MODULO:
                if (nTop <= 0) {
                    nTop = nSecond & -nTop;
                } else {
                    nTop = nSecond % nTop;
                }
                break;
            case RPN_OP_AND:
                nTop = nSecond != 0 && nTop != 0;
                break;
            case RPN_OP_OR:
                nTop = nSecond != 0 || nTop != 0;
                break;
            case RPN_OP_RETURN_IF_ZERO:
                if (nSecond == 0) {
                    return nTop;
                }
                continue;
            case RPN_OP_GET_OBJECT_VALUE:
                if (nSecond == 0) {
                    nTop = pObj->pfnHandler(DYNOBJ_MSG_GET_VALUE, pObj, (void*)nTop, NULL);
                } else if (nSecond >= 0) {
                    nTop = Kernel_QueryActorById(nSecond, nTop);
                }
                break;
            case RPN_OP_POST_PAIR_TO_ACTOR:
                if (nThird == 0) {
                    Kernel_PostPairByActorId(pObj->nActorId, nSecond, nTop);
                } else {
                    Kernel_PostPairByActorId(nThird, nSecond, nTop);
                }
                continue;
            case RPN_OP_POST_PAIR_TO_KEY:
                Kernel_PostPairByKey(nThird, nSecond, nTop);
                continue;
            case RPN_OP_POST_PAIR_TO_GROUP:
                Kernel_PostPairByGroup(nThird, nSecond, nTop);
                continue;
            case RPN_OP_SEND_COUNTER_MESSAGE:
                ObjCounter_SendMessageToActor(nThird, nSecond, nTop);
                continue;
            case RPN_OP_SEND_COUNTER_GROUP_MESSAGE:
                ObjCounter_SendMessageToGroup(nThird, nSecond, nTop);
                continue;
            case RPN_OP_KEEP1:
            case RPN_OP_KEEP2:
            case RPN_OP_KEEP3:
                break;
            default:
                continue;
            }
        }
        gRPNStack[nSize++] = nTop;
    } while ((s8)*pCode != RPN_OP_END);
    return gRPNStack[--nSize];
}
