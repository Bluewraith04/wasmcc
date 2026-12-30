#include "cpp_types.h"

#include <string.h>

static wasmicc_cx_type g_cx_prims[WASMICC_CX_NULLPTR + 1];
static wasmicc_c_type g_nullptr_c_type;
static int g_cx_prims_init = 0;

static wasmicc_c_type_kind cx_kind_to_c_prim(wasmicc_cx_type_kind k)
{
    switch (k) {
    case WASMICC_CX_VOID:   return WASMICC_CTYPE_VOID;
    case WASMICC_CX_BOOL:   return WASMICC_CTYPE_BOOL;
    case WASMICC_CX_CHAR:   return WASMICC_CTYPE_CHAR;
    case WASMICC_CX_SCHAR:  return WASMICC_CTYPE_CHAR;
    case WASMICC_CX_UCHAR:  return WASMICC_CTYPE_UCHAR;
    case WASMICC_CX_WCHAR:  return WASMICC_CTYPE_INT;
    case WASMICC_CX_CHAR16: return WASMICC_CTYPE_USHORT;
    case WASMICC_CX_CHAR32: return WASMICC_CTYPE_UINT;
    case WASMICC_CX_SHORT:  return WASMICC_CTYPE_SHORT;
    case WASMICC_CX_USHORT: return WASMICC_CTYPE_USHORT;
    case WASMICC_CX_INT:    return WASMICC_CTYPE_INT;
    case WASMICC_CX_UINT:   return WASMICC_CTYPE_UINT;
    case WASMICC_CX_LONG:   return WASMICC_CTYPE_LONG;
    case WASMICC_CX_ULONG:  return WASMICC_CTYPE_ULONG;
    case WASMICC_CX_LLONG:  return WASMICC_CTYPE_LLONG;
    case WASMICC_CX_ULLONG: return WASMICC_CTYPE_ULLONG;
    case WASMICC_CX_FLOAT:  return WASMICC_CTYPE_FLOAT;
    case WASMICC_CX_DOUBLE: return WASMICC_CTYPE_DOUBLE;
    case WASMICC_CX_LDOUBLE: return WASMICC_CTYPE_DOUBLE;
    default:                return WASMICC_CTYPE_INT;
    }
}

static void init_cx_prims(void)
{
    int i;
    if (g_cx_prims_init) return;
    memset(&g_nullptr_c_type, 0, sizeof(g_nullptr_c_type));
    g_nullptr_c_type.kind = WASMICC_CTYPE_PTR;
    g_nullptr_c_type.size = 4u;
    g_nullptr_c_type.align = 4u;
    g_nullptr_c_type.pointee = wasmicc_c_type_prim(WASMICC_CTYPE_VOID);
    g_nullptr_c_type.is_complete = 1;
    for (i = 0; i <= (int)WASMICC_CX_NULLPTR; ++i) {
        memset(&g_cx_prims[i], 0, sizeof(g_cx_prims[i]));
        g_cx_prims[i].kind = (wasmicc_cx_type_kind)i;
        if (i == (int)WASMICC_CX_SCHAR) {
            g_cx_prims[i].c_type = wasmicc_c_type_schar();
        } else if (i == (int)WASMICC_CX_NULLPTR) {
            g_cx_prims[i].c_type = &g_nullptr_c_type;
        } else {
            g_cx_prims[i].c_type = wasmicc_c_type_prim(cx_kind_to_c_prim((wasmicc_cx_type_kind)i));
        }
        g_cx_prims[i].is_complete = (i != (int)WASMICC_CX_VOID);
        g_cx_prims[i].tparam_idx = -1;
        g_cx_prims[i].array_len_tparam_idx = -1;
    }
    g_cx_prims_init = 1;
}

const wasmicc_cx_type *wasmicc_cx_type_prim(wasmicc_cx_type_kind kind)
{
    init_cx_prims();
    if ((int)kind >= 0 && (int)kind <= (int)WASMICC_CX_NULLPTR) {
        return &g_cx_prims[(int)kind];
    }
    return &g_cx_prims[WASMICC_CX_INT];
}

