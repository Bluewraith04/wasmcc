#ifndef _WASMCC_SETJMP_H
#define _WASMCC_SETJMP_H

#ifdef __cplusplus
extern "C" {
#endif

typedef int jmp_buf[4];

extern int __wasmcc_setjmp_unsupported(void);
extern void __wasmcc_longjmp_unsupported(void);

#define setjmp(env) ((void)(env), __wasmcc_setjmp_unsupported())
#define longjmp(env, val) ((void)(env), (void)(val), __wasmcc_longjmp_unsupported())


#ifdef __cplusplus
}
#endif
#endif /* _WASMCC_SETJMP_H */
