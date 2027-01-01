#include "cpp_types.h"

#include <string.h>

static wasmcc_cx_type g_cx_prims[WASMCC_CX_NULLPTR + 1];
static wasmcc_c_type g_nullptr_c_type;
static int g_cx_prims_init = 0;

static wasmcc_c_type_kind cx_kind_to_c_prim(wasmcc_cx_type_kind k)
{
    switch (k) {
    case WASMCC_CX_VOID:   return WASMCC_CTYPE_VOID;
    case WASMCC_CX_BOOL:   return WASMCC_CTYPE_BOOL;
    case WASMCC_CX_CHAR:   return WASMCC_CTYPE_CHAR;
    case WASMCC_CX_SCHAR:  return WASMCC_CTYPE_CHAR;
    case WASMCC_CX_UCHAR:  return WASMCC_CTYPE_UCHAR;
    case WASMCC_CX_WCHAR:  return WASMCC_CTYPE_INT;
    case WASMCC_CX_CHAR16: return WASMCC_CTYPE_USHORT;
    case WASMCC_CX_CHAR32: return WASMCC_CTYPE_UINT;
    case WASMCC_CX_SHORT:  return WASMCC_CTYPE_SHORT;
    case WASMCC_CX_USHORT: return WASMCC_CTYPE_USHORT;
    case WASMCC_CX_INT:    return WASMCC_CTYPE_INT;
    case WASMCC_CX_UINT:   return WASMCC_CTYPE_UINT;
    case WASMCC_CX_LONG:   return WASMCC_CTYPE_LONG;
    case WASMCC_CX_ULONG:  return WASMCC_CTYPE_ULONG;
    case WASMCC_CX_LLONG:  return WASMCC_CTYPE_LLONG;
    case WASMCC_CX_ULLONG: return WASMCC_CTYPE_ULLONG;
    case WASMCC_CX_FLOAT:  return WASMCC_CTYPE_FLOAT;
    case WASMCC_CX_DOUBLE: return WASMCC_CTYPE_DOUBLE;
    case WASMCC_CX_LDOUBLE: return WASMCC_CTYPE_DOUBLE;
    default:                return WASMCC_CTYPE_INT;
    }
}

static void init_cx_prims(void)
{
    int i;
    if (g_cx_prims_init) return;
    memset(&g_nullptr_c_type, 0, sizeof(g_nullptr_c_type));
    g_nullptr_c_type.kind = WASMCC_CTYPE_PTR;
    g_nullptr_c_type.size = 4u;
    g_nullptr_c_type.align = 4u;
    g_nullptr_c_type.pointee = wasmcc_c_type_prim(WASMCC_CTYPE_VOID);
    g_nullptr_c_type.is_complete = 1;
    for (i = 0; i <= (int)WASMCC_CX_NULLPTR; ++i) {
        memset(&g_cx_prims[i], 0, sizeof(g_cx_prims[i]));
        g_cx_prims[i].kind = (wasmcc_cx_type_kind)i;
        if (i == (int)WASMCC_CX_SCHAR) {
            g_cx_prims[i].c_type = wasmcc_c_type_schar();
        } else if (i == (int)WASMCC_CX_NULLPTR) {
            g_cx_prims[i].c_type = &g_nullptr_c_type;
        } else {
            g_cx_prims[i].c_type = wasmcc_c_type_prim(cx_kind_to_c_prim((wasmcc_cx_type_kind)i));
        }
        g_cx_prims[i].is_complete = (i != (int)WASMCC_CX_VOID);
        g_cx_prims[i].tparam_idx = -1;
        g_cx_prims[i].array_len_tparam_idx = -1;
    }
    g_cx_prims_init = 1;
}

const wasmcc_cx_type *wasmcc_cx_type_prim(wasmcc_cx_type_kind kind)
{
    init_cx_prims();
    if ((int)kind >= 0 && (int)kind <= (int)WASMCC_CX_NULLPTR) {
        return &g_cx_prims[(int)kind];
    }
    return &g_cx_prims[WASMCC_CX_INT];
}

