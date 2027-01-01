#ifndef WASMCC_CPP_TYPES_H
#define WASMCC_CPP_TYPES_H

#include "c_type.h"
#include "source/arena.h"

#include <stddef.h>
#include <stdint.h>

typedef struct wasmcc_cx_type wasmcc_cx_type;
typedef struct wasmcc_cx_sym wasmcc_cx_sym;
typedef struct wasmcc_cx_expr wasmcc_cx_expr;
typedef struct wasmcc_cx_class_info wasmcc_cx_class_info;

typedef enum wasmcc_cx_access {
    WASMCC_CXACC_PUBLIC = 0,
    WASMCC_CXACC_PROTECTED,
    WASMCC_CXACC_PRIVATE
} wasmcc_cx_access;

typedef enum wasmcc_cx_member_kind {
    WASMCC_CXMEM_FIELD = 0,
    WASMCC_CXMEM_METHOD,
    WASMCC_CXMEM_CTOR,
    WASMCC_CXMEM_DTOR,
    WASMCC_CXMEM_STATIC_VAR,
    WASMCC_CXMEM_TYPEDEF,
    WASMCC_CXMEM_TEMPLATE
} wasmcc_cx_member_kind;

typedef struct wasmcc_cx_member {
    wasmcc_cx_member_kind kind;
    wasmcc_cx_access access;
    const char *name;
    const wasmcc_cx_type *type;
    wasmcc_cx_sym *sym;
    wasmcc_cx_expr *default_init;
    int is_const_method;
    int ref_qual; /* 0=none, 1=&, 2=&& */
    int is_conversion;
    int is_static;
    int is_explicit;
    int is_deleted;
    int is_defaulted;
    int is_virtual;
    int is_pure_virtual;
    int is_override;
    int is_final;
    int is_auto_ret;
    int is_decltype_auto;
    int vslot; /* -1 if non-virtual */
    const wasmcc_cx_type *owner_class;
    /* Deferred Pass 2 inline body tokens inside class definition */
    size_t body_start;
    size_t body_end;
    size_t init_start;
    size_t init_end;
    const char **param_names;
    size_t param_count;
    void *tmpl_def;
    const void *fn_decl; /* its declarator when a parameter pack needs naming */
    int is_defined;      /* a static data member whose definition was seen */
    int is_inherited;    /* a constructor named by a using-declaration */
    int is_mutable;
} wasmcc_cx_member;

struct wasmcc_cx_class_info {
    int is_class;
    int keeps_bodies; /* a specialisation may still replace the body of a member */
    int has_error;  /* an error inside this library class was shown at a use */
    int lacks_base; /* it has more base classes than the one that is kept, which was reported */
    int is_broken;  /* a member has an error, so uses of the class may seem wrong */
    int is_pending; /* made from a template whose body was not read for it yet */
    int is_matching; /* a specialisation is being chosen for it */
    int is_finished; /* all its members are known, so facts holds */
    uint64_t facts;  /* two bits for each cx_fact: known, and its value */
    const char **ns_parts;
    size_t ns_count;
    wasmcc_cx_member *members;
    size_t member_count;
    size_t member_cap;
    wasmcc_cx_sym *def_ctor_sym;
    wasmcc_cx_sym *copy_ctor_sym;
    wasmcc_cx_sym *move_ctor_sym;
    wasmcc_cx_sym *copy_assign_sym;
    wasmcc_cx_sym *move_assign_sym;
    wasmcc_cx_sym *dtor_sym;
    void *inherited_ctors; /* constructors taken over from the base class, in a list */
    int has_user_ctor;
    int has_user_dtor;
    int has_user_copy_ctor;
    int has_user_move_ctor;
    int has_user_copy_assign;
    int has_user_move_assign;
    const char **friend_funcs;
    size_t friend_func_count;
    const wasmcc_cx_type **friend_classes;
    size_t friend_class_count;
    wasmcc_cx_sym **friend_syms; /* friend functions declared here, found through their arguments */
    size_t friend_sym_count;
    void **friend_tmpls; /* friend class and function templates */
    size_t friend_tmpl_count;
    const wasmcc_cx_type *base_class;
    wasmcc_cx_access base_access;
    int has_dependent_base; /* the base clause uses a template parameter, so plain names are not looked up there */
    uint32_t base_offset;
    uint32_t base_data_size; /* the bytes of the base class that hold its members */
    int is_final;
    int is_abstract;
    int is_base; /* another class derives from it */
    int is_lambda;
    int is_captureless_lambda;
    int has_vtable;
    size_t vtable_size;
    wasmcc_cx_sym **vtable_entries;
    wasmcc_cx_member **vtable_members;
    wasmcc_cx_sym *vtable_sym;
    wasmcc_cx_type **unread; /* nested classes whose function bodies wait for the end of this class */
    size_t unread_count;
    void *scope;  /* the names declared in the class, for definitions outside it */
    void *def_ns; /* the namespace around it */
};

