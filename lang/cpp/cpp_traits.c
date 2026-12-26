/* The built-in type traits that <type_traits> is made from. */
#include "cpp_internal.h"

#include <string.h>

typedef enum trait_id {
    TRAIT_IS_SAME,
    TRAIT_IS_BASE_OF,
    TRAIT_IS_CONVERTIBLE,
    TRAIT_IS_CLASS,
    TRAIT_IS_UNION,
    TRAIT_IS_ENUM,
    TRAIT_IS_EMPTY,
    TRAIT_IS_POLYMORPHIC,
    TRAIT_IS_ABSTRACT,
    TRAIT_IS_FINAL,
    TRAIT_IS_TRIVIALLY_COPYABLE,
    TRAIT_IS_TRIVIALLY_DESTRUCTIBLE,
    TRAIT_IS_CONSTRUCTIBLE,
    TRAIT_IS_ASSIGNABLE,
    TRAIT_IS_DESTRUCTIBLE
} trait_id;

typedef struct trait_info {
    const char *name;
    trait_id id;
    size_t min_args;
    size_t max_args; /* 0: any number */
} trait_info;

static const trait_info traits[] = {
    { "__is_same", TRAIT_IS_SAME, 2u, 2u },
    { "__is_base_of", TRAIT_IS_BASE_OF, 2u, 2u },
    { "__is_convertible", TRAIT_IS_CONVERTIBLE, 2u, 2u },
    { "__is_convertible_to", TRAIT_IS_CONVERTIBLE, 2u, 2u },
    { "__is_class", TRAIT_IS_CLASS, 1u, 1u },
    { "__is_union", TRAIT_IS_UNION, 1u, 1u },
    { "__is_enum", TRAIT_IS_ENUM, 1u, 1u },
    { "__is_empty", TRAIT_IS_EMPTY, 1u, 1u },
    { "__is_polymorphic", TRAIT_IS_POLYMORPHIC, 1u, 1u },
    { "__is_abstract", TRAIT_IS_ABSTRACT, 1u, 1u },
    { "__is_final", TRAIT_IS_FINAL, 1u, 1u },
    { "__is_trivially_copyable", TRAIT_IS_TRIVIALLY_COPYABLE, 1u, 1u },
    { "__is_trivially_destructible", TRAIT_IS_TRIVIALLY_DESTRUCTIBLE, 1u, 1u },
    { "__is_constructible", TRAIT_IS_CONSTRUCTIBLE, 1u, 0u },
    { "__is_assignable", TRAIT_IS_ASSIGNABLE, 2u, 2u },
    { "__is_destructible", TRAIT_IS_DESTRUCTIBLE, 1u, 1u },
};

typedef struct type_list {
    const wasmicc_cx_type **v;
    size_t cnt;
    size_t cap;
} type_list;

/* ---------- Trial expressions ---------- */

/* Makes a value like std::declval<ty>(), for checks that never run; NULL for void. */
static wasmicc_cx_expr *declval_of(cx_parser *p, const wasmicc_cx_type *ty, wasmicc_span sp)
{
    const wasmicc_cx_type *obj = wasmicc_cx_type_strip_ref(ty);
    wasmicc_cx_expr *e;
    if (obj->kind == WASMICC_CX_VOID) return NULL;
    e = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
    e->as.unary.op = WASMICC_CUNOP_DEREF;
    e->as.unary.operand = cx_ident_of(p, cx_new_local(p, "_val", wasmicc_cx_type_ptr(p->arena, obj)), sp);
    e->type = obj;
    if (ty->kind != WASMICC_CX_LREF && obj->kind != WASMICC_CX_FUNC) e->is_xvalue = 1;
    return e;
}

/* State saved while a check tries an expression as code outside every class. */
typedef struct trial {
    cx_soft_ctx soft;
    const wasmicc_cx_type *cur_class;
    wasmicc_cx_sym *cur_this_sym;
    size_t mark;
} trial;

static void trial_enter(cx_parser *p, trial *t)
{
    t->cur_class = p->cur_class;
    t->cur_this_sym = p->cur_this_sym;
    t->mark = p->full_temp_count;
    cx_soft_enter(p, &t->soft, CXSOFT_SUBST);
    p->cur_class = NULL;
    p->cur_this_sym = NULL;
    p->in_unevaluated++;
}

/* Puts everything back; returns 1 when the expression was valid. */
static int trial_leave(cx_parser *p, const trial *t)
{
    int failed = cx_soft_leave(p, &t->soft);
    p->in_unevaluated--;
    p->cur_class = t->cur_class;
    p->cur_this_sym = t->cur_this_sym;
    p->full_temp_count = t->mark;
    return !failed;
}

/* ---------- Checks ---------- */

static const wasmicc_cx_type *unqual(const wasmicc_cx_type *t)
{
    return t->unqual_self != NULL ? t->unqual_self : t;
}

static int is_object_type(const wasmicc_cx_type *t)
{
    return t->kind != WASMICC_CX_VOID && t->kind != WASMICC_CX_FUNC &&
           !(t->kind == WASMICC_CX_ARRAY && t->array_len == 0u);
}