wasmcc_cx_type *wasmcc_cx_type_qual(
    wasmcc_arena *arena, const wasmcc_cx_type *ty, int is_const, int is_volatile)
{
    wasmcc_cx_type *copy;
    if (ty == NULL) ty = wasmcc_cx_type_prim(WASMCC_CX_INT);
    copy = (wasmcc_cx_type *)wasmcc_arena_alloc(arena, sizeof(wasmcc_cx_type));
    if (copy == NULL) return NULL;
    *copy = *ty;
    if (ty->kind == WASMCC_CX_ARRAY) { /* a const array is an array of const elements */
        copy->elem = wasmcc_cx_type_qual(arena, ty->elem, is_const, is_volatile);
        return copy;
    }
    copy->unqual_self = ty->unqual_self != NULL ? ty->unqual_self : ty;
    if (ty->kind == WASMCC_CX_FUNC || wasmcc_cx_type_is_ref(ty)) return copy; /* these are never const */
    if (is_const) copy->is_const = 1;
    if (is_volatile) copy->is_volatile = 1;
    return copy;
}

/* The type of a const member function; only a member pointer or a declaration has it. */
wasmcc_cx_type *wasmcc_cx_type_const_fn(wasmcc_arena *arena, const wasmcc_cx_type *fty)
{
    wasmcc_cx_type *copy = wasmcc_cx_type_qual(arena, fty, 0, 0);
    if (copy != NULL) copy->is_const = 1;
    return copy;
}

wasmcc_cx_type *wasmcc_cx_type_unqual(wasmcc_arena *arena, const wasmcc_cx_type *ty)
{
    wasmcc_cx_type *copy;
    if (ty == NULL) return NULL;
    copy = (wasmcc_cx_type *)wasmcc_arena_alloc(arena, sizeof(wasmcc_cx_type));
    if (copy == NULL) return NULL;
    *copy = *ty;
    copy->unqual_self = ty->unqual_self != NULL ? ty->unqual_self : ty;
    copy->is_const = 0;
    copy->is_volatile = 0;
    return copy;
}

wasmcc_cx_type *wasmcc_cx_type_ptr(wasmcc_arena *arena, const wasmcc_cx_type *pointee)
{
    wasmcc_cx_type *t = (wasmcc_cx_type *)wasmcc_arena_calloc(arena, 1u, sizeof(wasmcc_cx_type));
    const wasmcc_c_type *pc;
    if (t == NULL) return NULL;
    if (pointee == NULL) pointee = wasmcc_cx_type_prim(WASMCC_CX_VOID);
    pc = wasmcc_c_type_ptr(arena, pointee->c_type);
    if (pc != NULL && pointee->is_const) {
        wasmcc_c_type *mut_pc = (wasmcc_c_type *)pc;
        mut_pc->pointee_const = 1;
    }
    t->kind = WASMCC_CX_PTR;
    t->pointee = pointee;
    t->c_type = pc;
    t->is_complete = 1;
    t->tparam_idx = -1;
    t->array_len_tparam_idx = -1;
    return t;
}

wasmcc_cx_type *wasmcc_cx_type_lref(wasmcc_arena *arena, const wasmcc_cx_type *pointee)
{
    wasmcc_cx_type *t = (wasmcc_cx_type *)wasmcc_arena_calloc(arena, 1u, sizeof(wasmcc_cx_type));
    const wasmcc_c_type *pc;
    if (t == NULL) return NULL;
    if (pointee == NULL) pointee = wasmcc_cx_type_prim(WASMCC_CX_INT);
    if (pointee->kind == WASMCC_CX_LREF) return (wasmcc_cx_type *)pointee;
    if (pointee->kind == WASMCC_CX_RREF) return wasmcc_cx_type_lref(arena, pointee->pointee);
    pc = wasmcc_c_type_ptr(arena, pointee->c_type);
    if (pc != NULL && pointee->is_const) {
        wasmcc_c_type *mut_pc = (wasmcc_c_type *)pc;
        mut_pc->pointee_const = 1;
    }
    t->kind = WASMCC_CX_LREF;
    t->pointee = pointee;
    t->c_type = pc;
    t->is_complete = 1;
    t->tparam_idx = -1;
    t->array_len_tparam_idx = -1;
    return t;
}

