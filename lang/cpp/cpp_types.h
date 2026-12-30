#ifndef WASMICC_CPP_TYPES_H
#define WASMICC_CPP_TYPES_H

#include "c_type.h"
#include "source/arena.h"

#include <stddef.h>
#include <stdint.h>

typedef struct wasmicc_cx_type wasmicc_cx_type;
typedef struct wasmicc_cx_sym wasmicc_cx_sym;
typedef struct wasmicc_cx_expr wasmicc_cx_expr;
typedef struct wasmicc_cx_class_info wasmicc_cx_class_info;

typedef enum wasmicc_cx_access {
    WASMICC_CXACC_PUBLIC = 0,
    WASMICC_CXACC_PROTECTED,
    WASMICC_CXACC_PRIVATE
} wasmicc_cx_access;

typedef enum wasmicc_cx_member_kind {
    WASMICC_CXMEM_FIELD = 0,
    WASMICC_CXMEM_METHOD,
    WASMICC_CXMEM_CTOR,
    WASMICC_CXMEM_DTOR,
    WASMICC_CXMEM_STATIC_VAR,
    WASMICC_CXMEM_TYPEDEF,
    WASMICC_CXMEM_TEMPLATE
} wasmicc_cx_member_kind;

typedef struct wasmicc_cx_member {
    wasmicc_cx_member_kind kind;
    wasmicc_cx_access access;
    const char *name;
    const wasmicc_cx_type *type;
    wasmicc_cx_sym *sym;
    wasmicc_cx_expr *default_init;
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
    const wasmicc_cx_type *owner_class;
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
} wasmicc_cx_member;

struct wasmicc_cx_class_info {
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
    wasmicc_cx_member *members;
    size_t member_count;
    size_t member_cap;
    wasmicc_cx_sym *def_ctor_sym;
    wasmicc_cx_sym *copy_ctor_sym;
    wasmicc_cx_sym *move_ctor_sym;
    wasmicc_cx_sym *copy_assign_sym;
    wasmicc_cx_sym *move_assign_sym;
    wasmicc_cx_sym *dtor_sym;
    void *inherited_ctors; /* constructors taken over from the base class, in a list */
    int has_user_ctor;
    int has_user_dtor;
    int has_user_copy_ctor;
    int has_user_move_ctor;
    int has_user_copy_assign;
    int has_user_move_assign;
    const char **friend_funcs;
    size_t friend_func_count;
    const wasmicc_cx_type **friend_classes;
    size_t friend_class_count;
    wasmicc_cx_sym **friend_syms; /* friend functions declared here, found through their arguments */
    size_t friend_sym_count;
    void **friend_tmpls; /* friend class and function templates */
    size_t friend_tmpl_count;
    const wasmicc_cx_type *base_class;
    wasmicc_cx_access base_access;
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
    wasmicc_cx_sym **vtable_entries;
    wasmicc_cx_member **vtable_members;
    wasmicc_cx_sym *vtable_sym;
    wasmicc_cx_type **unread; /* nested classes whose function bodies wait for the end of this class */
    size_t unread_count;
    void *scope;  /* the names declared in the class, for definitions outside it */
    void *def_ns; /* the namespace around it */
};

typedef enum wasmicc_cx_type_kind {
    WASMICC_CX_VOID = 0,
    WASMICC_CX_BOOL,
    WASMICC_CX_CHAR,
    WASMICC_CX_SCHAR,
    WASMICC_CX_UCHAR,
    WASMICC_CX_WCHAR,
    WASMICC_CX_CHAR16,
    WASMICC_CX_CHAR32,
    WASMICC_CX_SHORT,
    WASMICC_CX_USHORT,
    WASMICC_CX_INT,
    WASMICC_CX_UINT,
    WASMICC_CX_LONG,
    WASMICC_CX_ULONG,
    WASMICC_CX_LLONG,
    WASMICC_CX_ULLONG,
    WASMICC_CX_FLOAT,
    WASMICC_CX_DOUBLE,
    WASMICC_CX_LDOUBLE, /* 64 bits wide, but a type of its own */
    WASMICC_CX_NULLPTR,
    WASMICC_CX_PTR,
    WASMICC_CX_LREF,
    WASMICC_CX_RREF,
    WASMICC_CX_ARRAY,
    WASMICC_CX_STRUCT,
    WASMICC_CX_UNION,
    WASMICC_CX_ENUM,
    WASMICC_CX_FUNC,
    WASMICC_CX_MEMPTR,
    WASMICC_CX_TPARAM
} wasmicc_cx_type_kind;

typedef struct wasmicc_cx_targ_desc {
    int kind; /* 0=type, 1=nontype, 2=tmpl, 3=pack */
    const wasmicc_cx_type *type;
    int64_t val;
    const wasmicc_cx_type *val_ty;
    void *tmpl_def;
    const char *tmpl_name;
    int tparam_idx; /* >= 0 if dependent non-type or dependent template-template arg */
    int dependent;   /* non-type argument whose value uses template parameters */
    int is_pack_exp; /* pattern followed by "..." whose packs are still unknown */
    const struct wasmicc_cx_targ_desc *pack_elems;
    size_t pack_count;
} wasmicc_cx_targ_desc;