wasmicc_cx_type *wasmicc_cx_type_qual(
    wasmicc_arena *arena, const wasmicc_cx_type *ty, int is_const, int is_volatile)
{
    wasmicc_cx_type *copy;
    if (ty == NULL) ty = wasmicc_cx_type_prim(WASMICC_CX_INT);
    copy = (wasmicc_cx_type *)wasmicc_arena_alloc(arena, sizeof(wasmicc_cx_type));
    if (copy == NULL) return NULL;
    *copy = *ty;
    if (ty->kind == WASMICC_CX_ARRAY) { /* a const array is an array of const elements */
        copy->elem = wasmicc_cx_type_qual(arena, ty->elem, is_const, is_volatile);
        return copy;
    }
    copy->unqual_self = ty->unqual_self != NULL ? ty->unqual_self : ty;
    if (ty->kind == WASMICC_CX_FUNC || wasmicc_cx_type_is_ref(ty)) return copy; /* these are never const */
    if (is_const) copy->is_const = 1;
    if (is_volatile) copy->is_volatile = 1;
    return copy;
}

/* The type of a const member function; only a member pointer or a declaration has it. */
wasmicc_cx_type *wasmicc_cx_type_const_fn(wasmicc_arena *arena, const wasmicc_cx_type *fty)
{
    wasmicc_cx_type *copy = wasmicc_cx_type_qual(arena, fty, 0, 0);
    if (copy != NULL) copy->is_const = 1;
    return copy;
}

wasmicc_cx_type *wasmicc_cx_type_unqual(wasmicc_arena *arena, const wasmicc_cx_type *ty)
{
    wasmicc_cx_type *copy;
    if (ty == NULL) return NULL;
    copy = (wasmicc_cx_type *)wasmicc_arena_alloc(arena, sizeof(wasmicc_cx_type));
    if (copy == NULL) return NULL;
    *copy = *ty;
    copy->unqual_self = ty->unqual_self != NULL ? ty->unqual_self : ty;
    copy->is_const = 0;
    copy->is_volatile = 0;
    return copy;
}

wasmicc_cx_type *wasmicc_cx_type_ptr(wasmicc_arena *arena, const wasmicc_cx_type *pointee)
{
    wasmicc_cx_type *t = (wasmicc_cx_type *)wasmicc_arena_calloc(arena, 1u, sizeof(wasmicc_cx_type));
    const wasmicc_c_type *pc;
    if (t == NULL) return NULL;
    if (pointee == NULL) pointee = wasmicc_cx_type_prim(WASMICC_CX_VOID);
    pc = wasmicc_c_type_ptr(arena, pointee->c_type);
    if (pc != NULL && pointee->is_const) {
        wasmicc_c_type *mut_pc = (wasmicc_c_type *)pc;
        mut_pc->pointee_const = 1;
    }
    t->kind = WASMICC_CX_PTR;
    t->pointee = pointee;
    t->c_type = pc;
    t->is_complete = 1;
    t->tparam_idx = -1;
    t->array_len_tparam_idx = -1;
    return t;
}

wasmicc_cx_type *wasmicc_cx_type_lref(wasmicc_arena *arena, const wasmicc_cx_type *pointee)
{
    wasmicc_cx_type *t = (wasmicc_cx_type *)wasmicc_arena_calloc(arena, 1u, sizeof(wasmicc_cx_type));
    const wasmicc_c_type *pc;
    if (t == NULL) return NULL;
    if (pointee == NULL) pointee = wasmicc_cx_type_prim(WASMICC_CX_INT);
    if (pointee->kind == WASMICC_CX_LREF) return (wasmicc_cx_type *)pointee;
    if (pointee->kind == WASMICC_CX_RREF) return wasmicc_cx_type_lref(arena, pointee->pointee);
    pc = wasmicc_c_type_ptr(arena, pointee->c_type);
    if (pc != NULL && pointee->is_const) {
        wasmicc_c_type *mut_pc = (wasmicc_c_type *)pc;
        mut_pc->pointee_const = 1;
    }
    t->kind = WASMICC_CX_LREF;
    t->pointee = pointee;
    t->c_type = pc;
    t->is_complete = 1;
    t->tparam_idx = -1;
    t->array_len_tparam_idx = -1;
    return t;
}