typedef enum wasmcc_cx_type_kind {
    WASMCC_CX_VOID = 0,
    WASMCC_CX_BOOL,
    WASMCC_CX_CHAR,
    WASMCC_CX_SCHAR,
    WASMCC_CX_UCHAR,
    WASMCC_CX_WCHAR,
    WASMCC_CX_CHAR16,
    WASMCC_CX_CHAR32,
    WASMCC_CX_SHORT,
    WASMCC_CX_USHORT,
    WASMCC_CX_INT,
    WASMCC_CX_UINT,
    WASMCC_CX_LONG,
    WASMCC_CX_ULONG,
    WASMCC_CX_LLONG,
    WASMCC_CX_ULLONG,
    WASMCC_CX_FLOAT,
    WASMCC_CX_DOUBLE,
    WASMCC_CX_LDOUBLE, /* 64 bits wide, but a type of its own */
    WASMCC_CX_NULLPTR,
    WASMCC_CX_PTR,
    WASMCC_CX_LREF,
    WASMCC_CX_RREF,
    WASMCC_CX_ARRAY,
    WASMCC_CX_STRUCT,
    WASMCC_CX_UNION,
    WASMCC_CX_ENUM,
    WASMCC_CX_FUNC,
    WASMCC_CX_MEMPTR,
    WASMCC_CX_TPARAM
} wasmcc_cx_type_kind;

typedef struct wasmcc_cx_targ_desc {
    int kind; /* 0=type, 1=nontype, 2=tmpl, 3=pack */
    const wasmcc_cx_type *type;
    int64_t val;
    const wasmcc_cx_type *val_ty;
    void *tmpl_def;
    const char *tmpl_name;
    int tparam_idx; /* >= 0 if dependent non-type or dependent template-template arg */
    int dependent;   /* non-type argument whose value uses template parameters */
    int is_pack_exp; /* pattern followed by "..." whose packs are still unknown */
    const struct wasmcc_cx_targ_desc *pack_elems;
    size_t pack_count;
} wasmcc_cx_targ_desc;

struct wasmcc_cx_type {
    wasmcc_cx_type_kind kind;
    int is_const;
    int is_volatile;
    const wasmcc_c_type *c_type;
    const wasmcc_cx_type *pointee;
    const wasmcc_cx_type *elem;
    uint32_t array_len;
    const char *tag;
    const char *mangled_tag;
    const wasmcc_cx_type *enum_underlying;
    const wasmcc_cx_type *enum_promoted; /* what it becomes in arithmetic, when that is not what its type becomes */
    int is_scoped_enum;
    int is_fixed_enum; /* the underlying type is written down, or the enum is scoped */
    const char **enum_names;
    int64_t *enum_vals;
    size_t enum_count;
    const char **ns_parts;
    size_t ns_count;
    const wasmcc_cx_type *ret;
    const wasmcc_cx_type **params;
    size_t param_count;
    int is_variadic;
    int is_complete;
    const wasmcc_cx_type **field_types;
    size_t field_count;
    const wasmcc_cx_type *unqual_self;
    const wasmcc_cx_type *owner_class; /* for WASMCC_CX_MEMPTR */
    wasmcc_cx_class_info *cls;
    int tparam_idx;           /* >= 0 for WASMCC_CX_TPARAM or dependent array len */
    int is_pack;              /* non-zero for variadic template pack placeholder */
    int array_len_tparam_idx; /* >= 0 for dependent array length T (&)[N] */
    void *tmpl_def;
    const wasmcc_cx_targ_desc *tmpl_args;
    size_t tmpl_arg_count;
};

const wasmcc_cx_type *wasmcc_cx_type_prim(wasmcc_cx_type_kind kind);
wasmcc_cx_type *wasmcc_cx_type_qual(
    wasmcc_arena *arena, const wasmcc_cx_type *ty, int is_const, int is_volatile);