int cx_is_destructible_ty(const wasmicc_cx_type *t)
{
    size_t i;
    if (wasmicc_cx_type_is_ref(t)) return 1;
    if (!is_object_type(t)) return 0;
    while (t->kind == WASMICC_CX_ARRAY) t = t->elem;
    t = unqual(t);
    if (!cx_type_is_record(t) || t->cls == NULL) return 1;
    for (i = 0u; i < t->cls->member_count; ++i) {
        const wasmicc_cx_member *m = &t->cls->members[i];
        if (m->kind == WASMICC_CXMEM_DTOR && (m->is_deleted || m->access != WASMICC_CXACC_PUBLIC)) return 0;
        if (m->kind == WASMICC_CXMEM_FIELD && m->type != NULL && !cx_is_destructible_ty(m->type)) return 0;
    }
    return t->cls->base_class == NULL || cx_is_destructible_ty(t->cls->base_class);
}

/* Says whether "T t(args...)" is valid; types holds T and then the types of the arguments. */
static int is_constructible(cx_parser *p, const type_list *types, wasmicc_span sp)
{
    const wasmicc_cx_type *ty = types->v[0];
    size_t acnt = types->cnt - 1u, i, cnt = 0u, cap = 0u;
    wasmicc_cx_expr **args = (wasmicc_cx_expr **)wasmicc_arena_calloc(p->arena, types->cnt, sizeof(wasmicc_cx_expr *));
    wasmicc_cx_stmt **stmts = NULL;
    cx_stmt_list out;
    trial t;
    if (!cx_is_destructible_ty(ty)) return 0;
    if (ty->kind == WASMICC_CX_ARRAY && acnt > 0u) return 0;
    if (cx_type_is_record(ty) && ty->cls != NULL && ty->cls->is_abstract) return 0;
    for (i = 0u; i < acnt; ++i) {
        args[i] = declval_of(p, types->v[i + 1u], sp);
        if (args[i] == NULL) return 0;
    }
    if (wasmicc_cx_type_is_ref(ty)) return acnt == 1u && cx_can_convert(p, args[0], ty);
    out.stmts = &stmts;
    out.cnt = &cnt;
    out.cap = &cap;
    trial_enter(p, &t);
    cx_init_object(p, &out, cx_ident_of(p, cx_new_local(p, "_obj", ty), sp), args, acnt, CXINIT_DIRECT, sp);
    return trial_leave(p, &t);
}

/* Says whether "declval<to>() = declval<from>()" is valid. */
static int is_assignable(
    cx_parser *p, const wasmicc_cx_type *to, const wasmicc_cx_type *from, wasmicc_span sp)
{
    wasmicc_cx_expr *lhs = declval_of(p, to, sp), *rhs = declval_of(p, from, sp);
    trial t;
    if (lhs == NULL || rhs == NULL) return 0;
    if (!cx_type_is_record(lhs->type) &&
        (lhs->is_xvalue || lhs->type->is_const || !is_object_type(lhs->type) || lhs->type->kind == WASMICC_CX_ARRAY)) {
        return 0;
    }
    trial_enter(p, &t);
    (void)cx_build_assign(p, WASMICC_CBIN_ASSIGN, lhs, rhs, sp);
    return trial_leave(p, &t);
}

/* Says whether a function returning to could return declval<from>(). */
static int is_convertible(cx_parser *p, const wasmicc_cx_type *from, const wasmicc_cx_type *to, wasmicc_span sp)
{
    wasmicc_cx_expr *e = declval_of(p, from, sp);
    trial t;
    int ok;
    if (to->kind == WASMICC_CX_VOID) return e == NULL;
    if (e == NULL || to->kind == WASMICC_CX_FUNC || to->kind == WASMICC_CX_ARRAY) return 0;
    if (cx_type_is_record(to) && to->cls != NULL && to->cls->is_abstract) return 0;
    if (!cx_is_destructible_ty(to)) return 0;
    if (!cx_type_is_record(to) || to->cls == NULL) return cx_can_convert(p, e, to);
    if (!cx_can_convert(p, e, to)) return 0;
    trial_enter(p, &t);
    (void)cx_make_object(p, to, &e, 1u, CXINIT_COPY, sp);
    ok = trial_leave(p, &t);
    return ok;
}

static int is_empty(const wasmicc_cx_type *t)
{
    size_t k;
    if (t->kind != WASMICC_CX_STRUCT) return 0;
    if (t->cls == NULL) return t->field_count == 0u;
    if (t->cls->has_vtable) return 0;
    for (k = 0u; k < t->cls->member_count; ++k) {
        if (t->cls->members[k].kind == WASMICC_CXMEM_FIELD) return 0;
    }
    return t->cls->base_class == NULL || is_empty(unqual(t->cls->base_class));
}