wasmcc_cx_type *wasmcc_cx_type_rref(wasmcc_arena *arena, const wasmcc_cx_type *pointee)
{
    wasmcc_cx_type *t = (wasmcc_cx_type *)wasmcc_arena_calloc(arena, 1u, sizeof(wasmcc_cx_type));
    const wasmcc_c_type *pc;
    if (t == NULL) return NULL;
    if (pointee == NULL) pointee = wasmcc_cx_type_prim(WASMCC_CX_INT);
    if (pointee->kind == WASMCC_CX_LREF || pointee->kind == WASMCC_CX_RREF) {
        return (wasmcc_cx_type *)pointee;
    }
    pc = wasmcc_c_type_ptr(arena, pointee->c_type);
    if (pc != NULL && pointee->is_const) {
        wasmcc_c_type *mut_pc = (wasmcc_c_type *)pc;
        mut_pc->pointee_const = 1;
    }
    t->kind = WASMCC_CX_RREF;
    t->pointee = pointee;
    t->c_type = pc;
    t->is_complete = 1;
    t->tparam_idx = -1;
    t->array_len_tparam_idx = -1;
    return t;
}

int wasmcc_cx_type_is_ref(const wasmcc_cx_type *ty)
{
    return ty != NULL && (ty->kind == WASMCC_CX_LREF || ty->kind == WASMCC_CX_RREF);
}

const wasmcc_cx_type *wasmcc_cx_type_strip_ref(const wasmcc_cx_type *ty)
{
    if (ty != NULL && (ty->kind == WASMCC_CX_LREF || ty->kind == WASMCC_CX_RREF)) {
        return ty->pointee;
    }
    return ty;
}

wasmcc_cx_type *wasmcc_cx_type_array(wasmcc_arena *arena, const wasmcc_cx_type *elem, uint32_t len)
{
    wasmcc_cx_type *t = (wasmcc_cx_type *)wasmcc_arena_calloc(arena, 1u, sizeof(wasmcc_cx_type));
    if (t == NULL) return NULL;
    if (elem == NULL) elem = wasmcc_cx_type_prim(WASMCC_CX_INT);
    t->kind = WASMCC_CX_ARRAY;
    t->elem = elem;
    t->array_len = len;
    t->c_type = wasmcc_c_type_array(arena, elem->c_type, len);
    t->is_complete = (len > 0u && elem->is_complete);
    t->tparam_idx = -1;
    t->array_len_tparam_idx = -1;
    return t;
}

wasmcc_cx_type *wasmcc_cx_type_array_tparam(
    wasmcc_arena *arena, const wasmcc_cx_type *elem, int len_tparam_idx)
{
    wasmcc_cx_type *t = wasmcc_cx_type_array(arena, elem, 0u);
    if (t != NULL) t->array_len_tparam_idx = len_tparam_idx;
    return t;
}

wasmcc_cx_type *wasmcc_cx_type_tparam(
    wasmcc_arena *arena, int idx, const char *name)
{
    wasmcc_cx_type *t = (wasmcc_cx_type *)wasmcc_arena_calloc(arena, 1u, sizeof(wasmcc_cx_type));
    if (t == NULL) return NULL;
    t->kind = WASMCC_CX_TPARAM;
    t->tag = name;
    t->tparam_idx = idx;
    t->array_len_tparam_idx = -1;
    t->c_type = wasmcc_c_type_prim(WASMCC_CTYPE_INT);
    t->is_complete = 1;
    return t;
}