wasmicc_cx_type *wasmicc_cx_type_rref(wasmicc_arena *arena, const wasmicc_cx_type *pointee)
{
    wasmicc_cx_type *t = (wasmicc_cx_type *)wasmicc_arena_calloc(arena, 1u, sizeof(wasmicc_cx_type));
    const wasmicc_c_type *pc;
    if (t == NULL) return NULL;
    if (pointee == NULL) pointee = wasmicc_cx_type_prim(WASMICC_CX_INT);
    if (pointee->kind == WASMICC_CX_LREF || pointee->kind == WASMICC_CX_RREF) {
        return (wasmicc_cx_type *)pointee;
    }
    pc = wasmicc_c_type_ptr(arena, pointee->c_type);
    if (pc != NULL && pointee->is_const) {
        wasmicc_c_type *mut_pc = (wasmicc_c_type *)pc;
        mut_pc->pointee_const = 1;
    }
    t->kind = WASMICC_CX_RREF;
    t->pointee = pointee;
    t->c_type = pc;
    t->is_complete = 1;
    t->tparam_idx = -1;
    t->array_len_tparam_idx = -1;
    return t;
}

int wasmicc_cx_type_is_ref(const wasmicc_cx_type *ty)
{
    return ty != NULL && (ty->kind == WASMICC_CX_LREF || ty->kind == WASMICC_CX_RREF);
}

const wasmicc_cx_type *wasmicc_cx_type_strip_ref(const wasmicc_cx_type *ty)
{
    if (ty != NULL && (ty->kind == WASMICC_CX_LREF || ty->kind == WASMICC_CX_RREF)) {
        return ty->pointee;
    }
    return ty;
}

wasmicc_cx_type *wasmicc_cx_type_array(wasmicc_arena *arena, const wasmicc_cx_type *elem, uint32_t len)
{
    wasmicc_cx_type *t = (wasmicc_cx_type *)wasmicc_arena_calloc(arena, 1u, sizeof(wasmicc_cx_type));
    if (t == NULL) return NULL;
    if (elem == NULL) elem = wasmicc_cx_type_prim(WASMICC_CX_INT);
    t->kind = WASMICC_CX_ARRAY;
    t->elem = elem;
    t->array_len = len;
    t->c_type = wasmicc_c_type_array(arena, elem->c_type, len);
    t->is_complete = (len > 0u && elem->is_complete);
    t->tparam_idx = -1;
    t->array_len_tparam_idx = -1;
    return t;
}

wasmicc_cx_type *wasmicc_cx_type_array_tparam(
    wasmicc_arena *arena, const wasmicc_cx_type *elem, int len_tparam_idx)
{
    wasmicc_cx_type *t = wasmicc_cx_type_array(arena, elem, 0u);
    if (t != NULL) t->array_len_tparam_idx = len_tparam_idx;
    return t;
}

wasmicc_cx_type *wasmicc_cx_type_tparam(
    wasmicc_arena *arena, int idx, const char *name)
{
    wasmicc_cx_type *t = (wasmicc_cx_type *)wasmicc_arena_calloc(arena, 1u, sizeof(wasmicc_cx_type));
    if (t == NULL) return NULL;
    t->kind = WASMICC_CX_TPARAM;
    t->tag = name;
    t->tparam_idx = idx;
    t->array_len_tparam_idx = -1;
    t->c_type = wasmicc_c_type_prim(WASMICC_CTYPE_INT);
    t->is_complete = 1;
    return t;
}