wasmcc_cx_type *wasmcc_cx_type_const_fn(wasmcc_arena *arena, const wasmcc_cx_type *fty);
wasmcc_cx_type *wasmcc_cx_type_unqual(wasmcc_arena *arena, const wasmcc_cx_type *ty);
wasmcc_cx_type *wasmcc_cx_type_ptr(wasmcc_arena *arena, const wasmcc_cx_type *pointee);
wasmcc_cx_type *wasmcc_cx_type_lref(wasmcc_arena *arena, const wasmcc_cx_type *pointee);
wasmcc_cx_type *wasmcc_cx_type_rref(wasmcc_arena *arena, const wasmcc_cx_type *pointee);
int wasmcc_cx_type_is_ref(const wasmcc_cx_type *ty);
const wasmcc_cx_type *wasmcc_cx_type_strip_ref(const wasmcc_cx_type *ty);
wasmcc_cx_type *wasmcc_cx_type_array(wasmcc_arena *arena, const wasmcc_cx_type *elem, uint32_t len);
wasmcc_cx_type *wasmcc_cx_type_record(wasmcc_arena *arena, const char *tag, int is_union);
wasmcc_cx_type *wasmcc_cx_type_enum(
    wasmcc_arena *arena, const char *tag, const wasmcc_cx_type *underlying, int is_scoped);
wasmcc_cx_type *wasmcc_cx_type_func(
    wasmcc_arena *arena,
    const wasmcc_cx_type *ret,
    const wasmcc_cx_type **params,
    size_t param_count,
    int is_variadic
);
wasmcc_cx_type *wasmcc_cx_type_memptr(
    wasmcc_arena *arena,
    const wasmcc_cx_type *owner,
    const wasmcc_cx_type *pointee
);
wasmcc_cx_type *wasmcc_cx_type_tparam(
    wasmcc_arena *arena, int idx, const char *name);
wasmcc_cx_type *wasmcc_cx_type_array_tparam(
    wasmcc_arena *arena, const wasmcc_cx_type *elem, int len_tparam_idx);

void wasmcc_cx_type_layout_record(
    wasmcc_arena *arena,
    wasmcc_cx_type *ty,
    wasmcc_c_field *c_fields,
    const wasmcc_cx_type **field_cx_types,
    size_t count
);

/* Raises the alignment of a class that has a layout, and rounds its size up to match. */
void wasmcc_cx_type_raise_align(wasmcc_cx_type *ty, uint32_t align);

int wasmcc_cx_type_is_int(const wasmcc_cx_type *ty);
int wasmcc_cx_type_is_float(const wasmcc_cx_type *ty);
int wasmcc_cx_type_is_arith(const wasmcc_cx_type *ty);
int wasmcc_cx_type_is_scalar(const wasmcc_cx_type *ty);
int wasmcc_cx_type_is_signed(const wasmcc_cx_type *ty);
int wasmcc_cx_type_is_ptr(const wasmcc_cx_type *ty);
int wasmcc_cx_type_equal_unqual(const wasmcc_cx_type *a, const wasmcc_cx_type *b);
const wasmcc_cx_type *wasmcc_cx_type_promote(const wasmcc_cx_type *ty);
const wasmcc_cx_type *wasmcc_cx_type_usual_arith(
    wasmcc_arena *arena, const wasmcc_cx_type *a, const wasmcc_cx_type *b);
const wasmcc_cx_type *wasmcc_cx_type_decay(wasmcc_arena *arena, const wasmcc_cx_type *ty);
int wasmcc_cx_can_convert_ptr(
    const wasmcc_cx_type *dst, const wasmcc_cx_type *src, int src_is_null_const);
const wasmcc_cx_type *wasmcc_cx_find_field_type(const wasmcc_cx_type *ty, const char *name);
int wasmcc_cx_type_has_dtor(const wasmcc_cx_type *ty);
int wasmcc_cx_is_derived_from(
    const wasmcc_cx_type *derived,
    const wasmcc_cx_type *base,
    uint32_t *out_offset,
    wasmcc_cx_access *out_access
);
wasmcc_cx_access wasmcc_cx_combine_access(
    wasmcc_cx_access base_inherit,
    wasmcc_cx_access mem_acc
);

#endif /* WASMCC_CPP_TYPES_H */