wasmcc_cx_type *wasmcc_cx_type_record(wasmcc_arena *arena, const char *tag, int is_union)
{
    wasmcc_cx_type *t = (wasmcc_cx_type *)wasmcc_arena_calloc(arena, 1u, sizeof(wasmcc_cx_type));
    if (t == NULL) return NULL;
    t->kind = is_union ? WASMCC_CX_UNION : WASMCC_CX_STRUCT;
    t->tag = tag;
    t->c_type = is_union ? wasmcc_c_type_union(arena, tag) : wasmcc_c_type_struct(arena, tag);
    t->is_complete = 0;
    t->tparam_idx = -1;
    t->array_len_tparam_idx = -1;
    return t;
}

wasmcc_cx_type *wasmcc_cx_type_enum(
    wasmcc_arena *arena, const char *tag, const wasmcc_cx_type *underlying, int is_scoped)
{
    wasmcc_cx_type *t = (wasmcc_cx_type *)wasmcc_arena_calloc(arena, 1u, sizeof(wasmcc_cx_type));
    if (t == NULL) return NULL;
    if (underlying == NULL) underlying = wasmcc_cx_type_prim(WASMCC_CX_INT);
    t->kind = WASMCC_CX_ENUM;
    t->tag = tag;
    t->enum_underlying = underlying;
    t->is_scoped_enum = is_scoped;
    t->c_type = underlying->c_type;
    t->is_complete = 1;
    return t;
}

wasmcc_cx_type *wasmcc_cx_type_func(
    wasmcc_arena *arena,
    const wasmcc_cx_type *ret,
    const wasmcc_cx_type **params,
    size_t param_count,
    int is_variadic
)
{
    wasmcc_cx_type *t = (wasmcc_cx_type *)wasmcc_arena_calloc(arena, 1u, sizeof(wasmcc_cx_type));
    const wasmcc_c_type **c_params = NULL;
    const wasmcc_c_type *c_ret;
    size_t i, slot;
    if (t == NULL) return NULL;
    if (ret == NULL) ret = wasmcc_cx_type_prim(WASMCC_CX_VOID);
    /* A class is returned through a pointer to the result, passed before the other arguments. */
    slot = ret->kind == WASMCC_CX_STRUCT || ret->kind == WASMCC_CX_UNION ? 1u : 0u;
    c_ret = slot != 0u ? wasmcc_c_type_prim(WASMCC_CTYPE_VOID) : ret->c_type;
    if (param_count + slot > 0u) {
        c_params = (const wasmcc_c_type **)wasmcc_arena_alloc(
            arena, (param_count + slot) * sizeof(const wasmcc_c_type *));
        if (slot != 0u) c_params[0] = wasmcc_c_type_ptr(arena, ret->c_type);
        for (i = 0u; i < param_count; ++i) {
            c_params[i + slot] = params != NULL && params[i] != NULL
                ? params[i]->c_type : wasmcc_c_type_prim(WASMCC_CTYPE_INT);
        }
    }
    t->kind = WASMCC_CX_FUNC;
    t->ret = ret;
    t->param_count = param_count;
    t->is_variadic = is_variadic;
    if (param_count > 0u && params != NULL) {
        t->params = (const wasmcc_cx_type **)wasmcc_arena_alloc(
            arena, param_count * sizeof(const wasmcc_cx_type *));
        for (i = 0u; i < param_count; ++i) t->params[i] = params[i];
    }
    t->c_type = wasmcc_c_type_func(arena, c_ret, c_params, param_count + slot, is_variadic);
    t->is_complete = 0;
    t->tparam_idx = -1;
    t->array_len_tparam_idx = -1;
    return t;
}

wasmcc_cx_type *wasmcc_cx_type_memptr(
    wasmcc_arena *arena,
    const wasmcc_cx_type *owner,
    const wasmcc_cx_type *pointee
)
{
    wasmcc_cx_type *t = (wasmcc_cx_type *)wasmcc_arena_calloc(arena, 1u, sizeof(wasmcc_cx_type));
    if (t == NULL) return NULL;
    if (owner != NULL && owner->unqual_self != NULL) owner = owner->unqual_self;
    t->kind = WASMCC_CX_MEMPTR;
    t->owner_class = owner;
    t->pointee = pointee;
    t->c_type = wasmcc_c_type_prim(WASMCC_CTYPE_UINT);
    t->is_complete = 1;
    t->tparam_idx = -1;
    t->array_len_tparam_idx = -1;
    return t;
}