wasmicc_cx_type *wasmicc_cx_type_record(wasmicc_arena *arena, const char *tag, int is_union)
{
    wasmicc_cx_type *t = (wasmicc_cx_type *)wasmicc_arena_calloc(arena, 1u, sizeof(wasmicc_cx_type));
    if (t == NULL) return NULL;
    t->kind = is_union ? WASMICC_CX_UNION : WASMICC_CX_STRUCT;
    t->tag = tag;
    t->c_type = is_union ? wasmicc_c_type_union(arena, tag) : wasmicc_c_type_struct(arena, tag);
    t->is_complete = 0;
    t->tparam_idx = -1;
    t->array_len_tparam_idx = -1;
    return t;
}

wasmicc_cx_type *wasmicc_cx_type_enum(
    wasmicc_arena *arena, const char *tag, const wasmicc_cx_type *underlying, int is_scoped)
{
    wasmicc_cx_type *t = (wasmicc_cx_type *)wasmicc_arena_calloc(arena, 1u, sizeof(wasmicc_cx_type));
    if (t == NULL) return NULL;
    if (underlying == NULL) underlying = wasmicc_cx_type_prim(WASMICC_CX_INT);
    t->kind = WASMICC_CX_ENUM;
    t->tag = tag;
    t->enum_underlying = underlying;
    t->is_scoped_enum = is_scoped;
    t->c_type = underlying->c_type;
    t->is_complete = 1;
    return t;
}

wasmicc_cx_type *wasmicc_cx_type_func(
    wasmicc_arena *arena,
    const wasmicc_cx_type *ret,
    const wasmicc_cx_type **params,
    size_t param_count,
    int is_variadic
)
{
    wasmicc_cx_type *t = (wasmicc_cx_type *)wasmicc_arena_calloc(arena, 1u, sizeof(wasmicc_cx_type));
    const wasmicc_c_type **c_params = NULL;
    const wasmicc_c_type *c_ret;
    size_t i, slot;
    if (t == NULL) return NULL;
    if (ret == NULL) ret = wasmicc_cx_type_prim(WASMICC_CX_VOID);
    /* A class is returned through a pointer to the result, passed before the other arguments. */
    slot = ret->kind == WASMICC_CX_STRUCT || ret->kind == WASMICC_CX_UNION ? 1u : 0u;
    c_ret = slot != 0u ? wasmicc_c_type_prim(WASMICC_CTYPE_VOID) : ret->c_type;
    if (param_count + slot > 0u) {
        c_params = (const wasmicc_c_type **)wasmicc_arena_alloc(
            arena, (param_count + slot) * sizeof(const wasmicc_c_type *));
        if (slot != 0u) c_params[0] = wasmicc_c_type_ptr(arena, ret->c_type);
        for (i = 0u; i < param_count; ++i) {
            c_params[i + slot] = params != NULL && params[i] != NULL
                ? params[i]->c_type : wasmicc_c_type_prim(WASMICC_CTYPE_INT);
        }
    }
    t->kind = WASMICC_CX_FUNC;
    t->ret = ret;
    t->param_count = param_count;
    t->is_variadic = is_variadic;
    if (param_count > 0u && params != NULL) {
        t->params = (const wasmicc_cx_type **)wasmicc_arena_alloc(
            arena, param_count * sizeof(const wasmicc_cx_type *));
        for (i = 0u; i < param_count; ++i) t->params[i] = params[i];
    }
    t->c_type = wasmicc_c_type_func(arena, c_ret, c_params, param_count + slot, is_variadic);
    t->is_complete = 0;
    t->tparam_idx = -1;
    t->array_len_tparam_idx = -1;
    return t;
}

wasmicc_cx_type *wasmicc_cx_type_memptr(
    wasmicc_arena *arena,
    const wasmicc_cx_type *owner,
    const wasmicc_cx_type *pointee
)
{
    wasmicc_cx_type *t = (wasmicc_cx_type *)wasmicc_arena_calloc(arena, 1u, sizeof(wasmicc_cx_type));
    if (t == NULL) return NULL;
    if (owner != NULL && owner->unqual_self != NULL) owner = owner->unqual_self;
    t->kind = WASMICC_CX_MEMPTR;
    t->owner_class = owner;
    t->pointee = pointee;
    t->c_type = wasmicc_c_type_prim(WASMICC_CTYPE_UINT);
    t->is_complete = 1;
    t->tparam_idx = -1;
    t->array_len_tparam_idx = -1;
    return t;
}

