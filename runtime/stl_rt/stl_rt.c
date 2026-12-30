/* The C++ exit list, and the global allocation functions under their linked names, which a program may replace. */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#define REPLACEABLE __attribute__((weak))

typedef void (*new_handler)(void);

static new_handler current_handler;
static int null_on_failure; /* set while a nothrow form calls the plain form */

#ifdef __wasm__
#ifdef __WASMICC__
#include <wasmicc.h>
WASMICC_IMPORT("env", "wasmicc_write_fd")
#else
__attribute__((import_module("env"), import_name("wasmicc_write_fd")))
#endif
int32_t wasmicc_write_fd(int32_t fd, const uint8_t *buf, uint32_t len);

static void out_of_memory(void)
{
    static const char msg[] = "operator new: out of memory\n";
    (void)wasmicc_write_fd(2, (const uint8_t *)msg, (uint32_t)(sizeof(msg) - 1u));
    __builtin_trap();
}
#else
static void out_of_memory(void)
{
    abort();
}
#endif

typedef void (*exit_function)(void);

static exit_function *exit_list;
static size_t exit_count, exit_capacity;
static int exit_list_waits; /* set while the C library is to call run_exit_list */

static void run_exit_list(void)
{
    while (exit_count > 0u) {
        exit_count--;
        exit_list[exit_count]();
    }
    exit_list_waits = 0;
}

/* The atexit of C++ programs, which also destroys their static objects: the last one first, with no limit. */
int __wasmicc_atexit(exit_function fn)
{
    if (fn == NULL) return -1;
    if (exit_count == exit_capacity) {
        size_t capacity = exit_capacity == 0u ? 32u : exit_capacity * 2u;
        exit_function *list = (exit_function *)realloc(exit_list, capacity * sizeof(exit_function));
        if (list == NULL) return -1;
        exit_list = list;
        exit_capacity = capacity;
    }
    if (!exit_list_waits) {
        if (atexit(run_exit_list) != 0) return -1;
        exit_list_waits = 1;
    }
    exit_list[exit_count++] = fn;
    return 0;
}

new_handler _ZSt15set_new_handlerPFvvE(new_handler handler)
{
    new_handler old = current_handler;
    current_handler = handler;
    return old;
}

new_handler _ZSt15get_new_handlerv(void)
{
    return current_handler;
}

/* Gets memory with room for the block's own address in front when align is not 0; NULL when there is none. */
static void *try_allocate(size_t size, size_t align)
{
    char *raw;
    uintptr_t at;
    if (size > (size_t)PTRDIFF_MAX || align > (size_t)PTRDIFF_MAX - size) return NULL;
    if (align == 0u) return malloc(size);
    if (align < 16u) align = 16u;
    raw = (char *)malloc(size + align);
    if (raw == NULL) return NULL;
    at = ((uintptr_t)raw + align) & ~(uintptr_t)(align - 1u);
    ((void **)at)[-1] = raw;
    return (void *)at;
}

/* Calls the new-handler until there is memory; without a handler it gives NULL or stops the program. */
static void *allocate(size_t size, size_t align)
{
    int give_null = null_on_failure;
    void *p;
    null_on_failure = 0;
    while ((p = try_allocate(size, align)) == NULL) {
        if (current_handler == NULL) {
            if (give_null) return NULL;
            out_of_memory();
        }
        current_handler();
    }
    return p;
}

REPLACEABLE void *_Znwm(size_t size)
{
    return allocate(size, 0u);
}

REPLACEABLE void *_Znam(size_t size)
{
    return _Znwm(size);
}

REPLACEABLE void *_ZnwmRKSt9nothrow_t(size_t size, const void *tag)
{
    void *p;
    (void)tag;
    null_on_failure = 1;
    p = _Znwm(size);
    null_on_failure = 0;
    return p;
}

REPLACEABLE void *_ZnamRKSt9nothrow_t(size_t size, const void *tag)
{
    void *p;
    (void)tag;
    null_on_failure = 1;
    p = _Znam(size);
    null_on_failure = 0;
    return p;
}

REPLACEABLE void *_ZnwmSt11align_val_t(size_t size, size_t align)
{
    return allocate(size, align);
}

REPLACEABLE void *_ZnamSt11align_val_t(size_t size, size_t align)
{
    return _ZnwmSt11align_val_t(size, align);
}

REPLACEABLE void *_ZnwmSt11align_val_tRKSt9nothrow_t(size_t size, size_t align, const void *tag)
{
    void *p;
    (void)tag;
    null_on_failure = 1;
    p = _ZnwmSt11align_val_t(size, align);
    null_on_failure = 0;
    return p;
}

REPLACEABLE void *_ZnamSt11align_val_tRKSt9nothrow_t(size_t size, size_t align, const void *tag)
{
    void *p;
    (void)tag;
    null_on_failure = 1;
    p = _ZnamSt11align_val_t(size, align);
    null_on_failure = 0;
    return p;
}

REPLACEABLE void _ZdlPv(void *ptr)
{
    free(ptr);
}

REPLACEABLE void _ZdaPv(void *ptr)
{
    _ZdlPv(ptr);
}

REPLACEABLE void _ZdlPvm(void *ptr, size_t size)
{
    (void)size;
    _ZdlPv(ptr);
}

REPLACEABLE void _ZdaPvm(void *ptr, size_t size)
{
    (void)size;
    _ZdaPv(ptr);
}

REPLACEABLE void _ZdlPvRKSt9nothrow_t(void *ptr, const void *tag)
{
    (void)tag;
    _ZdlPv(ptr);
}

REPLACEABLE void _ZdaPvRKSt9nothrow_t(void *ptr, const void *tag)
{
    (void)tag;
    _ZdaPv(ptr);
}

REPLACEABLE void _ZdlPvSt11align_val_t(void *ptr, size_t align)
{
    (void)align;
    if (ptr != NULL) free(((void **)ptr)[-1]);
}

REPLACEABLE void _ZdaPvSt11align_val_t(void *ptr, size_t align)
{
    _ZdlPvSt11align_val_t(ptr, align);
}

REPLACEABLE void _ZdlPvmSt11align_val_t(void *ptr, size_t size, size_t align)
{
    (void)size;
    _ZdlPvSt11align_val_t(ptr, align);
}

REPLACEABLE void _ZdaPvmSt11align_val_t(void *ptr, size_t size, size_t align)
{
    (void)size;
    _ZdaPvSt11align_val_t(ptr, align);
}

REPLACEABLE void _ZdlPvSt11align_val_tRKSt9nothrow_t(void *ptr, size_t align, const void *tag)
{
    (void)tag;
    _ZdlPvSt11align_val_t(ptr, align);
}

REPLACEABLE void _ZdaPvSt11align_val_tRKSt9nothrow_t(void *ptr, size_t align, const void *tag)
{
    (void)tag;
    _ZdaPvSt11align_val_t(ptr, align);
}