void wasmcc_cx_type_layout_record(
    wasmcc_arena *arena,
    wasmcc_cx_type *ty,
    wasmcc_c_field *c_fields,
    const wasmcc_cx_type **field_cx_types,
    size_t count
)
{
    wasmcc_c_type *cty;
    if (ty == NULL || ty->c_type == NULL) return;
    cty = (wasmcc_c_type *)ty->c_type;
    if (ty->kind == WASMCC_CX_UNION) {
        wasmcc_c_type_layout_union_arena(arena, cty, c_fields, count);
    } else {
        wasmcc_c_type_layout_struct_arena(arena, cty, c_fields, count);
    }
    if (count == 0u && cty->size == 0u) {
        cty->size = 1u;
        cty->align = 1u;
    }
    ty->field_types = field_cx_types;
    ty->field_count = count;
    ty->is_complete = 1;
}

void wasmcc_cx_type_raise_align(wasmcc_cx_type *ty, uint32_t align)
{
    wasmcc_c_type *cty = ty != NULL ? (wasmcc_c_type *)ty->c_type : NULL;
    if (cty == NULL || align <= cty->align) return;
    cty->align = align;
    cty->size = (cty->size + align - 1u) & ~(align - 1u);
}

int wasmcc_cx_type_is_int(const wasmcc_cx_type *ty)
{
    if (ty == NULL) return 0;
    return (ty->kind >= WASMCC_CX_BOOL && ty->kind <= WASMCC_CX_ULLONG) ||
           (ty->kind == WASMCC_CX_ENUM && !ty->is_scoped_enum);
}

int wasmcc_cx_type_is_float(const wasmcc_cx_type *ty)
{
    if (ty == NULL) return 0;
    return ty->kind == WASMCC_CX_FLOAT || ty->kind == WASMCC_CX_DOUBLE || ty->kind == WASMCC_CX_LDOUBLE;
}

int wasmcc_cx_type_is_arith(const wasmcc_cx_type *ty)
{
    return wasmcc_cx_type_is_int(ty) || wasmcc_cx_type_is_float(ty);
}

int wasmcc_cx_type_is_scalar(const wasmcc_cx_type *ty)
{
    if (ty == NULL) return 0;
    return wasmcc_cx_type_is_arith(ty) || ty->kind == WASMCC_CX_PTR ||
           ty->kind == WASMCC_CX_ENUM || ty->kind == WASMCC_CX_MEMPTR || ty->kind == WASMCC_CX_NULLPTR;
}

int wasmcc_cx_type_is_signed(const wasmcc_cx_type *ty)
{
    if (ty == NULL) return 1;
    if (ty->kind == WASMCC_CX_ENUM && ty->enum_underlying != NULL) {
        return wasmcc_cx_type_is_signed(ty->enum_underlying);
    }
    switch (ty->kind) {
    case WASMCC_CX_BOOL:
    case WASMCC_CX_UCHAR:
    case WASMCC_CX_CHAR16:
    case WASMCC_CX_CHAR32:
    case WASMCC_CX_USHORT:
    case WASMCC_CX_UINT:
    case WASMCC_CX_ULONG:
    case WASMCC_CX_ULLONG:
        return 0;
    default:
        return 1;
    }
}

int wasmcc_cx_type_is_ptr(const wasmcc_cx_type *ty)
{
    return ty != NULL && ty->kind == WASMCC_CX_PTR;
}

/* Compares const and volatile, which an array has on its elements. */
static int same_cv(const wasmcc_cx_type *a, const wasmcc_cx_type *b)
{
    while (a->kind == WASMCC_CX_ARRAY) a = a->elem;
    while (b->kind == WASMCC_CX_ARRAY) b = b->elem;
    return a->is_const == b->is_const && a->is_volatile == b->is_volatile;
}

