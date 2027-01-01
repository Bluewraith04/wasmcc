#ifndef WASMCC_CPP_MANGLE_H
#define WASMCC_CPP_MANGLE_H

#include "cpp_types.h"
#include "source/arena.h"

/* Itanium C++ ABI mangling for a free or namespace-scoped function. */
const char *wasmcc_cx_mangle_func(
    wasmcc_arena *arena,
    const char *const *ns_parts,
    size_t ns_count,
    const char *name,
    const wasmcc_cx_type *func_type
);

/* Itanium C++ ABI mangling for a namespace-scoped variable. */
const char *wasmcc_cx_mangle_var(
    wasmcc_arena *arena,
    const char *const *ns_parts,
    size_t ns_count,
    const char *name
);

/* Itanium C++ ABI mangling for a class member function / ctor (1=C1) / dtor (2=D1). */
const char *wasmcc_cx_mangle_method(
    wasmcc_arena *arena,
    const char *const *ns_parts,
    size_t ns_count,
    int is_const,
    int ctor_kind,
    const char *name,
    const wasmcc_cx_type *func_type
);

typedef struct wasmcc_cx_mangle_targ {
    int kind; /* 0=type, 1=nontype, 2=tmpl, 3=start of a pack, 4=end of a pack */
    const wasmcc_cx_type *type;
    int64_t val;
    const wasmcc_cx_type *val_ty;
    const char *tmpl_name;
} wasmcc_cx_mangle_targ;

const char *wasmcc_cx_mangle_tmpl_name(
    wasmcc_arena *arena,
    const char *name,
    const wasmcc_cx_mangle_targ *targs,
    size_t targ_count
);

const char *wasmcc_cx_mangle_func_tmpl(
    wasmcc_arena *arena,
    const char *const *ns_parts,
    size_t ns_count,
    const char *name,
    const wasmcc_cx_type *func_type,
    const wasmcc_cx_mangle_targ *targs,
    size_t targ_count
);

const char *wasmcc_cx_mangle_method_tmpl(
    wasmcc_arena *arena,
    const char *const *ns_parts,
    size_t ns_count,
    int is_const,
    int ctor_kind,
    const char *name,
    const wasmcc_cx_type *func_type,
    const wasmcc_cx_mangle_targ *targs,
    size_t targ_count
);

/* The operator, such as "+", that a two-letter code in a linked name stands for; NULL when there is none. */
const char *wasmcc_cx_op_of_code(const char *code);

/* What the program calls the function or variable with this linked name; other names come back as they are. */
const char *wasmcc_cx_demangle(wasmcc_arena *arena, const char *name);

#endif /* WASMCC_CPP_MANGLE_H */