void wasmicc_cx_type_layout_record(
    wasmicc_arena *arena,
    wasmicc_cx_type *ty,
    wasmicc_c_field *c_fields,
    const wasmicc_cx_type **field_cx_types,
    size_t count
)
{
    wasmicc_c_type *cty;
    if (ty == NULL || ty->c_type == NULL) return;
    cty = (wasmicc_c_type *)ty->c_type;
    if (ty->kind == WASMICC_CX_UNION) {
        wasmicc_c_type_layout_union_arena(arena, cty, c_fields, count);
    } else {
        wasmicc_c_type_layout_struct_arena(arena, cty, c_fields, count);
    }
    if (count == 0u && cty->size == 0u) {
        cty->size = 1u;
        cty->align = 1u;
    }
    ty->field_types = field_cx_types;
    ty->field_count = count;
    ty->is_complete = 1;
}

void wasmicc_cx_type_raise_align(wasmicc_cx_type *ty, uint32_t align)
{
    wasmicc_c_type *cty = ty != NULL ? (wasmicc_c_type *)ty->c_type : NULL;
    if (cty == NULL || align <= cty->align) return;
    cty->align = align;
    cty->size = (cty->size + align - 1u) & ~(align - 1u);
}

int wasmicc_cx_type_is_int(const wasmicc_cx_type *ty)
{
    if (ty == NULL) return 0;
    return (ty->kind >= WASMICC_CX_BOOL && ty->kind <= WASMICC_CX_ULLONG) ||
           (ty->kind == WASMICC_CX_ENUM && !ty->is_scoped_enum);
}

int wasmicc_cx_type_is_float(const wasmicc_cx_type *ty)
{
    if (ty == NULL) return 0;
    return ty->kind == WASMICC_CX_FLOAT || ty->kind == WASMICC_CX_DOUBLE || ty->kind == WASMICC_CX_LDOUBLE;
}

int wasmicc_cx_type_is_arith(const wasmicc_cx_type *ty)
{
    return wasmicc_cx_type_is_int(ty) || wasmicc_cx_type_is_float(ty);
}

int wasmicc_cx_type_is_scalar(const wasmicc_cx_type *ty)
{
    if (ty == NULL) return 0;
    return wasmicc_cx_type_is_arith(ty) || ty->kind == WASMICC_CX_PTR ||
           ty->kind == WASMICC_CX_ENUM || ty->kind == WASMICC_CX_MEMPTR || ty->kind == WASMICC_CX_NULLPTR;
}

int wasmicc_cx_type_is_signed(const wasmicc_cx_type *ty)
{
    if (ty == NULL) return 1;
    if (ty->kind == WASMICC_CX_ENUM && ty->enum_underlying != NULL) {
        return wasmicc_cx_type_is_signed(ty->enum_underlying);
    }
    switch (ty->kind) {
    case WASMICC_CX_BOOL:
    case WASMICC_CX_UCHAR:
    case WASMICC_CX_CHAR16:
    case WASMICC_CX_CHAR32:
    case WASMICC_CX_USHORT:
    case WASMICC_CX_UINT:
    case WASMICC_CX_ULONG:
    case WASMICC_CX_ULLONG:
        return 0;
    default:
        return 1;
    }
}

int wasmicc_cx_type_is_ptr(const wasmicc_cx_type *ty)
{
    return ty != NULL && ty->kind == WASMICC_CX_PTR;
}

/* Compares const and volatile, which an array has on its elements. */
static int same_cv(const wasmicc_cx_type *a, const wasmicc_cx_type *b)
{
    while (a->kind == WASMICC_CX_ARRAY) a = a->elem;
    while (b->kind == WASMICC_CX_ARRAY) b = b->elem;
    return a->is_const == b->is_const && a->is_volatile == b->is_volatile;
}