int wasmcc_cx_type_equal_unqual(const wasmcc_cx_type *a, const wasmcc_cx_type *b)
{
    size_t i;
    if (a == b) return 1;
    if (a == NULL || b == NULL) return 0;
    if (a->kind != b->kind) return 0;
    switch (a->kind) {
    case WASMCC_CX_PTR:
    case WASMCC_CX_LREF:
    case WASMCC_CX_RREF:
        return same_cv(a->pointee, b->pointee) && wasmcc_cx_type_equal_unqual(a->pointee, b->pointee);
    case WASMCC_CX_ARRAY:
        return a->array_len == b->array_len &&
               a->array_len_tparam_idx == b->array_len_tparam_idx &&
               wasmcc_cx_type_equal_unqual(a->elem, b->elem);
    case WASMCC_CX_TPARAM:
        if (a->tparam_idx != b->tparam_idx || a->tmpl_def != b->tmpl_def ||
            a->tmpl_arg_count != b->tmpl_arg_count) return 0;
        for (i = 0u; i < a->tmpl_arg_count; ++i) {
            if (a->tmpl_args[i].kind != b->tmpl_args[i].kind) return 0;
            if (a->tmpl_args[i].kind == 0) {
                if (!wasmcc_cx_type_equal_unqual(a->tmpl_args[i].type, b->tmpl_args[i].type)) return 0;
            } else if (a->tmpl_args[i].kind == 1) {
                if (a->tmpl_args[i].val != b->tmpl_args[i].val ||
                    a->tmpl_args[i].tparam_idx != b->tmpl_args[i].tparam_idx) return 0;
            } else {
                if (a->tmpl_args[i].tmpl_def != b->tmpl_args[i].tmpl_def ||
                    a->tmpl_args[i].tparam_idx != b->tmpl_args[i].tparam_idx) return 0;
            }
        }
        return 1;
    case WASMCC_CX_STRUCT:
    case WASMCC_CX_UNION:
        return a->c_type == b->c_type;
    case WASMCC_CX_ENUM: /* every enum shares the C type of its integer type */
        return (a->unqual_self != NULL ? a->unqual_self : a) == (b->unqual_self != NULL ? b->unqual_self : b);
    case WASMCC_CX_FUNC:
        if (a->is_variadic != b->is_variadic || a->param_count != b->param_count) return 0;
        if (!wasmcc_cx_type_equal_unqual(a->ret, b->ret)) return 0;
        for (i = 0u; i < a->param_count; ++i) {
            if (!wasmcc_cx_type_equal_unqual(a->params[i], b->params[i])) return 0;
        }
        return 1;
    case WASMCC_CX_MEMPTR:
        return wasmcc_cx_type_equal_unqual(a->owner_class, b->owner_class) &&
               same_cv(a->pointee, b->pointee) && wasmcc_cx_type_equal_unqual(a->pointee, b->pointee);
    default:
        return 1;
    }
}

const wasmcc_cx_type *wasmcc_cx_type_promote(const wasmcc_cx_type *ty)
{
    if (ty == NULL) return wasmcc_cx_type_prim(WASMCC_CX_INT);
    if (ty->kind == WASMCC_CX_ENUM && ty->enum_underlying != NULL) {
        return ty->enum_promoted != NULL ? ty->enum_promoted : wasmcc_cx_type_promote(ty->enum_underlying);
    }
    if (ty->kind == WASMCC_CX_BOOL || ty->kind == WASMCC_CX_CHAR ||
        ty->kind == WASMCC_CX_SCHAR || ty->kind == WASMCC_CX_UCHAR ||
        ty->kind == WASMCC_CX_WCHAR || ty->kind == WASMCC_CX_CHAR16 ||
        ty->kind == WASMCC_CX_SHORT || ty->kind == WASMCC_CX_USHORT) {
        return wasmcc_cx_type_prim(WASMCC_CX_INT);
    }
    if (ty->kind == WASMCC_CX_CHAR32) return wasmcc_cx_type_prim(WASMCC_CX_UINT);
    return ty;
}

