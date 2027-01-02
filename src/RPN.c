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

// A script's opcodes. From RPN_OP_NOT on one takes a, the top value, off the stack, from
// RPN_OP_SET_VAR on also b, the one below it, and from RPN_OP_POST_PAIR_TO_ACTOR on also c, below b.
// One said to push a value puts it on the stack; one that jumps adds the next byte to its place.
typedef enum RPNOpcode {
    RPN_OP_END = 0,                     // the script ends
    RPN_OP_PUSH_NEGATIVE = 1,           // push -1 - the next byte
    RPN_OP_PUSH_BYTE = 2,               // push 0x80 + the next byte
    RPN_OP_PUSH_SHORT = 3,              // push the next two bytes, signed
    RPN_OP_PUSH_LONG = 4,               // push the next four bytes
    RPN_OP_PUSH_ARGUMENT = 5,           // push the script's argument
    RPN_OP_JUMP = 8,                    // jump
    RPN_OP_NOT = 9,                     // push whether a is 0
    RPN_OP_KEEP1 = 10,                  // push a back
    RPN_OP_RANDOM = 11,                 // a below 0: push a random number from 0 to -a - 1; else push
                                        // entry a (modulo the size) of gpRPNLookupTable
    RPN_OP_KEEP2 = 14,                  // } push a back
    RPN_OP_KEEP3 = 15,                  // }
    RPN_OP_GET_VAR = 16,                // push variable a
    RPN_OP_GET_POINTED = 17,            // push what pointer a points at
    RPN_OP_GET_VAR_TIMES5 = 18,
    RPN_OP_GET_EXTRA_VAR = 19,
    RPN_OP_JUMP_IF_ZERO = 20,           // jump if a is 0
    RPN_OP_INCREMENT_VAR = 21,          // } add 1 to variable a (or to the pointer itself); push a
    RPN_OP_INCREMENT_POINTER = 22,      // }
    RPN_OP_INCREMENT_VAR_TIMES5 = 23,   // }
    RPN_OP_INCREMENT_EXTRA_VAR = 24,    // }
    RPN_OP_DECREMENT_VAR = 25,          // } take 1 from it; push a
    RPN_OP_DECREMENT_POINTER = 26,      // }
    RPN_OP_DECREMENT_VAR_TIMES5 = 27,   // }
    RPN_OP_DECREMENT_EXTRA_VAR = 28,    // }
    RPN_OP_SET_VAR = 29,                // } set variable a (or what pointer a points at) to b
    RPN_OP_SET_POINTED = 30,            // }
    RPN_OP_SET_VAR_TIMES5 = 31,         // }
    RPN_OP_SET_EXTRA_VAR = 32,          // }
    RPN_OP_EQUAL = 33,                  // } push whether b compares so with a
    RPN_OP_NOT_EQUAL = 34,              // }
    RPN_OP_GREATER = 35,                // }
    RPN_OP_GREATER_EQUAL = 36,          // }
    RPN_OP_LESS = 37,                   // }
    RPN_OP_LESS_EQUAL = 38,             // }
    RPN_OP_ADD = 39,                    // push b + a
    RPN_OP_SUBTRACT = 40,               // push b - a
    RPN_OP_MULTIPLY = 41,               // push b * a
    RPN_OP_DIVIDE = 42,                 // push b / a
    RPN_OP_MODULO = 43,                 // push b % a, or b & -a for an a of 0 or less
    RPN_OP_AND = 44,                    // push whether both are not 0
    RPN_OP_OR = 45,                     // push whether either is not 0
    RPN_OP_RETURN_IF_ZERO = 46,         // b is 0: end the script with the answer a
    RPN_OP_GET_OBJECT_VALUE = 47,       // push value a (DynObjValue) of the script's own object when b is
                                        // 0, of the first object made from actor b when it is above 0
    RPN_OP_ADD_TO_VAR = 48,             // } add b to variable a (or to the pointer itself); push a
    RPN_OP_ADD_TO_POINTER = 49,         // }
    RPN_OP_ADD_TO_VAR_TIMES5 = 50,      // }
    RPN_OP_ADD_TO_EXTRA_VAR = 51,       // }
    RPN_OP_SUBTRACT_FROM_VAR = 52,      // } take b from it; push a
    RPN_OP_SUBTRACT_FROM_POINTER = 53,  // }
    RPN_OP_SUBTRACT_FROM_VAR_TIMES5 = 54,   // }
    RPN_OP_SUBTRACT_FROM_EXTRA_VAR = 55,    // }
    RPN_OP_POST_PAIR_TO_ACTOR = 56,     // } post the pair b, a to the objects made from actor c (0: the
    RPN_OP_POST_PAIR_TO_GROUP = 57,     // } script's own object's actor), of group c, with key c
    RPN_OP_POST_PAIR_TO_KEY = 58,       // }
    RPN_OP_SEND_COUNTER_MESSAGE = 60,       // } send message b with value a to the counter for actor c,
    RPN_OP_SEND_COUNTER_GROUP_MESSAGE = 61, // } or to group c's counters
    RPN_OP_PUSH_LOW_BITS = 0x80         // a bit: push the opcode's other seven bits
} RPNOpcode;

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