static int is_base_of(const wasmicc_cx_type *base, const wasmicc_cx_type *derived)
{
    base = unqual(base);
    derived = unqual(derived);
    return base->kind == WASMICC_CX_STRUCT && derived->kind == WASMICC_CX_STRUCT &&
           (wasmicc_cx_type_equal_unqual(base, derived) || cx_is_derived(derived, base));
}

static int eval_trait(cx_parser *p, trait_id id, const type_list *types, wasmicc_span sp)
{
    const wasmicc_cx_type *t = types->v[0], *u = unqual(t);
    switch (id) {
    case TRAIT_IS_SAME:                   return cx_type_strict_equal(t, types->v[1]);
    case TRAIT_IS_BASE_OF:                return is_base_of(t, types->v[1]);
    case TRAIT_IS_CONVERTIBLE:            return is_convertible(p, t, types->v[1], sp);
    case TRAIT_IS_CLASS:                  return u->kind == WASMICC_CX_STRUCT;
    case TRAIT_IS_UNION:                  return u->kind == WASMICC_CX_UNION;
    case TRAIT_IS_ENUM:                   return u->kind == WASMICC_CX_ENUM;
    case TRAIT_IS_EMPTY:                  return is_empty(u);
    case TRAIT_IS_POLYMORPHIC:            return u->cls != NULL && u->cls->has_vtable;
    case TRAIT_IS_ABSTRACT:               return u->cls != NULL && u->cls->is_abstract;
    case TRAIT_IS_FINAL:                  return u->cls != NULL && u->cls->is_final;
    case TRAIT_IS_TRIVIALLY_COPYABLE:     return cx_is_trivially_copyable_ty(t);
    case TRAIT_IS_TRIVIALLY_DESTRUCTIBLE: return cx_is_trivially_destructible_ty(t);
    case TRAIT_IS_CONSTRUCTIBLE:          return is_constructible(p, types, sp);
    case TRAIT_IS_ASSIGNABLE:             return is_assignable(p, t, types->v[1], sp);
    case TRAIT_IS_DESTRUCTIBLE:           return cx_is_destructible_ty(t);
    }
    return 0;
}

/* ---------- Parsing ---------- */

static void add_type(cx_parser *p, type_list *l)
{
    const wasmicc_cx_type *t = cx_parse_typename(p);
    if (t == NULL) return;
    if (l->cnt == l->cap) {
        size_t nc = l->cap == 0u ? 4u : l->cap * 2u;
        const wasmicc_cx_type **nv = (const wasmicc_cx_type **)wasmicc_arena_alloc(p->arena, nc * sizeof(*nv));
        if (l->cnt > 0u) memcpy(nv, l->v, l->cnt * sizeof(*nv));
        l->v = nv;
        l->cap = nc;
    }
    l->v[l->cnt++] = t;
}

/* Parses the types up to ')', expanding packs; returns 0 when some are still unknown. */
static int parse_types(cx_parser *p, type_list *l)
{
    int known = 1;
    do {
        size_t start = p->pos, n = 0u, i, end;
        int half = 0;
        end = cx_skip_tmpl_arg(p, start, &half);
        if (cx_range_is_dependent(p, start, end)) known = 0;
        if (end == start || p->toks[end - 1u].kind != WASMICC_TOK_PUNCT ||
            p->toks[end - 1u].subkind != WASMICC_CPPPUNCT_ELLIPSIS) {
            add_type(p, l);
            continue;
        }
        if (cx_find_pack_len_in_range(p, start, end - 1u, &n)) {
            int saved = p->pack_elem_cursor;
            for (i = 0u; i < n; ++i) {
                p->pos = start;
                p->pack_elem_cursor = (int)i;
                add_type(p, l);
            }
            p->pack_elem_cursor = saved;
        } else {
            known = 0;
        }
        p->pos = end;
    } while (cx_match_punct(p, WASMICC_CPPPUNCT_COMMA));
    return known;
}

/* Parses a built-in type trait, as in __is_same(T, U); NULL when the next token is not one. */
wasmicc_cx_expr *cx_parse_type_trait(cx_parser *p)
{
    const wasmicc_tok *t = cx_peek(p);
    const trait_info *info = NULL;
    type_list types = { NULL, 0u, 0u };
    size_t i;
    int known, res = 0;
    if (t->kind != WASMICC_TOK_IDENT || strncmp(t->text, "__is_", 5u) != 0) return NULL;
    for (i = 0u; i < sizeof(traits) / sizeof(traits[0]) && info == NULL; ++i) {
        if (strcmp(traits[i].name, t->text) == 0) info = &traits[i];
    }
    if (info == NULL) return NULL;
    cx_advance(p);
    cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
    known = parse_types(p, &types);
    cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
    if (known && (types.cnt < info->min_args || (info->max_args != 0u && types.cnt > info->max_args))) {
        cx_error_at(p, t->span, "wrong number of types for this type trait", NULL);
    } else if (known) {
        res = eval_trait(p, info->id, &types, t->span);
    }
    return cx_int_lit(p, res ? 1 : 0, wasmicc_cx_type_prim(WASMICC_CX_BOOL), t->span);
}