static int cx_int_rank(wasmcc_cx_type_kind k)
{
    switch (k) {
    case WASMCC_CX_INT:
    case WASMCC_CX_UINT:   return 1;
    case WASMCC_CX_LONG:
    case WASMCC_CX_ULONG:  return 2;
    case WASMCC_CX_LLONG:
    case WASMCC_CX_ULLONG: return 3;
    default:                return 0;
    }
}

const wasmcc_cx_type *wasmcc_cx_type_usual_arith(
    wasmcc_arena *arena, const wasmcc_cx_type *a, const wasmcc_cx_type *b)
{
    (void)arena;
    if (a == NULL) return b;
    if (b == NULL) return a;
    if (a->kind == WASMCC_CX_LDOUBLE || b->kind == WASMCC_CX_LDOUBLE) {
        return wasmcc_cx_type_prim(WASMCC_CX_LDOUBLE);
    }
    if (a->kind == WASMCC_CX_DOUBLE || b->kind == WASMCC_CX_DOUBLE) {
        return wasmcc_cx_type_prim(WASMCC_CX_DOUBLE);
    }
    if (a->kind == WASMCC_CX_FLOAT || b->kind == WASMCC_CX_FLOAT) {
        return wasmcc_cx_type_prim(WASMCC_CX_FLOAT);
    }
    a = wasmcc_cx_type_promote(a);
    b = wasmcc_cx_type_promote(b);
    if (a->kind == b->kind) return a;
    {
        int ra = cx_int_rank(a->kind);
        int rb = cx_int_rank(b->kind);
        int sa = wasmcc_cx_type_is_signed(a);
        int sb = wasmcc_cx_type_is_signed(b);
        if (sa == sb) {
            return ra >= rb ? a : b;
        }
        {
            const wasmcc_cx_type *u = sa ? b : a;
            const wasmcc_cx_type *s = sa ? a : b;
            int ru = cx_int_rank(u->kind);
            int rs = cx_int_rank(s->kind);
            if (ru >= rs) return u;
            if (s->c_type != NULL && u->c_type != NULL && s->c_type->size > u->c_type->size) {
                return s;
            }
            if (s->kind == WASMCC_CX_LONG) return wasmcc_cx_type_prim(WASMCC_CX_ULONG);
            if (s->kind == WASMCC_CX_LLONG) return wasmcc_cx_type_prim(WASMCC_CX_ULLONG);
            return wasmcc_cx_type_prim(WASMCC_CX_UINT);
        }
    }
}

const wasmcc_cx_type *wasmcc_cx_type_decay(wasmcc_arena *arena, const wasmcc_cx_type *ty)
{
    if (ty == NULL) return NULL;
    if (ty->kind == WASMCC_CX_ARRAY) {
        return wasmcc_cx_type_ptr(arena, ty->elem);
    }
    if (ty->kind == WASMCC_CX_FUNC) {
        return wasmcc_cx_type_ptr(arena, ty);
    }
    return ty;
}

int wasmcc_cx_can_convert_ptr(
    const wasmcc_cx_type *dst, const wasmcc_cx_type *src, int src_is_null_const)
{
    if (dst == NULL || dst->kind != WASMCC_CX_PTR) return 0;
    if (src_is_null_const) return 1;
    if (src == NULL || src->kind != WASMCC_CX_PTR) return 0;
    /* Cannot strip const/volatile qualifiers implicitly */
    if (src->pointee != NULL && dst->pointee != NULL) {
        if (src->pointee->is_const && !dst->pointee->is_const) return 0;
        if (src->pointee->is_volatile && !dst->pointee->is_volatile) return 0;
    }
    /* T* -> void* is allowed; void* -> T* is NOT allowed implicitly in C++ */
    if (dst->pointee != NULL && dst->pointee->kind == WASMCC_CX_VOID) return 1;
    if (src->pointee != NULL && src->pointee->kind == WASMCC_CX_VOID) return 0;
    if (wasmcc_cx_type_equal_unqual(dst->pointee, src->pointee)) return 1;
    {
        wasmcc_cx_access acc = WASMCC_CXACC_PUBLIC;
        if (wasmcc_cx_is_derived_from(src->pointee, dst->pointee, NULL, &acc) &&
            acc == WASMCC_CXACC_PUBLIC) {
            return 1;
        }
    }
    return 0;
}

