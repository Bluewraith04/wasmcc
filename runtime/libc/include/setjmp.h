#ifndef _WASMICC_SETJMP_H
#define _WASMICC_SETJMP_H

#ifdef __cplusplus
extern "C" {
#endif

typedef int jmp_buf[4];

extern int __wasmicc_setjmp_unsupported(void);
extern void __wasmicc_longjmp_unsupported(void);

#define setjmp(env) ((void)(env), __wasmicc_setjmp_unsupported())
#define longjmp(env, val) ((void)(env), (void)(val), __wasmicc_longjmp_unsupported())


#ifdef __cplusplus
}
#endif
#endif /* _WASMICC_SETJMP_H */