int wasmicc_cx_type_equal_unqual(const wasmicc_cx_type *a, const wasmicc_cx_type *b)
{
    size_t i;
    if (a == b) return 1;
    if (a == NULL || b == NULL) return 0;
    if (a->kind != b->kind) return 0;
    switch (a->kind) {
    case WASMICC_CX_PTR:
    case WASMICC_CX_LREF:
    case WASMICC_CX_RREF:
        return same_cv(a->pointee, b->pointee) && wasmicc_cx_type_equal_unqual(a->pointee, b->pointee);
    case WASMICC_CX_ARRAY:
        return a->array_len == b->array_len &&
               a->array_len_tparam_idx == b->array_len_tparam_idx &&
               wasmicc_cx_type_equal_unqual(a->elem, b->elem);
    case WASMICC_CX_TPARAM:
        if (a->tparam_idx != b->tparam_idx || a->tmpl_def != b->tmpl_def ||
            a->tmpl_arg_count != b->tmpl_arg_count) return 0;
        for (i = 0u; i < a->tmpl_arg_count; ++i) {
            if (a->tmpl_args[i].kind != b->tmpl_args[i].kind) return 0;
            if (a->tmpl_args[i].kind == 0) {
                if (!wasmicc_cx_type_equal_unqual(a->tmpl_args[i].type, b->tmpl_args[i].type)) return 0;
            } else if (a->tmpl_args[i].kind == 1) {
                if (a->tmpl_args[i].val != b->tmpl_args[i].val ||
                    a->tmpl_args[i].tparam_idx != b->tmpl_args[i].tparam_idx) return 0;
            } else {
                if (a->tmpl_args[i].tmpl_def != b->tmpl_args[i].tmpl_def ||
                    a->tmpl_args[i].tparam_idx != b->tmpl_args[i].tparam_idx) return 0;
            }
        }
        return 1;
    case WASMICC_CX_STRUCT:
    case WASMICC_CX_UNION:
        return a->c_type == b->c_type;
    case WASMICC_CX_ENUM: /* every enum shares the C type of its integer type */
        return (a->unqual_self != NULL ? a->unqual_self : a) == (b->unqual_self != NULL ? b->unqual_self : b);
    case WASMICC_CX_FUNC:
        if (a->is_variadic != b->is_variadic || a->param_count != b->param_count) return 0;
        if (!wasmicc_cx_type_equal_unqual(a->ret, b->ret)) return 0;
        for (i = 0u; i < a->param_count; ++i) {
            if (!wasmicc_cx_type_equal_unqual(a->params[i], b->params[i])) return 0;
        }
        return 1;
    case WASMICC_CX_MEMPTR:
        return wasmicc_cx_type_equal_unqual(a->owner_class, b->owner_class) &&
               same_cv(a->pointee, b->pointee) && wasmicc_cx_type_equal_unqual(a->pointee, b->pointee);
    default:
        return 1;
    }
}

const wasmicc_cx_type *wasmicc_cx_type_promote(const wasmicc_cx_type *ty)
{
    if (ty == NULL) return wasmicc_cx_type_prim(WASMICC_CX_INT);
    if (ty->kind == WASMICC_CX_ENUM && ty->enum_underlying != NULL) {
        return ty->enum_promoted != NULL ? ty->enum_promoted : wasmicc_cx_type_promote(ty->enum_underlying);
    }
    if (ty->kind == WASMICC_CX_BOOL || ty->kind == WASMICC_CX_CHAR ||
        ty->kind == WASMICC_CX_SCHAR || ty->kind == WASMICC_CX_UCHAR ||
        ty->kind == WASMICC_CX_WCHAR || ty->kind == WASMICC_CX_CHAR16 ||
        ty->kind == WASMICC_CX_SHORT || ty->kind == WASMICC_CX_USHORT) {
        return wasmicc_cx_type_prim(WASMICC_CX_INT);
    }
    if (ty->kind == WASMICC_CX_CHAR32) return wasmicc_cx_type_prim(WASMICC_CX_UINT);
    return ty;
}