const wasmcc_cx_type *wasmcc_cx_find_field_type(const wasmcc_cx_type *ty, const char *name)
{
    size_t i;
    if (ty != NULL && ty->unqual_self != NULL) ty = ty->unqual_self;
    if (ty == NULL || ty->c_type == NULL || name == NULL) return NULL;
    for (i = 0u; i < ty->c_type->field_count && i < ty->field_count; ++i) {
        const wasmcc_c_field *f = &ty->c_type->fields[i];
        if (f->name != NULL && strcmp(f->name, name) == 0) {
            return ty->field_types[i];
        }
        if (f->is_anon && ty->field_types[i] != NULL) {
            const wasmcc_cx_type *sub = wasmcc_cx_find_field_type(ty->field_types[i], name);
            if (sub != NULL) return sub;
        }
    }
    return NULL;
}

int wasmcc_cx_type_has_dtor(const wasmcc_cx_type *ty)
{
    if (ty == NULL) return 0;
    if (ty->kind == WASMCC_CX_ARRAY) return wasmcc_cx_type_has_dtor(ty->elem);
    if ((ty->kind == WASMCC_CX_STRUCT || ty->kind == WASMCC_CX_UNION) && ty->cls != NULL) {
        if (ty->cls->dtor_sym != NULL) return 1;
        if (ty->cls->base_class != NULL) return wasmcc_cx_type_has_dtor(ty->cls->base_class);
    }
    return 0;
}

wasmcc_cx_access wasmcc_cx_combine_access(
    wasmcc_cx_access base_inherit,
    wasmcc_cx_access mem_acc
)
{
    if (base_inherit == WASMCC_CXACC_PRIVATE) return WASMCC_CXACC_PRIVATE;
    if (base_inherit == WASMCC_CXACC_PROTECTED) {
        return mem_acc == WASMCC_CXACC_PRIVATE ? WASMCC_CXACC_PRIVATE : WASMCC_CXACC_PROTECTED;
    }
    return mem_acc;
}

int wasmcc_cx_is_derived_from(
    const wasmcc_cx_type *derived,
    const wasmcc_cx_type *base,
    uint32_t *out_offset,
    wasmcc_cx_access *out_access
)
{
    uint32_t off = 0u;
    wasmcc_cx_access acc = WASMCC_CXACC_PUBLIC;
    const wasmcc_cx_type *cur;
    if (derived != NULL && derived->unqual_self != NULL) derived = derived->unqual_self;
    if (base != NULL && base->unqual_self != NULL) base = base->unqual_self;
    if (derived == NULL || base == NULL) return 0;
    if (derived->kind != WASMCC_CX_STRUCT || base->kind != WASMCC_CX_STRUCT) return 0;
    if (derived->c_type != NULL && derived->c_type == base->c_type) {
        if (out_offset != NULL) *out_offset = 0u;
        if (out_access != NULL) *out_access = WASMCC_CXACC_PUBLIC;
        return 1;
    }
    cur = derived;
    while (cur != NULL && cur->cls != NULL && cur->cls->base_class != NULL) {
        const wasmcc_cx_type *b = cur->cls->base_class;
        if (b->unqual_self != NULL) b = b->unqual_self;
        off += cur->cls->base_offset;
        acc = wasmcc_cx_combine_access(cur->cls->base_access, acc);
        if (b == base || (b->c_type != NULL && b->c_type == base->c_type)) {
            if (out_offset != NULL) *out_offset = off;
            if (out_access != NULL) *out_access = acc;
            return 1;
        }
        cur = b;
    }
    return 0;
}
