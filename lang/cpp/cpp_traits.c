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
    TRAIT_IS_AGGREGATE,
    TRAIT_IS_STANDARD_LAYOUT,
    TRAIT_IS_LITERAL_TYPE,
    TRAIT_IS_TRIVIAL,
    TRAIT_IS_POD,
    TRAIT_IS_TRIVIALLY_COPYABLE,
    TRAIT_IS_TRIVIALLY_DESTRUCTIBLE,
    TRAIT_IS_TRIVIALLY_CONSTRUCTIBLE,
    TRAIT_IS_TRIVIALLY_ASSIGNABLE,
    TRAIT_IS_CONSTRUCTIBLE,
    TRAIT_IS_ASSIGNABLE,
    TRAIT_IS_DESTRUCTIBLE,
    TRAIT_HAS_VIRTUAL_DESTRUCTOR,
    TRAIT_HAS_UNIQUE_REPRESENTATIONS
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
    { "__is_aggregate", TRAIT_IS_AGGREGATE, 1u, 1u },
    { "__is_standard_layout", TRAIT_IS_STANDARD_LAYOUT, 1u, 1u },
    { "__is_literal_type", TRAIT_IS_LITERAL_TYPE, 1u, 1u },
    { "__is_trivial", TRAIT_IS_TRIVIAL, 1u, 1u },
    { "__is_pod", TRAIT_IS_POD, 1u, 1u },
    { "__is_trivially_copyable", TRAIT_IS_TRIVIALLY_COPYABLE, 1u, 1u },
    { "__is_trivially_destructible", TRAIT_IS_TRIVIALLY_DESTRUCTIBLE, 1u, 1u },
    { "__is_trivially_constructible", TRAIT_IS_TRIVIALLY_CONSTRUCTIBLE, 1u, 0u },
    { "__is_trivially_assignable", TRAIT_IS_TRIVIALLY_ASSIGNABLE, 2u, 2u },
    { "__is_constructible", TRAIT_IS_CONSTRUCTIBLE, 1u, 0u },
    { "__is_assignable", TRAIT_IS_ASSIGNABLE, 2u, 2u },
    { "__is_destructible", TRAIT_IS_DESTRUCTIBLE, 1u, 1u },
    { "__has_virtual_destructor", TRAIT_HAS_VIRTUAL_DESTRUCTOR, 1u, 1u },
    { "__has_unique_object_representations", TRAIT_HAS_UNIQUE_REPRESENTATIONS, 1u, 1u },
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
    const char *cur_func_name;
    cx_scope *scope;
    size_t mark;
} trial;

static void trial_enter(cx_parser *p, trial *t)
{
    t->cur_class = p->cur_class;
    t->cur_this_sym = p->cur_this_sym;
    t->cur_func_name = p->cur_func_name;
    t->scope = p->scope;
    t->mark = p->full_temp_count;
    cx_soft_enter(p, &t->soft, CXSOFT_SUBST);
    p->cur_class = NULL;
    p->cur_this_sym = NULL;
    p->cur_func_name = NULL;
    p->scope = p->global_scope;
    p->in_unevaluated++;
}