struct wasmicc_cx_type {
    wasmicc_cx_type_kind kind;
    int is_const;
    int is_volatile;
    const wasmicc_c_type *c_type;
    const wasmicc_cx_type *pointee;
    const wasmicc_cx_type *elem;
    uint32_t array_len;
    const char *tag;
    const char *mangled_tag;
    const wasmicc_cx_type *enum_underlying;
    const wasmicc_cx_type *enum_promoted; /* what it becomes in arithmetic, when that is not what its type becomes */
    int is_scoped_enum;
    int is_fixed_enum; /* the underlying type is written down, or the enum is scoped */
    const char **enum_names;
    int64_t *enum_vals;
    size_t enum_count;
    const char **ns_parts;
    size_t ns_count;
    const wasmicc_cx_type *ret;
    const wasmicc_cx_type **params;
    size_t param_count;
    int is_variadic;
    int is_complete;
    const wasmicc_cx_type **field_types;
    size_t field_count;
    const wasmicc_cx_type *unqual_self;
    const wasmicc_cx_type *owner_class; /* for WASMICC_CX_MEMPTR */
    wasmicc_cx_class_info *cls;
    int tparam_idx;           /* >= 0 for WASMICC_CX_TPARAM or dependent array len */
    int is_pack;              /* non-zero for variadic template pack placeholder */
    int array_len_tparam_idx; /* >= 0 for dependent array length T (&)[N] */
    void *tmpl_def;
    const wasmicc_cx_targ_desc *tmpl_args;
    size_t tmpl_arg_count;
};

const wasmicc_cx_type *wasmicc_cx_type_prim(wasmicc_cx_type_kind kind);
wasmicc_cx_type *wasmicc_cx_type_qual(
    wasmicc_arena *arena, const wasmicc_cx_type *ty, int is_const, int is_volatile);
wasmicc_cx_type *wasmicc_cx_type_const_fn(wasmicc_arena *arena, const wasmicc_cx_type *fty);
wasmicc_cx_type *wasmicc_cx_type_unqual(wasmicc_arena *arena, const wasmicc_cx_type *ty);
wasmicc_cx_type *wasmicc_cx_type_ptr(wasmicc_arena *arena, const wasmicc_cx_type *pointee);
wasmicc_cx_type *wasmicc_cx_type_lref(wasmicc_arena *arena, const wasmicc_cx_type *pointee);
wasmicc_cx_type *wasmicc_cx_type_rref(wasmicc_arena *arena, const wasmicc_cx_type *pointee);
int wasmicc_cx_type_is_ref(const wasmicc_cx_type *ty);
const wasmicc_cx_type *wasmicc_cx_type_strip_ref(const wasmicc_cx_type *ty);
wasmicc_cx_type *wasmicc_cx_type_array(wasmicc_arena *arena, const wasmicc_cx_type *elem, uint32_t len);
wasmicc_cx_type *wasmicc_cx_type_record(wasmicc_arena *arena, const char *tag, int is_union);
wasmicc_cx_type *wasmicc_cx_type_enum(
    wasmicc_arena *arena, const char *tag, const wasmicc_cx_type *underlying, int is_scoped);
wasmicc_cx_type *wasmicc_cx_type_func(
    wasmicc_arena *arena,
    const wasmicc_cx_type *ret,
    const wasmicc_cx_type **params,
    size_t param_count,
    int is_variadic
);
wasmicc_cx_type *wasmicc_cx_type_memptr(
    wasmicc_arena *arena,
    const wasmicc_cx_type *owner,
    const wasmicc_cx_type *pointee
);
wasmicc_cx_type *wasmicc_cx_type_tparam(
    wasmicc_arena *arena, int idx, const char *name);
wasmicc_cx_type *wasmicc_cx_type_array_tparam(
    wasmicc_arena *arena, const wasmicc_cx_type *elem, int len_tparam_idx);

void wasmicc_cx_type_layout_record(
    wasmicc_arena *arena,
    wasmicc_cx_type *ty,
    wasmicc_c_field *c_fields,
    const wasmicc_cx_type **field_cx_types,
    size_t count
);

/* Raises the alignment of a class that has a layout, and rounds its size up to match. */
void wasmicc_cx_type_raise_align(wasmicc_cx_type *ty, uint32_t align);

int wasmicc_cx_type_is_int(const wasmicc_cx_type *ty);
int wasmicc_cx_type_is_float(const wasmicc_cx_type *ty);
int wasmicc_cx_type_is_arith(const wasmicc_cx_type *ty);
int wasmicc_cx_type_is_scalar(const wasmicc_cx_type *ty);
int wasmicc_cx_type_is_signed(const wasmicc_cx_type *ty);
int wasmicc_cx_type_is_ptr(const wasmicc_cx_type *ty);
int wasmicc_cx_type_equal_unqual(const wasmicc_cx_type *a, const wasmicc_cx_type *b);
const wasmicc_cx_type *wasmicc_cx_type_promote(const wasmicc_cx_type *ty);
const wasmicc_cx_type *wasmicc_cx_type_usual_arith(
    wasmicc_arena *arena, const wasmicc_cx_type *a, const wasmicc_cx_type *b);
const wasmicc_cx_type *wasmicc_cx_type_decay(wasmicc_arena *arena, const wasmicc_cx_type *ty);
int wasmicc_cx_can_convert_ptr(
    const wasmicc_cx_type *dst, const wasmicc_cx_type *src, int src_is_null_const);
const wasmicc_cx_type *wasmicc_cx_find_field_type(const wasmicc_cx_type *ty, const char *name);
int wasmicc_cx_type_has_dtor(const wasmicc_cx_type *ty);
int wasmicc_cx_is_derived_from(
    const wasmicc_cx_type *derived,
    const wasmicc_cx_type *base,
    uint32_t *out_offset,
    wasmicc_cx_access *out_access
);
wasmicc_cx_access wasmicc_cx_combine_access(
    wasmicc_cx_access base_inherit,
    wasmicc_cx_access mem_acc
);

#endif /* WASMICC_CPP_TYPES_H */
