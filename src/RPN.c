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
    int a;
    int b;
    int nSize;
    int c;
    int nOp;

    a = 0;
    b = a;
    c = 0;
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
            a = nOp & 0x7F;
        } else {
            if (nOp >= RPN_OP_NOT) {
                a = gRPNStack[--nSize];
                if (nOp >= RPN_OP_SET_VAR) {
                    b = gRPNStack[--nSize];
                    if (nOp >= RPN_OP_POST_PAIR_TO_ACTOR) {
                        c = gRPNStack[--nSize];
                    }
                }
            }
            switch (nOp) {
            case RPN_OP_PUSH_NEGATIVE:
                a = -(*pCode++ + 1);
                break;
            case RPN_OP_PUSH_BYTE:
                a = *pCode;
                pCode++;
                a += 0x80;
                break;
            case RPN_OP_PUSH_SHORT:
                a = pCode[1] | ((s8)pCode[0] << 8);
                pCode += 2;
                break;
            case RPN_OP_PUSH_LONG:
                a = (s8)*pCode++ << 8;
                a = (a | *pCode++) << 8;
                a = (a | *pCode++) << 8;
                a |= *pCode++;
                break;
            case RPN_OP_PUSH_ARGUMENT:
                a = nArgument;
                break;
            case RPN_OP_JUMP:
                pCode += *pCode;
                continue;
            case RPN_OP_GET_VAR:
                a = gpRPNVars[a];
                break;
            case RPN_OP_GET_POINTED:
                a = *(int*)gpRPNVars[a + RPN_FIRST_POINTER_VAR];
                break;
            case RPN_OP_GET_VAR_TIMES5:
                a = gpRPNVarsTimes5[a] / 5;
                break;
            case RPN_OP_GET_EXTRA_VAR:
                a = gpRPNExtraVars[a];
                break;
            case RPN_OP_SET_VAR:
                gpRPNVars[a] = b;
                continue;
            case RPN_OP_SET_POINTED:
                *(int*)gpRPNVars[a + RPN_FIRST_POINTER_VAR] = b;
                continue;
            case RPN_OP_SET_VAR_TIMES5:
                gpRPNVarsTimes5[a] = b * 5;
                continue;
            case RPN_OP_SET_EXTRA_VAR:
                gpRPNExtraVars[a] = b;
                continue;
            case RPN_OP_INCREMENT_VAR:
                gpRPNVars[a]++;
                break;
            case RPN_OP_INCREMENT_POINTER:
                gpRPNVars[a + RPN_FIRST_POINTER_VAR]++;
                break;
            case RPN_OP_INCREMENT_VAR_TIMES5:
                gpRPNVarsTimes5[a] += 5;
                break;
            case RPN_OP_INCREMENT_EXTRA_VAR:
                gpRPNExtraVars[a]++;
                break;
            case RPN_OP_DECREMENT_VAR:
                gpRPNVars[a]--;
                break;
            case RPN_OP_DECREMENT_POINTER:
                gpRPNVars[a + RPN_FIRST_POINTER_VAR]--;
                break;
            case RPN_OP_DECREMENT_VAR_TIMES5:
                gpRPNVarsTimes5[a] -= 5;
                break;
            case RPN_OP_DECREMENT_EXTRA_VAR:
                gpRPNExtraVars[a]--;
                break;
            case RPN_OP_ADD_TO_VAR:
                gpRPNVars[a] += b;
                break;
            case RPN_OP_ADD_TO_POINTER:
                gpRPNVars[a + RPN_FIRST_POINTER_VAR] += b;
                break;
            case RPN_OP_ADD_TO_VAR_TIMES5:
                gpRPNVarsTimes5[a] += b * 5;
                break;
            case RPN_OP_ADD_TO_EXTRA_VAR:
                gpRPNExtraVars[a] += b;
                break;
            case RPN_OP_SUBTRACT_FROM_VAR:
                gpRPNVars[a] -= b;
                break;
            case RPN_OP_SUBTRACT_FROM_POINTER:
                gpRPNVars[a + RPN_FIRST_POINTER_VAR] -= b;
                break;
            case RPN_OP_SUBTRACT_FROM_VAR_TIMES5:
                gpRPNVarsTimes5[a] -= b * 5;
                break;
            case RPN_OP_SUBTRACT_FROM_EXTRA_VAR:
                gpRPNExtraVars[a] -= b;
                break;
            case RPN_OP_NOT:
                a = a == 0;
                break;
            case RPN_OP_RANDOM:
                if (a >= 0) {
                    a %= RPN_LOOKUP_TABLE_SIZE;
                    a = gpRPNLookupTable[a];
                } else {
                    int nSign;

                    b = (int)Misc_RandFunc(RANDOM_GAME);
                    nSign = b >> 31;
                    b = (nSign + b) ^ nSign;   // b's absolute value
                    a = b % -a;
                }
                break;
            case RPN_OP_JUMP_IF_ZERO:
                if (a == 0) {
                    pCode += *pCode;
                } else {
                    pCode++;
                }
                continue;
            case RPN_OP_EQUAL:
                a = b == a;
                break;
            case RPN_OP_NOT_EQUAL:
                a = b != a;
                break;
            case RPN_OP_GREATER:
                a = b > a;
                break;
            case RPN_OP_GREATER_EQUAL:
                a = b >= a;
                break;
            case RPN_OP_LESS:
                a = b < a;
                break;
            case RPN_OP_LESS_EQUAL:
                a = b <= a;
                break;
            case RPN_OP_ADD:
                a += b;
                break;
            case RPN_OP_SUBTRACT:
                a = b - a;
                break;
            case RPN_OP_MULTIPLY:
                a *= b;
                break;
            case RPN_OP_DIVIDE:
                a = b / a;
                break;
            case RPN_OP_MODULO:
                if (a <= 0) {
                    a = b & -a;
                } else {
                    a = b % a;
                }
                break;
            case RPN_OP_AND:
                a = b != 0 && a != 0;
                break;
            case RPN_OP_OR:
                a = b != 0 || a != 0;
                break;
            case RPN_OP_RETURN_IF_ZERO:
                if (b == 0) {
                    return a;
                }
                continue;
            case RPN_OP_GET_OBJECT_VALUE:
                if (b == 0) {
                    a = pObj->pfnHandler(DYNOBJ_MSG_GET_VALUE, pObj, (void*)a, NULL);
                } else if (b >= 0) {
                    a = Kernel_QueryActorById(b, a);
                }
                break;
            case RPN_OP_POST_PAIR_TO_ACTOR:
                if (c == 0) {
                    Kernel_PostPairByActorId(pObj->nActorId, b, a);
                } else {
                    Kernel_PostPairByActorId(c, b, a);
                }
                continue;
            case RPN_OP_POST_PAIR_TO_KEY:
                Kernel_PostPairByKey(c, b, a);
                continue;
            case RPN_OP_POST_PAIR_TO_GROUP:
                Kernel_PostPairByGroup(c, b, a);
                continue;
            case RPN_OP_SEND_COUNTER_MESSAGE:
                ObjCounter_SendMessageToActor(c, b, a);
                continue;
            case RPN_OP_SEND_COUNTER_GROUP_MESSAGE:
                ObjCounter_SendMessageToGroup(c, b, a);
                continue;
            case RPN_OP_KEEP1:
            case RPN_OP_KEEP2:
            case RPN_OP_KEEP3:
                break;
            default:
                continue;
            }
        }
        gRPNStack[nSize++] = a;
    } while ((s8)*pCode != RPN_OP_END);
    return gRPNStack[--nSize];
}