/* Puts everything back; returns 1 when the expression was valid. */
static int trial_leave(cx_parser *p, const trial *t)
{
    int failed = cx_soft_leave(p, &t->soft);
    p->in_unevaluated--;
    p->cur_class = t->cur_class;
    p->cur_this_sym = t->cur_this_sym;
    p->cur_func_name = t->cur_func_name;
    p->scope = t->scope;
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

static int class_is_destructible(const wasmicc_cx_type *t);

int cx_is_destructible_ty(const wasmicc_cx_type *t)
{
    int known;
    if (wasmicc_cx_type_is_ref(t)) return 1;
    if (!is_object_type(t)) return 0;
    while (t->kind == WASMICC_CX_ARRAY) t = t->elem;
    t = unqual(t);
    if (!cx_type_is_record(t) || t->cls == NULL) return 1;
    if (cx_known_fact(t, CXFACT_DESTRUCTIBLE, &known)) return known;
    return cx_keep_fact(t, CXFACT_DESTRUCTIBLE, class_is_destructible(t));
}

static int class_is_destructible(const wasmicc_cx_type *t)
{
    size_t i;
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

int cx_is_empty_ty(const wasmicc_cx_type *t)
{
    size_t k;
    if (t->kind != WASMICC_CX_STRUCT) return 0;
    if (t->cls == NULL) return t->field_count == 0u;
    if (t->cls->has_vtable) return 0;
    for (k = 0u; k < t->cls->member_count; ++k) {
        if (t->cls->members[k].kind == WASMICC_CXMEM_FIELD) return 0;
    }
    return t->cls->base_class == NULL || cx_is_empty_ty(unqual(t->cls->base_class));
}

static int is_base_of(cx_parser *p, const wasmicc_cx_type *base, const wasmicc_cx_type *derived)
{
    base = unqual(base);
    derived = unqual(derived);
    return base->kind == WASMICC_CX_STRUCT && derived->kind == WASMICC_CX_STRUCT &&
           (wasmicc_cx_type_equal_unqual(base, derived) || cx_is_derived(p, derived, base));
}

/* ---------- Triviality and layout ---------- */

/* Strips const, volatile and array bounds. */
static const wasmicc_cx_type *element_of(const wasmicc_cx_type *t)
{
    while (t->kind == WASMICC_CX_ARRAY) t = t->elem;
    return unqual(t);
}

static int has_class_info(const wasmicc_cx_type *t)
{
    return cx_type_is_record(t) && t->cls != NULL;
}

/* Says whether m is a data member that class t declares itself, not one named by "using". */
int cx_is_own_field(const wasmicc_cx_type *t, const wasmicc_cx_member *m)
{
    return m->kind == WASMICC_CXMEM_FIELD && m->type != NULL &&
           (m->owner_class == NULL || wasmicc_cx_type_equal_unqual(m->owner_class, t));
}

/* Says whether the program wrote the body of special member m. */
static int is_user_provided(const wasmicc_cx_member *m)
{
    return !m->is_defaulted && !m->is_deleted;
}

static int class_dies_trivially(const wasmicc_cx_type *t);

int cx_is_trivially_destructible_ty(const wasmicc_cx_type *t)
{
    int known;
    if (wasmicc_cx_type_is_ref(t)) return 1;
    if (!is_object_type(t)) return 0;
    t = element_of(t);
    if (!has_class_info(t)) return 1;
    if (cx_known_fact(t, CXFACT_PLAIN_DESTROY, &known)) return known;
    return cx_keep_fact(t, CXFACT_PLAIN_DESTROY, class_dies_trivially(t));
}

static int class_dies_trivially(const wasmicc_cx_type *t)
{
    size_t i;
    for (i = 0u; i < t->cls->member_count; ++i) {
        const wasmicc_cx_member *m = &t->cls->members[i];
        if (m->kind == WASMICC_CXMEM_DTOR && (is_user_provided(m) || m->is_deleted || m->is_virtual)) return 0;
        if (cx_is_own_field(t, m) && !cx_is_trivially_destructible_ty(m->type)) return 0;
    }
    if (t->cls->dtor_sym != NULL && t->cls->dtor_sym->is_virtual) return 0;
    return t->cls->base_class == NULL || cx_is_trivially_destructible_ty(t->cls->base_class);
}

static int class_copy_is_trivial(const wasmicc_cx_type *t, cx_special_op op, int is_move);

/* Says whether copying or moving a t by op only copies its bytes. */
int cx_copy_is_trivial(const wasmicc_cx_type *t, cx_special_op op)
{
    int is_move = op == CXOP_MOVE_INIT || op == CXOP_MOVE_ASSIGN, known;
    if (wasmicc_cx_type_is_ref(t)) return 1;
    if (t->is_const && is_move) return class_copy_is_trivial(element_of(t), op, 0);
    t = element_of(t);
    if (!has_class_info(t)) return 1;
    if (cx_known_fact(t, CXFACT_PLAIN_COPY + (int)op, &known)) return known;
    return cx_keep_fact(t, CXFACT_PLAIN_COPY + (int)op, class_copy_is_trivial(t, op, is_move));
}

static int class_copy_is_trivial(const wasmicc_cx_type *t, cx_special_op op, int is_move)
{
    const wasmicc_cx_member *m = NULL;
    size_t i;
    if (!has_class_info(t)) return 1;
    if (t->cls->has_vtable) return 0;
    if (is_move) m = cx_find_special(t, op, 1);
    if (m == NULL) m = cx_find_special(t, op, 0);
    if (m != NULL && !m->is_defaulted) return 0;
    for (i = 0u; i < t->cls->member_count; ++i) {
        const wasmicc_cx_member *f = &t->cls->members[i];
        if (cx_is_own_field(t, f) && !cx_copy_is_trivial(f->type, op)) return 0;
    }
    return t->cls->base_class == NULL || cx_copy_is_trivial(t->cls->base_class, op);
}

/* Finds the constructor that a class declares for no arguments, or NULL. */
static const wasmicc_cx_member *find_default_ctor(const wasmicc_cx_type *t)
{
    size_t i;
    for (i = 0u; i < t->cls->member_count; ++i) {
        const wasmicc_cx_member *m = &t->cls->members[i];
        if (m->kind != WASMICC_CXMEM_CTOR || m->type == NULL) continue;
        if (m->type->param_count == 0u ||
            (m->sym != NULL && m->sym->default_args != NULL && m->sym->default_args[0] != NULL)) {
            return m;
        }
    }
    return NULL;
}

static int class_default_is_trivial(const wasmicc_cx_type *t);

/* Says whether making a t without arguments runs no code; a deleted constructor counts as none. */
int cx_default_is_trivial(const wasmicc_cx_type *t)
{
    int known;
    t = element_of(t);
    if (!has_class_info(t)) return 1;
    if (cx_known_fact(t, CXFACT_PLAIN_DEFAULT, &known)) return known;
    return cx_keep_fact(t, CXFACT_PLAIN_DEFAULT, class_default_is_trivial(t));
}

static int class_default_is_trivial(const wasmicc_cx_type *t)
{
    const wasmicc_cx_member *ctor;
    size_t i;
    if (t->cls->has_vtable) return 0;
    ctor = find_default_ctor(t);
    if (ctor != NULL ? is_user_provided(ctor) : t->cls->has_user_ctor) return 0;
    for (i = 0u; i < t->cls->member_count; ++i) {
        const wasmicc_cx_member *m = &t->cls->members[i];
        if (cx_is_own_field(t, m) && (m->default_init != NULL || !cx_default_is_trivial(m->type))) return 0;
    }
    return t->cls->base_class == NULL || cx_default_is_trivial(t->cls->base_class);
}

static int class_is_trivially_copyable(const wasmicc_cx_type *t);

int cx_is_trivially_copyable_ty(const wasmicc_cx_type *t)
{
    int known;
    if (wasmicc_cx_type_is_ref(t) || t->kind == WASMICC_CX_VOID || t->kind == WASMICC_CX_FUNC) return 0;
    t = element_of(t);
    if (!has_class_info(t)) return 1;
    if (cx_known_fact(t, CXFACT_TRIVIALLY_COPYABLE, &known)) return known;
    return cx_keep_fact(t, CXFACT_TRIVIALLY_COPYABLE, class_is_trivially_copyable(t));
}

static int class_is_trivially_copyable(const wasmicc_cx_type *t)
{
    static const cx_special_op ops[] = { CXOP_COPY_INIT, CXOP_MOVE_INIT, CXOP_COPY_ASSIGN, CXOP_MOVE_ASSIGN };
    size_t i;
    if (t->cls->has_vtable || !cx_is_trivially_destructible_ty(t)) return 0;
    for (i = 0u; i < 4u; ++i) {
        int is_move = ops[i] == CXOP_MOVE_INIT || ops[i] == CXOP_MOVE_ASSIGN;
        const wasmicc_cx_member *m = cx_find_special(t, ops[i], is_move);
        if (m != NULL && is_user_provided(m)) return 0;
    }
    for (i = 0u; i < t->cls->member_count; ++i) {
        const wasmicc_cx_member *m = &t->cls->members[i];
        if (cx_is_own_field(t, m) && !wasmicc_cx_type_is_ref(m->type) && !cx_is_trivially_copyable_ty(m->type)) return 0;
    }
    return t->cls->base_class == NULL || cx_is_trivially_copyable_ty(t->cls->base_class);
}

/* Says whether t declares data members itself. */
static int has_own_fields(const wasmicc_cx_type *t)
{
    size_t i;
    for (i = 0u; i < t->cls->member_count; ++i) {
        if (cx_is_own_field(t, &t->cls->members[i])) return 1;
    }
    return 0;
}

/* Says whether t is a reference or a constant that would be left without a value. */
int cx_needs_value(const wasmicc_cx_type *t)
{
    if (wasmicc_cx_type_is_ref(t)) return 1;
    while (t->kind == WASMICC_CX_ARRAY && !t->is_const) t = t->elem;
    if (!t->is_const) return 0;
    t = element_of(t);
    return !has_class_info(t) || (has_own_fields(t) && cx_default_is_trivial(t));
}

static int is_trivial(const wasmicc_cx_type *t)
{
    return cx_is_trivially_copyable_ty(t) && cx_default_is_trivial(t);
}

/* Says whether t is an array, or a class whose members are initialised in order by a braced list. */
int cx_is_aggregate_ty(const wasmicc_cx_type *t)
{
    size_t i;
    if (t == NULL) return 0;
    if (t->kind == WASMICC_CX_ARRAY) return 1;
    t = unqual(t);
    if (!cx_type_is_record(t)) return 0;
    if (t->cls == NULL) return 1;
    if (t->cls->has_vtable || (t->cls->base_class != NULL && t->cls->base_access != WASMICC_CXACC_PUBLIC)) return 0;
    for (i = 0u; i < t->cls->member_count; ++i) {
        const wasmicc_cx_member *m = &t->cls->members[i];
        if (m->kind == WASMICC_CXMEM_CTOR && m->sym != NULL && (is_user_provided(m) || m->is_explicit)) return 0;
        if (m->kind == WASMICC_CXMEM_TEMPLATE && m->tmpl_def != NULL && ((cx_template_def *)m->tmpl_def)->is_ctor) return 0;
        if (cx_is_own_field(t, m) && m->access != WASMICC_CXACC_PUBLIC) return 0;
    }
    return 1;
}

/* Says whether an object of class t begins with one of type base. */
static int starts_with(const wasmicc_cx_type *t, const wasmicc_cx_type *base)
{
    size_t i;
    t = element_of(t);
    if (!has_class_info(t)) return 0;
    if (wasmicc_cx_type_equal_unqual(t, base)) return 1;
    for (i = 0u; i < t->cls->member_count; ++i) {
        const wasmicc_cx_member *m = &t->cls->members[i];
        if (!cx_is_own_field(t, m)) continue;
        if (starts_with(m->type, base)) return 1;
        if (t->kind != WASMICC_CX_UNION) return 0;
    }
    return t->cls->base_class != NULL && starts_with(t->cls->base_class, base);
}

/* Says whether an object of type t begins with an object of base or of one of its bases. */
int cx_shares_first(const wasmicc_cx_type *t, const wasmicc_cx_type *base)
{
    for (; base != NULL; base = unqual(base)->cls->base_class) {
        if (starts_with(t, unqual(base))) return 1;
    }
    return 0;
}

static int class_has_standard_layout(const wasmicc_cx_type *t);

static int is_standard_layout(const wasmicc_cx_type *t)
{
    int known;
    if (wasmicc_cx_type_is_ref(t) || t->kind == WASMICC_CX_VOID || t->kind == WASMICC_CX_FUNC) return 0;
    t = element_of(t);
    if (!has_class_info(t)) return 1;
    if (cx_known_fact(t, CXFACT_STANDARD_LAYOUT, &known)) return known;
    return cx_keep_fact(t, CXFACT_STANDARD_LAYOUT, class_has_standard_layout(t));
}

static int class_has_standard_layout(const wasmicc_cx_type *t)
{
    const wasmicc_cx_member *first = NULL;
    const wasmicc_cx_type *b;
    size_t i;
    if (t->cls->has_vtable) return 0;
    for (i = 0u; i < t->cls->member_count; ++i) {
        const wasmicc_cx_member *m = &t->cls->members[i];
        if (!cx_is_own_field(t, m)) continue;
        if (!is_standard_layout(m->type) || (first != NULL && first->access != m->access)) return 0;
        if (first == NULL) first = m;
    }
    for (b = t->cls->base_class; b != NULL; b = unqual(b)->cls->base_class) {
        if (first != NULL && has_own_fields(unqual(b))) return 0;
    }
    if (first != NULL && t->cls->base_class != NULL && cx_shares_first(first->type, t->cls->base_class)) return 0;
    return t->cls->base_class == NULL || is_standard_layout(t->cls->base_class);
}

int cx_is_pod_ty(const wasmicc_cx_type *t)
{
    return is_trivial(t) && is_standard_layout(t);
}

static int has_constexpr_ctor(const wasmicc_cx_type *t);

/* Says whether the generated default constructor of t gives every member a constant value. */
static int default_is_constexpr(const wasmicc_cx_type *t)
{
    size_t i, inits = 0u;
    for (i = 0u; i < t->cls->member_count; ++i) {
        const wasmicc_cx_member *m = &t->cls->members[i];
        const wasmicc_cx_type *e;
        if (!cx_is_own_field(t, m)) continue;
        e = element_of(m->type);
        if (m->default_init != NULL) inits++;
        else if (t->kind != WASMICC_CX_UNION && (!has_class_info(e) || !has_constexpr_ctor(e))) return 0;
    }
    if (t->kind == WASMICC_CX_UNION) return inits > 0u || !has_own_fields(t);
    return t->cls->base_class == NULL || has_constexpr_ctor(unqual(t->cls->base_class));
}

static int class_has_constexpr_ctor(const wasmicc_cx_type *t);

/* Says whether t has a constexpr constructor that is not a copy or a move. */
static int has_constexpr_ctor(const wasmicc_cx_type *t)
{
    int known;
    if (cx_known_fact(t, CXFACT_CONSTEXPR_CTOR, &known)) return known;
    return cx_keep_fact(t, CXFACT_CONSTEXPR_CTOR, class_has_constexpr_ctor(t));
}

static int class_has_constexpr_ctor(const wasmicc_cx_type *t)
{
    const wasmicc_cx_member *def = find_default_ctor(t);
    size_t i;
    for (i = 0u; i < t->cls->member_count; ++i) {
        const wasmicc_cx_member *m = &t->cls->members[i];
        if (m->kind == WASMICC_CXMEM_TEMPLATE && m->tmpl_def != NULL && ((cx_template_def *)m->tmpl_def)->is_ctor &&
            ((cx_template_def *)m->tmpl_def)->is_constexpr) {
            return 1;
        }
        if (m->kind != WASMICC_CXMEM_CTOR || m->sym == NULL || !m->sym->is_constexpr) continue;
        if (m->type->param_count != 1u ||
            !wasmicc_cx_type_equal_unqual(wasmicc_cx_type_strip_ref(m->type->params[0]), t)) {
            return 1;
        }
    }
    return (def != NULL ? def->is_defaulted && !def->is_deleted : !t->cls->has_user_ctor) && default_is_constexpr(t);
}

static int class_is_literal(const wasmicc_cx_type *t);

static int is_literal(const wasmicc_cx_type *t)
{
    int known;
    if (wasmicc_cx_type_is_ref(t) || t->kind == WASMICC_CX_VOID) return 1;
    if (t->kind == WASMICC_CX_FUNC) return 0;
    t = element_of(t);
    if (!has_class_info(t)) return 1;
    if (cx_known_fact(t, CXFACT_LITERAL, &known)) return known;
    return cx_keep_fact(t, CXFACT_LITERAL, class_is_literal(t));
}

static int class_is_literal(const wasmicc_cx_type *t)
{
    size_t i, literal = 0u, other = 0u;
    if (!cx_is_trivially_destructible_ty(t)) return 0;
    if (t->cls->base_class != NULL && !is_literal(t->cls->base_class)) return 0;
    for (i = 0u; i < t->cls->member_count; ++i) {
        const wasmicc_cx_member *m = &t->cls->members[i];
        if (!cx_is_own_field(t, m)) continue;
        if (!m->type->is_volatile && is_literal(m->type)) literal++;
        else other++;
    }
    if (other > 0u && (t->kind != WASMICC_CX_UNION || literal == 0u)) return 0;
    return cx_is_aggregate_ty(t) || t->cls->is_lambda || cx_default_is_trivial(t) || has_constexpr_ctor(t);
}

static int class_has_unique_bytes(const wasmicc_cx_type *t);

/* Says whether equal values of t always have equal bytes: no padding and no floating-point parts. */
static int has_unique_bytes(const wasmicc_cx_type *t)
{
    int known;
    if (!is_object_type(t) || wasmicc_cx_type_is_ref(t)) return 0;
    t = element_of(t);
    if (!cx_type_is_record(t)) return !wasmicc_cx_type_is_float(t) && t->kind != WASMICC_CX_NULLPTR;
    if (cx_known_fact(t, CXFACT_UNIQUE_BYTES, &known)) return known;
    return cx_keep_fact(t, CXFACT_UNIQUE_BYTES, class_has_unique_bytes(t));
}

static int class_has_unique_bytes(const wasmicc_cx_type *t)
{
    uint64_t bits = 0u;
    size_t i;
    if (t->c_type == NULL || !cx_is_trivially_copyable_ty(t)) return 0;
    for (i = 0u; i < t->field_count; ++i) {
        const wasmicc_c_field *f = &t->c_type->fields[i];
        uint64_t part;
        if (f->name == NULL && !f->is_anon) continue;
        if (f->name != NULL && strcmp(f->name, "__base") == 0) {
            if (!cx_is_empty_ty(unqual(t->cls->base_class)) && !has_unique_bytes(t->cls->base_class)) return 0;
            bits = (uint64_t)t->cls->base_data_size * 8u;
            continue;
        }
        if (t->field_types[i] == NULL ||
            (!wasmicc_cx_type_is_ref(t->field_types[i]) && !has_unique_bytes(t->field_types[i]))) {
            return 0;
        }
        part = f->is_bitfield ? f->bit_width : (uint64_t)t->field_types[i]->c_type->size * 8u;
        if (t->kind == WASMICC_CX_UNION && part != (uint64_t)t->c_type->size * 8u) return 0;
        bits = t->kind == WASMICC_CX_UNION ? part : bits + part;
    }
    return bits == (uint64_t)t->c_type->size * 8u;
}

/* Says whether a t made from one value of type from is that value or its base, not a conversion. */
static int takes_same(cx_parser *p, const wasmicc_cx_type *t, const wasmicc_cx_type *from)
{
    from = unqual(wasmicc_cx_type_strip_ref(from));
    t = unqual(wasmicc_cx_type_strip_ref(t));
    if (!cx_type_is_record(from) && !cx_type_is_record(t)) return 1;
    return cx_type_is_record(from) && cx_type_is_record(t) &&
           (wasmicc_cx_type_equal_unqual(from, t) || cx_is_derived(p, from, t));
}

/* Says whether "T t(args...)" is valid and runs no function the program wrote. */
static int is_trivially_constructible(cx_parser *p, const type_list *types, wasmicc_span sp)
{
    const wasmicc_cx_type *ty = types->v[0];
    wasmicc_cx_expr *arg, **args = &arg;
    size_t acnt = 1u;
    wasmicc_cx_member *m;
    trial t;
    if (!is_constructible(p, types, sp) || !cx_is_trivially_destructible_ty(ty)) return 0;
    if (types->cnt == 1u) return cx_default_is_trivial(ty);
    if (types->cnt > 2u || !takes_same(p, ty, types->v[1])) return 0;
    if (!has_class_info(unqual(ty))) return 1;
    arg = declval_of(p, types->v[1], sp);
    trial_enter(p, &t);
    m = cx_select_class_ctor(p, ty, &args, &acnt, sp);
    if (!trial_leave(p, &t)) return 0;
    if (m == NULL) return cx_copy_is_trivial(ty, CXOP_COPY_INIT);
    return m->is_defaulted && cx_copy_is_trivial(ty, m->type->params[0]->kind == WASMICC_CX_RREF ? CXOP_MOVE_INIT : CXOP_COPY_INIT);
}

/* Finds the function that expression e calls, or NULL. */
static const wasmicc_cx_sym *called_fn(const wasmicc_cx_expr *e)
{
    while (e != NULL) {
        switch (e->kind) {
        case WASMICC_CXEXPR_CAST:      e = e->as.cast.expr; break;
        case WASMICC_CXEXPR_UNARY:     e = e->as.unary.operand; break;
        case WASMICC_CXEXPR_STMT_EXPR: e = e->as.stmt_expr.value; break;
        case WASMICC_CXEXPR_CALL:
            e = e->as.call.callee;
            return e != NULL && e->kind == WASMICC_CXEXPR_IDENT ? e->as.ident.sym : NULL;
        default:
            return NULL;
        }
    }
    return NULL;
}

/* Says whether the assignment is valid and runs no function the program wrote. */
static int is_trivially_assignable(
    cx_parser *p, const wasmicc_cx_type *to, const wasmicc_cx_type *from, wasmicc_span sp)
{
    const wasmicc_cx_type *ty = unqual(wasmicc_cx_type_strip_ref(to));
    const wasmicc_cx_sym *fn;
    trial t;
    size_t i;
    if (!is_assignable(p, to, from, sp) || !takes_same(p, to, from)) return 0;
    if (!has_class_info(ty)) return 1;
    trial_enter(p, &t);
    fn = called_fn(cx_build_assign(p, WASMICC_CBIN_ASSIGN, declval_of(p, to, sp), declval_of(p, from, sp), sp));
    if (!trial_leave(p, &t)) return 0;
    if (fn == NULL) return cx_copy_is_trivial(ty, CXOP_COPY_ASSIGN);
    for (i = 0u; i < ty->cls->member_count; ++i) {
        const wasmicc_cx_member *m = &ty->cls->members[i];
        if (m->kind != WASMICC_CXMEM_METHOD || m->sym != fn) continue;
        return m->is_defaulted &&
               cx_copy_is_trivial(ty, m->type->params[0]->kind == WASMICC_CX_RREF ? CXOP_MOVE_ASSIGN : CXOP_COPY_ASSIGN);
    }
    return 0;
}

static int eval_trait(cx_parser *p, trait_id id, const type_list *types, wasmicc_span sp)
{
    const wasmicc_cx_type *t = types->v[0], *u = unqual(t);
    switch (id) {
    case TRAIT_IS_SAME:                   return cx_type_strict_equal(t, types->v[1]);
    case TRAIT_IS_BASE_OF:                return is_base_of(p, t, types->v[1]);
    case TRAIT_IS_CONVERTIBLE:            return is_convertible(p, t, types->v[1], sp);
    case TRAIT_IS_CLASS:                  return u->kind == WASMICC_CX_STRUCT;
    case TRAIT_IS_UNION:                  return u->kind == WASMICC_CX_UNION;
    case TRAIT_IS_ENUM:                   return u->kind == WASMICC_CX_ENUM;
    case TRAIT_IS_EMPTY:                  return cx_is_empty_ty(u);
    case TRAIT_IS_POLYMORPHIC:            return u->cls != NULL && u->cls->has_vtable;
    case TRAIT_IS_ABSTRACT:               return u->cls != NULL && u->cls->is_abstract;
    case TRAIT_IS_FINAL:                  return u->cls != NULL && u->cls->is_final;
    case TRAIT_IS_AGGREGATE:              return cx_is_aggregate_ty(t) && !(u->cls != NULL && u->cls->is_lambda);
    case TRAIT_IS_STANDARD_LAYOUT:        return is_standard_layout(t);
    case TRAIT_IS_LITERAL_TYPE:           return is_literal(t);
    case TRAIT_IS_TRIVIAL:                return is_trivial(t);
    case TRAIT_IS_POD:                    return cx_is_pod_ty(t);
    case TRAIT_IS_TRIVIALLY_COPYABLE:     return cx_is_trivially_copyable_ty(t);
    case TRAIT_IS_TRIVIALLY_DESTRUCTIBLE: return cx_is_destructible_ty(t) && cx_is_trivially_destructible_ty(t);
    case TRAIT_IS_TRIVIALLY_CONSTRUCTIBLE: return is_trivially_constructible(p, types, sp);
    case TRAIT_IS_TRIVIALLY_ASSIGNABLE:   return is_trivially_assignable(p, t, types->v[1], sp);
    case TRAIT_IS_CONSTRUCTIBLE:          return is_constructible(p, types, sp);
    case TRAIT_IS_ASSIGNABLE:             return is_assignable(p, t, types->v[1], sp);
    case TRAIT_IS_DESTRUCTIBLE:           return cx_is_destructible_ty(t);
    case TRAIT_HAS_VIRTUAL_DESTRUCTOR:
        return u->cls != NULL && u->cls->dtor_sym != NULL && u->cls->dtor_sym->is_virtual;
    case TRAIT_HAS_UNIQUE_REPRESENTATIONS: return has_unique_bytes(t);
    }
    return 0;
}

/* ---------- Parsing ---------- */

static void add_type(cx_parser *p, type_list *l)
{
    const wasmicc_cx_type *t;
    t = cx_parse_typename(p);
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
    if (t->kind != WASMICC_TOK_IDENT || (strncmp(t->text, "__is_", 5u) != 0 && strncmp(t->text, "__has_", 6u) != 0)) {
        return NULL;
    }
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
        size_t i;
        int needs_body = info->id != TRAIT_IS_SAME && info->id != TRAIT_IS_CLASS &&
                         info->id != TRAIT_IS_UNION && info->id != TRAIT_IS_ENUM;
        for (i = 0u; needs_body && i < types.cnt; ++i) {
            cx_complete_class(p, wasmicc_cx_type_strip_ref(types.v[i]), t->span);
        }
        res = eval_trait(p, info->id, &types, t->span);
    }
    return cx_int_lit(p, res ? 1 : 0, wasmicc_cx_type_prim(WASMICC_CX_BOOL), t->span);
}
