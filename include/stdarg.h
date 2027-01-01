// stdarg.h: variable argument lists for game code. A va_list records where a function's arguments
// were saved and which one is read next; va_arg steps through them with __va_arg.

#ifndef _STDARG_H_
#define _STDARG_H_

#if defined(__MWERKS__) || (defined(__GNUC__) && __GNUC__ < 3)
typedef struct {
    char gpr;                   // 0x00  next integer register to read
    char fpr;                   // 0x01  next float register to read
    char reserved[2];           // 0x02
    char* input_arg_area;       // 0x04  the caller's stack arguments
    char* reg_save_area;        // 0x08  where the arguments passed in registers were saved
} __va_list[1];
typedef __va_list va_list;
#endif

#ifdef __MWERKS__
void* __va_arg(va_list v_list, unsigned char type);

#define va_start(ap, fmt) ((void)fmt, __builtin_va_info(&ap))
#define va_arg(ap, t)     (*((t*)__va_arg(ap, _var_arg_typeof(t))))
#define va_end(ap)        (void)0
#elif !defined(__GNUC__) || __GNUC__ >= 3
typedef __builtin_va_list va_list;
#define va_start(ap, fmt) __builtin_va_start(ap, fmt)
#define va_arg(ap, t)     __builtin_va_arg(ap, t)
#define va_end(ap)        __builtin_va_end(ap)
#endif

#endif