static int cx_int_rank(wasmicc_cx_type_kind k)
{
    switch (k) {
    case WASMICC_CX_INT:
    case WASMICC_CX_UINT:   return 1;
    case WASMICC_CX_LONG:
    case WASMICC_CX_ULONG:  return 2;
    case WASMICC_CX_LLONG:
    case WASMICC_CX_ULLONG: return 3;
    default:                return 0;
    }
}

const wasmicc_cx_type *wasmicc_cx_type_usual_arith(
    wasmicc_arena *arena, const wasmicc_cx_type *a, const wasmicc_cx_type *b)
{
    (void)arena;
    if (a == NULL) return b;
    if (b == NULL) return a;
    if (a->kind == WASMICC_CX_LDOUBLE || b->kind == WASMICC_CX_LDOUBLE) {
        return wasmicc_cx_type_prim(WASMICC_CX_LDOUBLE);
    }
    if (a->kind == WASMICC_CX_DOUBLE || b->kind == WASMICC_CX_DOUBLE) {
        return wasmicc_cx_type_prim(WASMICC_CX_DOUBLE);
    }
    if (a->kind == WASMICC_CX_FLOAT || b->kind == WASMICC_CX_FLOAT) {
        return wasmicc_cx_type_prim(WASMICC_CX_FLOAT);
    }
    a = wasmicc_cx_type_promote(a);
    b = wasmicc_cx_type_promote(b);
    if (a->kind == b->kind) return a;
    {
        int ra = cx_int_rank(a->kind);
        int rb = cx_int_rank(b->kind);
        int sa = wasmicc_cx_type_is_signed(a);
        int sb = wasmicc_cx_type_is_signed(b);
        if (sa == sb) {
            return ra >= rb ? a : b;
        }
        {
            const wasmicc_cx_type *u = sa ? b : a;
            const wasmicc_cx_type *s = sa ? a : b;
            int ru = cx_int_rank(u->kind);
            int rs = cx_int_rank(s->kind);
            if (ru >= rs) return u;
            if (s->c_type != NULL && u->c_type != NULL && s->c_type->size > u->c_type->size) {
                return s;
            }
            if (s->kind == WASMICC_CX_LONG) return wasmicc_cx_type_prim(WASMICC_CX_ULONG);
            if (s->kind == WASMICC_CX_LLONG) return wasmicc_cx_type_prim(WASMICC_CX_ULLONG);
            return wasmicc_cx_type_prim(WASMICC_CX_UINT);
        }
    }
}

const wasmicc_cx_type *wasmicc_cx_type_decay(wasmicc_arena *arena, const wasmicc_cx_type *ty)
{
    if (ty == NULL) return NULL;
    if (ty->kind == WASMICC_CX_ARRAY) {
        return wasmicc_cx_type_ptr(arena, ty->elem);
    }
    if (ty->kind == WASMICC_CX_FUNC) {
        return wasmicc_cx_type_ptr(arena, ty);
    }
    return ty;
}

int wasmicc_cx_can_convert_ptr(
    const wasmicc_cx_type *dst, const wasmicc_cx_type *src, int src_is_null_const)
{
    if (dst == NULL || dst->kind != WASMICC_CX_PTR) return 0;
    if (src_is_null_const) return 1;
    if (src == NULL || src->kind != WASMICC_CX_PTR) return 0;
    /* Cannot strip const/volatile qualifiers implicitly */
    if (src->pointee != NULL && dst->pointee != NULL) {
        if (src->pointee->is_const && !dst->pointee->is_const) return 0;
        if (src->pointee->is_volatile && !dst->pointee->is_volatile) return 0;
    }
    /* T* -> void* is allowed; void* -> T* is NOT allowed implicitly in C++ */
    if (dst->pointee != NULL && dst->pointee->kind == WASMICC_CX_VOID) return 1;
    if (src->pointee != NULL && src->pointee->kind == WASMICC_CX_VOID) return 0;
    if (wasmicc_cx_type_equal_unqual(dst->pointee, src->pointee)) return 1;
    {
        wasmicc_cx_access acc = WASMICC_CXACC_PUBLIC;
        if (wasmicc_cx_is_derived_from(src->pointee, dst->pointee, NULL, &acc) &&
            acc == WASMICC_CXACC_PUBLIC) {
            return 1;
        }
    }
    return 0;
}

const wasmicc_cx_type *wasmicc_cx_find_field_type(const wasmicc_cx_type *ty, const char *name)
{
    size_t i;
    if (ty != NULL && ty->unqual_self != NULL) ty = ty->unqual_self;
    if (ty == NULL || ty->c_type == NULL || name == NULL) return NULL;
    for (i = 0u; i < ty->c_type->field_count && i < ty->field_count; ++i) {
        const wasmicc_c_field *f = &ty->c_type->fields[i];
        if (f->name != NULL && strcmp(f->name, name) == 0) {
            return ty->field_types[i];
        }
        if (f->is_anon && ty->field_types[i] != NULL) {
            const wasmicc_cx_type *sub = wasmicc_cx_find_field_type(ty->field_types[i], name);
            if (sub != NULL) return sub;
        }
    }
    return NULL;
}

int wasmicc_cx_type_has_dtor(const wasmicc_cx_type *ty)
{
    if (ty == NULL) return 0;
    if (ty->kind == WASMICC_CX_ARRAY) return wasmicc_cx_type_has_dtor(ty->elem);
    if ((ty->kind == WASMICC_CX_STRUCT || ty->kind == WASMICC_CX_UNION) && ty->cls != NULL) {
        if (ty->cls->dtor_sym != NULL) return 1;
        if (ty->cls->base_class != NULL) return wasmicc_cx_type_has_dtor(ty->cls->base_class);
    }
    return 0;
}

wasmicc_cx_access wasmicc_cx_combine_access(
    wasmicc_cx_access base_inherit,
    wasmicc_cx_access mem_acc
)
{
    if (base_inherit == WASMICC_CXACC_PRIVATE) return WASMICC_CXACC_PRIVATE;
    if (base_inherit == WASMICC_CXACC_PROTECTED) {
        return mem_acc == WASMICC_CXACC_PRIVATE ? WASMICC_CXACC_PRIVATE : WASMICC_CXACC_PROTECTED;
    }
    return mem_acc;
}

int wasmicc_cx_is_derived_from(
    const wasmicc_cx_type *derived,
    const wasmicc_cx_type *base,
    uint32_t *out_offset,
    wasmicc_cx_access *out_access
)
{
    uint32_t off = 0u;
    wasmicc_cx_access acc = WASMICC_CXACC_PUBLIC;
    const wasmicc_cx_type *cur;
    if (derived != NULL && derived->unqual_self != NULL) derived = derived->unqual_self;
    if (base != NULL && base->unqual_self != NULL) base = base->unqual_self;
    if (derived == NULL || base == NULL) return 0;
    if (derived->kind != WASMICC_CX_STRUCT || base->kind != WASMICC_CX_STRUCT) return 0;
    if (derived->c_type != NULL && derived->c_type == base->c_type) {
        if (out_offset != NULL) *out_offset = 0u;
        if (out_access != NULL) *out_access = WASMICC_CXACC_PUBLIC;
        return 1;
    }
    cur = derived;
    while (cur != NULL && cur->cls != NULL && cur->cls->base_class != NULL) {
        const wasmicc_cx_type *b = cur->cls->base_class;
        if (b->unqual_self != NULL) b = b->unqual_self;
        off += cur->cls->base_offset;
        acc = wasmicc_cx_combine_access(cur->cls->base_access, acc);
        if (b == base || (b->c_type != NULL && b->c_type == base->c_type)) {
            if (out_offset != NULL) *out_offset = off;
            if (out_access != NULL) *out_access = acc;
            return 1;
        }
        cur = b;
    }
    return 0;
}
