/* Overload resolution, implicit conversions and overloaded operators. */
#include "cpp_internal.h"

#include <string.h>

typedef struct cx_ics {
    cx_ics_rank_fwd rank;
    int sub;
    int by_const_ref;        /* a new value would bind to const T &, which T && beats */
    int from_null;           /* a null pointer constant becomes a pointer */
    int to_list;             /* a braced list becomes a std::initializer_list, which beats all other types */
    wasmicc_cx_sym *user_fn;
    int user_is_ctor;
    int by_explicit;         /* only an explicit constructor takes the braced list, which is worse than any other */
} cx_ics;

#define ICS_EXACT CX_ICS_EXACT
#define ICS_PROMO CX_ICS_PROMO
#define ICS_CONV  CX_ICS_CONV
#define ICS_USER  CX_ICS_USER
#define ICS_ELLIP CX_ICS_ELLIP
#define ICS_BAD   CX_ICS_BAD

static void eval_std_ics(
    cx_parser *p, const wasmicc_cx_type *st, int st_lval, int st_const,
    int st_is_null, const wasmicc_cx_type *dst, cx_ics *out);
static void eval_expr_ics(cx_parser *p, wasmicc_cx_expr *arg, const wasmicc_cx_type *dst, cx_ics *out);

static const wasmicc_cx_type *class_of_expr(const wasmicc_cx_expr *e)
{
    const wasmicc_cx_type *t = e != NULL ? e->type : NULL;
    if (t == NULL || (t->kind != WASMICC_CX_STRUCT && t->kind != WASMICC_CX_UNION)) return NULL;
    return t->unqual_self != NULL ? t->unqual_self : t;
}

/* ---------- Candidates ---------- */

/* One function considered for a call. */
typedef struct call_cand {
    wasmicc_cx_sym *sym;         /* NULL for a compiler-provided copy constructor */
    wasmicc_cx_member *ctor;     /* the constructor, when one is being chosen */
    const cx_template_def *td;   /* the template it was made from, else NULL */
    const wasmicc_cx_type *fty;
    size_t off;                  /* leading parameters that are not in the argument list */
    size_t skip;                 /* 1 when the first argument is the object of a member operator */
    const wasmicc_cx_type *home; /* the class that declares or names the member operator */
    int viable;
    int this_sub;                /* how well the object fits the member function; lower is better */
    cx_ics *ics;                 /* one conversion for each argument */
} call_cand;

/* Templates that were tried for a call, kept to explain why none fits. */
typedef struct call_tmpls {
    cx_template_def *list;
    size_t skip;
    int is_one; /* only the first of list */
    struct call_tmpls *next;
} call_tmpls;

typedef struct call_set {
    call_cand *v;
    size_t cnt;
    size_t cap;
    call_tmpls *tmpls;
    const wasmicc_cx_targ_desc *exp_targs;
    size_t exp_cnt;
} call_set;

static void keep_tmpls(cx_parser *p, call_set *set, cx_template_def *list, size_t skip, int is_one)
{
    call_tmpls *t, **end = &set->tmpls;
    if (list == NULL || p->soft_mode != CXSOFT_NONE) return; /* nothing will be explained */
    t = (call_tmpls *)wasmicc_arena_calloc(p->arena, 1u, sizeof(call_tmpls));
    t->list = list;
    t->skip = skip;
    t->is_one = is_one;
    while (*end != NULL) end = &(*end)->next;
    *end = t;
}

static call_cand *add_cand(cx_parser *p, call_set *set, wasmicc_cx_sym *sym, const cx_template_def *td, size_t skip)
{
    call_cand *c;
    if (set->cnt == set->cap) {
        size_t nc = set->cap == 0u ? 8u : set->cap * 2u;
        call_cand *nv = (call_cand *)wasmicc_arena_alloc(p->arena, nc * sizeof(call_cand));
        if (set->cnt > 0u) memcpy(nv, set->v, set->cnt * sizeof(call_cand));
        set->v = nv;
        set->cap = nc;
    }
    c = &set->v[set->cnt++];
    memset(c, 0, sizeof(*c));
    c->sym = sym;
    c->td = td;
    c->skip = skip;
    if (sym != NULL) {
        c->fty = sym->type;
        c->off = sym->is_member_func ? 1u : 0u;
    }
    return c;
}

/* Adds the functions that the templates of list give for these arguments. */
static void add_tmpl_cands(
    cx_parser *p, call_set *set, cx_template_def *list, const wasmicc_cx_targ_desc *exp_targs, size_t exp_cnt,
    wasmicc_cx_expr *const *args, size_t acnt, size_t skip, wasmicc_span sp)
{
    cx_template_def *td;
    if (p->deduce_depth >= CX_INST_DEPTH_MAX || cx_is_nested_too_deep(p)) {
        cx_error_too_deep(p, sp, CX_INST_DEPTH_MAX);
        return;
    }
    keep_tmpls(p, set, list, skip, 0);
    set->exp_targs = exp_targs;
    set->exp_cnt = exp_cnt;
    if (p->deduce_depth++ == 0u) p->deduce_epoch++;
    for (td = list; td != NULL; td = td->next_overload) {
        wasmicc_cx_targ_desc *ded = NULL;
        size_t ded_cnt = 0u;
        wasmicc_cx_sym *sym;
        if (!cx_deduce_func_template(p, td, exp_targs, exp_cnt, args + skip, acnt - skip, &ded, &ded_cnt, NULL, sp)) continue;
        sym = cx_declare_func_template(p, td, ded, ded_cnt, sp);
        if (sym != NULL) (void)add_cand(p, set, sym, cx_tmpl_canon(td), skip);
    }
    p->deduce_depth--;
}

static const wasmicc_cx_type *cand_param(const call_cand *c, size_t k)
{
    if (k < c->skip) return NULL;
    k = k - c->skip + c->off;
    return k < c->fty->param_count ? c->fty->params[k] : NULL;
}

/* Compares conversions of an object, a pointer or a pointer to member to base classes: the nearer class is better. */
static int cmp_bases(cx_parser *p, const cx_ics *a, const wasmicc_cx_type *da, const cx_ics *b, const wasmicc_cx_type *db)
{
    const wasmicc_cx_type *ca = wasmicc_cx_type_strip_ref(da), *cb = wasmicc_cx_type_strip_ref(db);
    int nearer = -1;
    if (ca->kind != cb->kind) return 0;
    if (ca->kind == WASMICC_CX_PTR || ca->kind == WASMICC_CX_MEMPTR) {
        if (a->from_null || b->from_null) return 0; /* a null pointer has no class */
        if (ca->kind == WASMICC_CX_MEMPTR) nearer = 1;
        cb = ca->kind == WASMICC_CX_PTR ? cb->pointee : cb->owner_class;
        ca = ca->kind == WASMICC_CX_PTR ? ca->pointee : ca->owner_class;
    }
    if (!cx_type_is_record(ca) || !cx_type_is_record(cb) || wasmicc_cx_type_equal_unqual(ca, cb)) return 0;
    if (cx_is_derived(p, ca, cb)) return nearer;
    return cx_is_derived(p, cb, ca) ? -nearer : 0;
}

/* Negative when conversion a is better than b, positive when it is worse. */
static int cmp_ics(cx_parser *p, const cx_ics *a, const wasmicc_cx_type *da, const cx_ics *b, const wasmicc_cx_type *db)
{
    if (a->to_list != b->to_list && a->rank != ICS_BAD && b->rank != ICS_BAD) return b->to_list - a->to_list;
    if (a->rank != b->rank) return a->rank < b->rank ? -1 : 1;
    if (a->rank == ICS_CONV && da != NULL && db != NULL) {
        const int c = cmp_bases(p, a, da, b, db);
        if (c != 0) return c;
    }
    if (a->rank == ICS_USER && a->by_explicit != b->by_explicit) return a->by_explicit - b->by_explicit;
    if (a->rank == ICS_USER && a->user_fn != b->user_fn) return 0;
    if (a->sub != b->sub && (da == NULL || db == NULL || wasmicc_cx_type_is_ref(da) == wasmicc_cx_type_is_ref(db))) {
        return a->sub < b->sub ? -1 : 1;
    }
    if (da == NULL || db == NULL || !wasmicc_cx_type_is_ref(da) || !wasmicc_cx_type_is_ref(db)) return 0;
    return a->by_const_ref - b->by_const_ref;
}

/* Says whether ty is const; an array is when its elements are. */
static int holds_const(const wasmicc_cx_type *ty)
{
    while (ty->kind == WASMICC_CX_ARRAY) ty = ty->elem;
    return ty->is_const;
}

/* The number of arguments that s cannot do without; params is how many it can take. */
static size_t needed_args(const wasmicc_cx_sym *s, size_t params)
{
    size_t req = 0u, k;
    for (k = 0u; k < params; ++k) {
        if (s == NULL || s->default_args == NULL || k >= s->default_arg_count || s->default_args[k] == NULL) req = k + 1u;
    }
    return req;
}

/* Fills in the conversions of one candidate and says whether it can be called. */
static void rate_cand(
    cx_parser *p, call_cand *c, const wasmicc_cx_type *obj_ty, int obj_is_lval,
    wasmicc_cx_expr *const *args, size_t acnt, int std_only)
{
    const wasmicc_cx_sym *s = c->sym;
    size_t given = acnt - c->skip, u_params, k;
    if (c->fty == NULL || c->fty->kind != WASMICC_CX_FUNC) return;
    if (s != NULL && s->is_member_func && obj_ty != NULL) {
        if (obj_ty->is_const && !s->is_const_method) return;
        if (s->ref_qual == 1 && !obj_is_lval && !s->is_const_method) return;
        if (s->ref_qual == 2 && obj_is_lval) return;
        if (!obj_ty->is_const && s->is_const_method) c->this_sub += 2;
        if (s->ref_qual == 0) c->this_sub += 1;
        if (s->ref_qual == 1 && !obj_is_lval) c->this_sub += 4; /* && is preferred for an object about to end */
    }
    u_params = c->fty->param_count > c->off ? c->fty->param_count - c->off : 0u;
    if (given < needed_args(s, u_params) || (!c->fty->is_variadic && given > u_params)) return;
    c->ics = (cx_ics *)wasmicc_arena_calloc(p->arena, acnt + 1u, sizeof(cx_ics));
    if (c->skip > 0u) {
        c->ics[0].sub = c->this_sub > 1 ? 1 : 0;
        if (c->home != NULL && obj_ty != NULL && !wasmicc_cx_type_equal_unqual(c->home, obj_ty)) c->ics[0].rank = ICS_CONV;
    }
    for (k = c->skip; k < acnt; ++k) {
        const wasmicc_cx_type *pt = cand_param(c, k);
        if (pt == NULL) {
            c->ics[k].rank = ICS_ELLIP;
        } else if (std_only) {
            const wasmicc_cx_type *at = args[k]->type;
            eval_std_ics(p, at, cx_is_lvalue_expr(args[k]), at != NULL && holds_const(at),
                         args[k]->is_null_const, pt, &c->ics[k]);
        } else {
            eval_expr_ics(p, args[k], pt, &c->ics[k]);
        }
        if (c->ics[k].rank == ICS_BAD) return;
    }
    c->viable = 1;
}

/* Says whether a is a better match for the call than b. */
static int cand_is_better(cx_parser *p, const call_cand *a, const call_cand *b, size_t acnt)
{
    int better = 0;
    size_t k;
    if (a->sym != NULL && b->sym != NULL && a->sym->is_member_func && b->sym->is_member_func) {
        if (a->this_sub > b->this_sub) return 0;
        if (a->this_sub < b->this_sub) better = 1;
    }
    for (k = 0u; k < acnt; ++k) {
        const wasmicc_cx_type *da = cand_param(a, k), *db = cand_param(b, k);
        int c = 0;
        if ((da == NULL) != (db == NULL) && k < a->skip + b->skip && a->ics[k].rank == ICS_CONV && b->ics[k].rank == ICS_CONV) {
            const wasmicc_cx_type *oa = da != NULL ? da : a->home, *ob = db != NULL ? db : b->home;
            if (oa != NULL && ob != NULL) c = cmp_bases(p, &a->ics[k], oa, &b->ics[k], ob);
        }
        if (c == 0) c = cmp_ics(p, &a->ics[k], da, &b->ics[k], db);
        if (c > 0) return 0;
        if (c < 0) better = 1;
    }
    if (better) return 1;
    if ((a->td == NULL) != (b->td == NULL)) return a->td == NULL;
    return a->td != NULL && cx_tmpl_compare(p, a->td, b->td, acnt) > 0;
}

static int same_function(const wasmicc_cx_sym *a, const wasmicc_cx_sym *b)
{
    if (a == NULL || b == NULL) return 0;
    return a == b || (a->mangled_name != NULL && b->mangled_name != NULL &&
                      strcmp(a->mangled_name, b->mangled_name) == 0);
}

/* Picks the best viable candidate, or NULL; sets *out_ambiguous when none beats all the others. */
static const call_cand *pick_cand(cx_parser *p, const call_set *set, size_t acnt, int *out_ambiguous)
{
    const call_cand *best = NULL;
    size_t i;
    *out_ambiguous = 0;
    for (i = 0u; i < set->cnt; ++i) {
        const call_cand *c = &set->v[i];
        if (c->viable && (best == NULL || cand_is_better(p, c, best, acnt))) best = c;
    }
    for (i = 0u; i < set->cnt && best != NULL; ++i) {
        const call_cand *c = &set->v[i];
        if (c == best || !c->viable) continue;
        if (same_function(c->sym, best->sym) &&
            (c->td == NULL || best->td == NULL || c->td == best->td || !cx_tmpl_differ(p, c->td, best->td))) {
            continue;
        }
        if (!cand_is_better(p, best, c, acnt)) *out_ambiguous = 1;
    }
    return best;
}

/* Picks the class that the deduction guides of a class template give; NULL when none fits. */
const wasmicc_cx_type *cx_pick_guide(
    cx_parser *p, cx_template_def *guides, wasmicc_cx_expr *const *args, size_t acnt, wasmicc_span sp)
{
    call_set set = { NULL, 0u, 0u, NULL, NULL, 0u };
    const call_cand *best;
    int ambiguous = 0;
    size_t i;
    add_tmpl_cands(p, &set, guides, NULL, 0u, args, acnt, 0u, sp);
    for (i = 0u; i < set.cnt; ++i) rate_cand(p, &set.v[i], NULL, 0, args, acnt, 0);
    best = pick_cand(p, &set, acnt, &ambiguous);
    if (ambiguous) cx_error_always(p, sp, "more than one deduction guide fits these values", NULL);
    return best != NULL ? best->fty->ret : NULL;
}

/* ---------- Constructors ---------- */

/* Says whether an inherited constructor can be meant: not for no values, nor for copying a base object. */
static int may_inherit(
    cx_parser *p, const wasmicc_cx_type *rec, const wasmicc_cx_member *m, size_t acnt)
{
    const wasmicc_cx_type *first;
    if (acnt != 1u) return acnt > 1u;
    if (m->type->param_count == 0u || !wasmicc_cx_type_is_ref(m->type->params[0])) return 1;
    first = m->type->params[0]->pointee;
    return !cx_type_is_record(first) || (!wasmicc_cx_type_equal_unqual(first, rec) && !cx_is_derived(p, rec, first));
}

/* Makes the constructor that the template member m gives for these arguments; NULL when it does not fit. */
static wasmicc_cx_member *ctor_from_tmpl(
    cx_parser *p, const wasmicc_cx_type *urec, const wasmicc_cx_member *m, wasmicc_cx_expr *const *args, size_t acnt,
    int allow_explicit, wasmicc_span sp)
{
    cx_template_def *td = m->kind == WASMICC_CXMEM_TEMPLATE ? (cx_template_def *)m->tmpl_def : NULL;
    const int is_inherited = m->is_inherited;
    wasmicc_cx_targ_desc *ded = NULL;
    size_t ded_cnt = 0u;
    wasmicc_cx_sym *sym;
    wasmicc_cx_member *made;
    if (td == NULL || !td->is_ctor) return NULL;
    if (!cx_deduce_func_template(p, td, NULL, 0u, args, acnt, &ded, &ded_cnt, NULL, sp)) return NULL;
    sym = cx_declare_func_template(p, td, ded, ded_cnt, sp);
    if (sym == NULL || sym->fn_body == NULL) return NULL;
    made = ((cx_fn_body *)sym->fn_body)->member;
    if (made->is_explicit && !allow_explicit) return NULL;
    if (made->type->param_count == 1u && wasmicc_cx_type_equal_unqual(made->type->params[0], urec)) return NULL;
    if (!is_inherited) return made;
    return may_inherit(p, urec, made, acnt) ? cx_inherited_from_tmpl(p, urec, made, td, sp) : NULL;
}

/* Finds a constructor that takes all the values as one initializer list; a template comes after the others. */
wasmicc_cx_member *cx_find_list_ctor(
    cx_parser *p, const wasmicc_cx_type *rec, wasmicc_cx_expr **args, size_t acnt,
    int allow_explicit, const wasmicc_cx_type **out_elem, wasmicc_span sp)
{
    const wasmicc_cx_type *urec = rec->unqual_self != NULL ? rec->unqual_self : rec;
    wasmicc_cx_expr *list = cx_alloc_expr(p, WASMICC_CXEXPR_BRACED_INIT, sp);
    int from_tmpl;
    size_t i, k;
    list->as.braced_init.elems = args;
    list->as.braced_init.elem_count = acnt;
    for (from_tmpl = 0; from_tmpl < 2; ++from_tmpl) {
        for (i = 0u; i < rec->cls->member_count; ++i) {
            wasmicc_cx_member *m = &rec->cls->members[i];
            if (from_tmpl) m = ctor_from_tmpl(p, urec, m, &list, 1u, allow_explicit, sp);
            else if (m->kind != WASMICC_CXMEM_CTOR) continue;
            if (m == NULL || m->sym == NULL || m->type == NULL || m->type->param_count == 0u ||
                !cx_is_init_list_type(m->type->params[0], out_elem) || (m->is_explicit && !allow_explicit)) {
                continue;
            }
            if (m->type->param_count > 1u && (m->sym->default_args == NULL || m->sym->default_args[1] == NULL)) continue;
            for (k = 0u; k < acnt && cx_can_convert(p, args[k], *out_elem); ++k) {}
            if (k == acnt) return m;
        }
    }
    return NULL;
}

/* Collects and rates the constructors of rec for these arguments; one for a plain copy has no member. */
static void rate_ctors(
    cx_parser *p, call_set *set, const wasmicc_cx_type *rec, wasmicc_cx_expr *const *args, size_t acnt,
    int allow_explicit, int std_only, wasmicc_span sp)
{
    const wasmicc_cx_class_info *ci = rec->cls;
    const wasmicc_cx_type *urec = rec->unqual_self != NULL ? rec->unqual_self : rec;
    size_t i;
    int copy_deleted = 0;
    cx_complete_class(p, rec, sp);
    for (i = 0u; i < ci->member_count; ++i) {
        wasmicc_cx_member *m = &ci->members[i];
        call_cand *c;
        if (m->kind == WASMICC_CXMEM_CTOR && m->type != NULL) {
            if (m->is_deleted && m->type->param_count == 1u &&
                wasmicc_cx_type_equal_unqual(wasmicc_cx_type_strip_ref(m->type->params[0]), urec)) {
                copy_deleted = 1;
            }
            if (m->is_explicit && !allow_explicit) continue;
            if (m->is_inherited && !may_inherit(p, urec, m, acnt)) continue;
            c = add_cand(p, set, m->sym, NULL, 0u);
            c->ctor = m;
        } else {
            cx_template_def *td = (cx_template_def *)m->tmpl_def;
            if (m->kind == WASMICC_CXMEM_TEMPLATE && td != NULL && td->is_ctor) keep_tmpls(p, set, td, 0u, 1);
            m = ctor_from_tmpl(p, urec, m, args, acnt, allow_explicit, sp);
            if (m == NULL) continue;
            c = add_cand(p, set, m->sym, cx_tmpl_canon(td), 0u);
            c->ctor = m;
        }
        c->fty = m->type;
        c->off = 0u;
    }
    if (acnt == 1u && ci->copy_ctor_sym == NULL && ci->move_ctor_sym == NULL &&
        !ci->has_user_copy_ctor && !ci->has_user_move_ctor && !copy_deleted) {
        const wasmicc_cx_type **pt = (const wasmicc_cx_type **)wasmicc_arena_alloc(p->arena, sizeof(*pt));
        call_cand *c = add_cand(p, set, NULL, NULL, 0u);
        pt[0] = wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_qual(p->arena, urec, 1, 0));
        c->fty = wasmicc_cx_type_func(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), pt, 1u, 0);
    }
    for (i = 0u; i < set->cnt; ++i) {
        rate_cand(p, &set->v[i], NULL, 0, args, acnt, std_only || set->v[i].ctor == NULL);
    }
}

/* Picks the constructor of rec for these arguments; the result has no member for a plain copy. */
static const call_cand *pick_ctor(
    cx_parser *p, const wasmicc_cx_type *rec, wasmicc_cx_expr *const *args, size_t acnt,
    int allow_explicit, int std_only, int *out_ambiguous, wasmicc_span sp)
{
    call_set set = { NULL, 0u, 0u, NULL, NULL, 0u };
    rate_ctors(p, &set, rec, args, acnt, allow_explicit, std_only, sp);
    return pick_cand(p, &set, acnt, out_ambiguous);
}

/* ---------- Why calls fail ---------- */

#define CX_NOTES_MAX 4u    /* functions listed below one error */
#define CX_MISFITS_MAX 64u /* functions looked at for that list */
#define CX_ORDER_LIBRARY 2 /* added to the order of functions outside the user's file */

static wasmicc_span tmpl_span(const cx_template_def *td) { return td->name_span.length > 0u ? td->name_span : td->span; }

/* Where the program declares c. */
static wasmicc_span cand_span(const call_cand *c) { return c->td != NULL ? tmpl_span(c->td) : c->sym->span; }

/* What a note says about one function that was considered for a call. */
typedef struct misfit {
    wasmicc_span span;
    const char *text;
    int order; /* the user's own functions and those with the right number of arguments come first */
} misfit;

typedef struct misfit_list {
    misfit v[CX_MISFITS_MAX];
    size_t cnt;
} misfit_list;

/* The message for a wrong number of arguments; want gets the number it names as %2. */
static const char *count_text(size_t req, size_t params, int is_open, size_t given, size_t *want)
{
    *want = given < req ? req : params;
    if (params == 0u && !is_open) return "'%1' takes no arguments";
    if (req == params && !is_open) return *want == 1u ? "'%1' needs %2 argument, not %3" : "'%1' needs %2 arguments, not %3";
    if (given < req) return *want == 1u ? "'%1' needs at least %2 argument, not %3" : "'%1' needs at least %2 arguments, not %3";
    return *want == 1u ? "'%1' takes at most %2 argument, not %3" : "'%1' takes at most %2 arguments, not %3";
}

/* The name and parameter types of a function. */
static const char *cand_text(const cx_parser *p, const call_cand *c)
{
    const char *text = cx_join(p, c->sym->name, "(", "");
    size_t k;
    for (k = c->off; k < c->fty->param_count; ++k) {
        text = cx_join(p, text, k > c->off ? ", " : "", cx_type_text(p, c->fty->params[k]));
    }
    if (c->fty->is_variadic) text = cx_join(p, text, c->fty->param_count > c->off ? ", " : "", "...");
    return cx_join(p, text, ")", "");
}

/* What an argument is: its type, the name of a function, or a list. */
static const char *arg_text(const cx_parser *p, const wasmicc_cx_expr *a)
{
    if (a->kind == WASMICC_CXEXPR_BRACED_INIT) return "{...}";
    if (a->kind == WASMICC_CXEXPR_OVERLOAD_SET && a->as.overload_set.fn_name != NULL) return a->as.overload_set.fn_name;
    return cx_type_text(p, wasmicc_cx_type_strip_ref(a->type));
}

/* The kinds of the arguments of a call, such as "(int, const char *)". */
static const char *args_text(const cx_parser *p, wasmicc_cx_expr *const *args, size_t acnt)
{
    const char *text = "(";
    size_t k;
    for (k = 0u; k < acnt; ++k) {
        text = cx_join(p, text, k > 0u ? ", " : "", arg_text(p, args[k]));
    }
    return cx_join(p, text, ")", "");
}

/* Says why argument k does not fit parameter type pt of the function that %1 names. */
static const char *arg_reason(const cx_parser *p, const char *name, const wasmicc_cx_type *pt, const wasmicc_cx_expr *a, size_t k)
{
    const char *nth = cx_number_text(p, (uint32_t)k + 1u), *msg;
    const int same = a->type != NULL && wasmicc_cx_type_is_ref(pt) && wasmicc_cx_type_equal_unqual(pt->pointee, a->type);
    if (pt->kind == WASMICC_CX_LREF && !holds_const(pt->pointee) && same) {
        msg = cx_is_lvalue_expr(a) ? "'%1' could change argument %2, but it is const" : "'%1' needs a variable as argument %2, not a value";
    } else if (pt->kind == WASMICC_CX_RREF && same && cx_is_lvalue_expr(a)) {
        msg = "'%1' needs a value that may be moved from as argument %2, not a variable";
    } else {
        return cx_fill_in(p, "'%1' cannot take argument %2: %3", name, nth,
                          cx_fill_in(p, "'%1' does not convert to '%2'", arg_text(p, a), cx_type_text(p, pt), NULL));
    }
    return cx_fill_in(p, msg, name, nth, cx_type_text(p, pt));
}

/* Says why c cannot be called; sets is_count when the number of arguments is wrong. */
static const char *cand_reason(
    const cx_parser *p, const call_cand *c, const wasmicc_cx_type *obj_ty, wasmicc_cx_expr *const *args, size_t acnt,
    int *is_count)
{
    const char *name = cand_text(p, c);
    const size_t given = acnt - c->skip, params = c->fty->param_count - c->off;
    const size_t req = needed_args(c->sym, params);
    size_t want, k;
    if (c->viable) return cx_fill_in(p, "'%1' is explicit, so its name must be written", name, NULL, NULL);
    if (given < req || (given > params && !c->fty->is_variadic)) {
        const char *msg = count_text(req, params, c->fty->is_variadic, given, &want);
        *is_count = 1;
        return cx_fill_in(p, msg, name, cx_number_text(p, (uint32_t)want), cx_number_text(p, (uint32_t)given));
    }
    if (c->ics == NULL) {
        return cx_fill_in(p, obj_ty != NULL && obj_ty->is_const ? "'%1' can change its object, but this object is const"
                              : c->sym->ref_qual == 2 ? "'%1' needs an object that may be moved from" : "'%1' needs an object with a name",
                          name, NULL, NULL);
    }
    for (k = c->skip; k + 1u < acnt && c->ics[k].rank != ICS_BAD; ++k) {}
    return arg_reason(p, name, cand_param(c, k), args[k], k - c->skip);
}

/* Says why template td gives no function for these arguments; NULL when it gives one. */
static const char *tmpl_reason(
    cx_parser *p, const call_set *set, cx_template_def *td, wasmicc_cx_expr *const *args, size_t acnt, wasmicc_span sp, int *is_count)
{
    cx_deduce_fail why;
    wasmicc_cx_targ_desc *ded = NULL;
    size_t cnt = 0u, want;
    const char *msg;
    memset(&why, 0, sizeof(why));
    if (cx_deduce_func_template(p, td, set->exp_targs, set->exp_cnt, args, acnt, &ded, &cnt, &why, sp) &&
        cx_declare_func_template(p, td, ded, cnt, sp) != NULL) {
        return NULL;
    }
    switch (why.kind) {
    case CXFAIL_TARGS:
        return cx_fill_in(p, why.high == 1u ? "'%1' has %2 template parameter, not %3" : "'%1' has %2 template parameters, not %3", td->name, cx_number_text(p, (uint32_t)why.high),
                          cx_number_text(p, (uint32_t)set->exp_cnt));
    case CXFAIL_COUNT:
        *is_count = 1;
        msg = count_text(why.low, why.high, why.is_open, acnt, &want);
        return cx_fill_in(p, msg, td->name, cx_number_text(p, (uint32_t)want), cx_number_text(p, (uint32_t)acnt));
    case CXFAIL_CLASH:
        return cx_fill_in(p, "'%1' needs one type for '%2', but the arguments give %3", td->name, why.name,
                          cx_fill_in(p, "'%1' and '%2'", cx_type_text(p, why.first), cx_type_text(p, why.second), NULL));
    case CXFAIL_UNKNOWN:
        return cx_fill_in(p, "'%1' cannot tell '%2' from these arguments", td->name, why.name, NULL);
    case CXFAIL_ARG:
        return arg_reason(p, td->name, why.first, args[why.at], why.at);
    default:
        return cx_fill_in(p, "'%1' does not apply to these types", td->name, NULL, NULL);
    }
}

/* Adds a note unless its function has no place in the source or is listed already. */
static void add_misfit(const cx_parser *p, misfit_list *list, wasmicc_span span, const char *text, int is_count, int is_tmpl)
{
    const int order = (cx_in_library(p, span) ? CX_ORDER_LIBRARY + is_tmpl * 2 : 0) + is_count;
    size_t i;
    if (list->cnt == CX_MISFITS_MAX || span.length == 0u || cx_hides(p, span)) return;
    for (i = 0u; i < list->cnt; ++i) {
        if (list->v[i].span.file_id == span.file_id && list->v[i].span.offset == span.offset) return;
    }
    for (i = list->cnt++; i > 0u; --i) { /* keep them in the order of the source */
        const misfit *m = &list->v[i - 1u];
        if (m->order < order || (m->order == order && (m->span.file_id != span.file_id || m->span.offset < span.offset))) break;
        list->v[i] = *m;
    }
    list->v[i].span = span;
    list->v[i].text = text;
    list->v[i].order = order;
}

/* Shows the first notes of a list and how many are left out. */
static void show_notes(const cx_parser *p, const misfit_list *list)
{
    const size_t left = list->cnt > CX_NOTES_MAX ? list->cnt - CX_NOTES_MAX : 0u;
    size_t i;
    for (i = 0u; i < list->cnt - left; ++i) {
        (void)wasmicc_diag_add(p->diags, WASMICC_DIAG_NOTE, list->v[i].span, list->v[i].text, NULL);
    }
    if (left > 0u) cx_note_with(p, p->error_at, "and %1 more", cx_number_text(p, (uint32_t)left), NULL, NULL);
}

/* Lists the functions of set with the reason why each does not fit; an operator lists only the user's own. */
static void note_misfits(
    cx_parser *p, const call_set *set, int is_op, const wasmicc_cx_type *obj_ty, wasmicc_cx_expr *const *args, size_t acnt,
    wasmicc_span sp)
{
    misfit_list *list = (misfit_list *)wasmicc_arena_calloc(p->arena, 1u, sizeof(misfit_list));
    const call_tmpls *t;
    size_t i;
    for (i = 0u; i < set->cnt; ++i) {
        const call_cand *c = &set->v[i];
        int is_count = 0;
        const char *text;
        if (c->sym == NULL || c->fty == NULL || c->fty->kind != WASMICC_CX_FUNC) continue;
        text = cand_reason(p, c, obj_ty, args, acnt, &is_count);
        add_misfit(p, list, cand_span(c), text, is_count, c->td != NULL);
    }
    for (t = set->tmpls; t != NULL; t = t->next) {
        cx_template_def *td = t->list;
        for (; td != NULL; td = t->is_one ? NULL : td->next_overload) {
            int is_count = 0;
            const char *text = tmpl_reason(p, set, td, args + t->skip, acnt - t->skip, sp, &is_count);
            if (text != NULL) add_misfit(p, list, tmpl_span(td), text, is_count, 1);
        }
    }
    while (is_op && list->cnt > 0u && list->v[list->cnt - 1u].order >= CX_ORDER_LIBRARY) list->cnt--;
    show_notes(p, list);
}

/* Lists the functions that fit a call as well as best does. */
static void note_equals(cx_parser *p, const call_set *set, const call_cand *best, size_t acnt)
{
    misfit_list *list = (misfit_list *)wasmicc_arena_calloc(p->arena, 1u, sizeof(misfit_list));
    size_t i;
    for (i = 0u; i < set->cnt; ++i) {
        const call_cand *c = &set->v[i];
        if (!c->viable || c->sym == NULL) continue;
        if (c != best && ((same_function(c->sym, best->sym) && c->td == best->td) || cand_is_better(p, best, c, acnt))) continue;
        add_misfit(p, list, cand_span(c), cx_fill_in(p, "'%1' fits", cand_text(p, c), NULL, NULL), 0, 0);
    }
    show_notes(p, list);
}

/* Reports that no constructor of rec takes these arguments, and why. */
void cx_error_no_ctor(
    cx_parser *p, const wasmicc_cx_type *rec, wasmicc_cx_expr *const *args, size_t acnt, int allow_explicit, wasmicc_span sp)
{
    call_set all = { NULL, 0u, 0u, NULL, NULL, 0u }, set = { NULL, 0u, 0u, NULL, NULL, 0u };
    size_t i;
    if (p->soft_mode != CXSOFT_NONE || p->is_quiet) {
        cx_error_always(p, sp, "", NULL);
        return;
    }
    if (cx_is_broken_type(rec)) return;
    for (i = 0u; i < acnt; ++i) if (args[i]->type != NULL && cx_is_broken_type(args[i]->type)) return;
    if (!cx_error_call(p, sp, "no constructor of '%1' takes %2", cx_type_text(p, rec), args_text(p, args, acnt), NULL)) return;
    rate_ctors(p, &all, rec, args, acnt, 1, 0, sp);
    set.tmpls = all.tmpls;
    for (i = 0u; i < all.cnt; ++i) {
        const call_cand *c = &all.v[i];
        const wasmicc_cx_type *first = c->fty != NULL && c->fty->param_count == 1u ? c->fty->params[0] : NULL;
        if (c->sym == NULL || (first != NULL && wasmicc_cx_type_is_ref(first) && wasmicc_cx_type_equal_unqual(first->pointee, rec))) continue;
        if (c->viable && allow_explicit) continue;
        *add_cand(p, &set, c->sym, NULL, 0u) = *c;
    }
    note_misfits(p, &set, 0, NULL, args, acnt, sp);
}

/* Reports a call or operator that nothing in set fits, and why. */
static void name_failed_call(
    cx_parser *p, const call_set *set, const char *op, const wasmicc_cx_type *obj_ty, wasmicc_cx_expr *const *args, size_t acnt,
    wasmicc_span sp)
{
    const uint32_t before = p->diags != NULL ? p->diags->error_count : 0u;
    const char *name = set->cnt > 0u && set->v[0].sym != NULL ? set->v[0].sym->name : set->tmpls != NULL ? set->tmpls->list->name : "function";
    if (op != NULL && acnt == 2u && (strcmp(op, "++") == 0 || strcmp(op, "--") == 0)) {
        cx_error_with(p, sp, "'%2' has no '%1' that can stand after a value", "write '%1' before it", op, cx_type_text(p, args[0]->type), NULL);
        return;
    }
    if (op != NULL && strcmp(op, "()") != 0) {
        cx_error_operands(p, sp, op, args[0]->type, acnt > 1u ? args[1]->type : NULL);
    } else {
        const size_t skip = op != NULL ? 1u : 0u;
        const char *given = args_text(p, args + skip, acnt - skip), *home = obj_ty != NULL ? cx_type_text(p, obj_ty) : NULL;
        const int none = acnt == skip;
        if (op != NULL && class_of_expr(args[0])->cls->is_lambda) {
            cx_error_with(p, sp, none ? "this lambda cannot be called without arguments" : "this lambda cannot be called with %1", NULL, given, NULL, NULL);
        } else if (op != NULL || (home != NULL && strcmp(name, "operator()") == 0)) {
            cx_error_with(p, sp, none ? "'%1' cannot be called without arguments" : "'%1' cannot be called with %2", NULL, home, given, NULL);
        } else if (home != NULL) {
            cx_error_with(p, sp, none ? "no '%1' of '%2' can be called without arguments" : "no '%1' of '%2' takes %3", NULL, name, home, given);
        } else {
            cx_error_with(p, sp, none ? "no '%1' can be called without arguments" : "no '%1' takes %2", NULL, name, given, NULL);
        }
    }
    if (p->diags != NULL && p->diags->error_count > before) note_misfits(p, set, op != NULL && strcmp(op, "()") != 0, obj_ty, args, acnt, sp);
}

/* Appends the default arguments that the call leaves out. */
void cx_add_default_args(
    cx_parser *p, const wasmicc_cx_type *fty, const wasmicc_cx_sym *sym, wasmicc_cx_expr ***io_args, size_t *io_acnt)
{
    size_t acnt = *io_acnt;
    wasmicc_cx_expr **na;
    if (fty == NULL || sym == NULL || sym->default_args == NULL || acnt >= fty->param_count) return;
    na = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, fty->param_count * sizeof(wasmicc_cx_expr *));
    if (acnt > 0u) memcpy(na, *io_args, acnt * sizeof(wasmicc_cx_expr *));
    while (acnt < fty->param_count && acnt < sym->default_arg_count && sym->default_args[acnt] != NULL) {
        na[acnt] = cx_use_deferred(p, sym->default_args[acnt], NULL);
        acnt++;
    }
    *io_args = na;
    *io_acnt = acnt;
}

wasmicc_cx_member *cx_select_class_ctor_ex(
    cx_parser *p, const wasmicc_cx_type *rec, wasmicc_cx_expr ***io_args, size_t *io_acnt,
    int allow_explicit, int std_only, wasmicc_span sp)
{
    const call_cand *best;
    call_set set = { NULL, 0u, 0u, NULL, NULL, 0u };
    int ambiguous = 0;
    if (rec == NULL || rec->cls == NULL) return NULL;
    rate_ctors(p, &set, rec, *io_args, *io_acnt, allow_explicit, std_only, sp);
    best = pick_cand(p, &set, *io_acnt, &ambiguous);
    if (best == NULL || best->ctor == NULL) return NULL;
    if (ambiguous && cx_error_call(p, sp, "more than one constructor of '%1' fits these arguments equally well", cx_type_text(p, rec), NULL, NULL)) {
        note_equals(p, &set, best, *io_acnt);
    }
    cx_check_member_access(p, rec, best->ctor, sp);
    if (best->ctor->is_deleted) cx_error_types(p, sp, "this constructor of '%1' is deleted", NULL, rec, NULL);
    cx_use_fn(p, best->sym, sp);
    cx_add_default_args(p, best->ctor->type, best->sym, io_args, io_acnt);
    return best->ctor;
}

wasmicc_cx_member *cx_select_class_ctor(
    cx_parser *p, const wasmicc_cx_type *rec, wasmicc_cx_expr ***io_args, size_t *io_acnt, wasmicc_span sp)
{
    return cx_select_class_ctor_ex(p, rec, io_args, io_acnt, 1, 0, sp);
}

static wasmicc_cx_expr *encode_memptr_func(
    cx_parser *p, wasmicc_cx_sym *msym, const wasmicc_cx_type *memptr_ty, wasmicc_span sp)
{
    if (msym == NULL) {
        wasmicc_cx_expr *z = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        z->type = memptr_ty;
        return z;
    }
    if (msym->is_virtual && msym->vslot >= 0) {
        wasmicc_cx_expr *v = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        v->as.int_lit.val = (int64_t)(((uint64_t)(uint32_t)msym->vslot << 1u) | 1ULL);
        v->type = memptr_ty;
        return v;
    }
    {
        const wasmicc_cx_type *ul = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
        wasmicc_cx_expr *fn = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        wasmicc_cx_expr *fn_ul, *one, *sh, *c;
        fn->as.ident.sym = msym;
        fn->type = msym->type;
        fn_ul = cx_alloc_expr(p, WASMICC_CXEXPR_CAST, sp);
        fn_ul->as.cast.target_type = ul;
        fn_ul->as.cast.expr = fn;
        fn_ul->type = ul;
        one = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        one->as.int_lit.val = 1;
        one->type = ul;
        sh = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
        sh->as.binary.op = WASMICC_CBIN_SHL;
        sh->as.binary.lhs = fn_ul;
        sh->as.binary.rhs = one;
        sh->type = ul;
        c = cx_alloc_expr(p, WASMICC_CXEXPR_CAST, sp);
        c->as.cast.target_type = memptr_ty;
        c->as.cast.expr = sh;
        c->type = memptr_ty;
        return c;
    }
}

/* Deduces the arguments that make td a function of type fty; a result type that needs the body is checked last. */
static int deduce_for_target(
    cx_parser *p, cx_template_def *td, const wasmicc_cx_targ_desc *exp, size_t exp_cnt,
    const wasmicc_cx_type *fty, wasmicc_cx_targ_desc **out_args, size_t *out_cnt, wasmicc_span sp)
{
    wasmicc_cx_sym *sym;
    if (!cx_deduce_from_func_type(p, td, exp, exp_cnt, fty, out_args, out_cnt, sp)) return 0;
    if (fty == NULL) return 1;
    sym = cx_declare_func_template(p, td, *out_args, *out_cnt, sp);
    cx_use_fn(p, sym, sp);
    return sym != NULL && wasmicc_cx_type_equal_unqual(sym->type->ret, fty->ret);
}

/* Picks the function template instance of type fty, or the only one its explicit arguments name. */
static wasmicc_cx_sym *pick_tmpl_for_target(cx_parser *p, const wasmicc_cx_expr *e, const wasmicc_cx_type *fty)
{
    const wasmicc_cx_targ_desc *exp = e->as.overload_set.explicit_targs;
    size_t exp_cnt = e->as.overload_set.explicit_targ_count;
    cx_template_def *td, *best = NULL;
    wasmicc_cx_targ_desc *best_args = NULL;
    size_t best_cnt = 0u;
    int is_fn = fty != NULL && fty->kind == WASMICC_CX_FUNC;
    for (td = (cx_template_def *)e->as.overload_set.tmpl_cands; td != NULL; td = td->next_overload) {
        wasmicc_cx_targ_desc *args = NULL;
        size_t cnt = 0u;
        if (!deduce_for_target(p, td, exp, exp_cnt, is_fn ? fty : NULL, &args, &cnt, e->span)) continue;
        if (best != NULL && (!is_fn || cx_tmpl_compare(p, td, best, fty->param_count) <= 0)) {
            if (!is_fn) return NULL;
            continue;
        }
        best = td;
        best_args = args;
        best_cnt = cnt;
    }
    if (best == NULL) return NULL;
    cx_check_fn_access(p, e->as.overload_set.obj_type, NULL, cx_tmpl_canon(best), 0, e->span);
    return cx_declare_func_template(p, best, best_args, best_cnt, e->span);
}

wasmicc_cx_expr *cx_coerce_overload_for_target(
    cx_parser *p, wasmicc_cx_expr *e, const wasmicc_cx_type *target_ty)
{
    const wasmicc_cx_type *fty = target_ty;
    size_t i, k;
    wasmicc_cx_sym *pick = NULL;
    if (e == NULL || e->kind != WASMICC_CXEXPR_OVERLOAD_SET ||
        (e->as.overload_set.count == 0u && e->as.overload_set.tmpl_cands == NULL)) {
        return e;
    }
    if (e->as.overload_set.is_addr_of_member && e->as.overload_set.count > 0u) {
        const wasmicc_cx_type *mp_ty = target_ty;
        const wasmicc_cx_type *pt = (target_ty != NULL && target_ty->kind == WASMICC_CX_MEMPTR)
            ? target_ty->pointee : NULL;
        int want_const = (pt != NULL) ? pt->is_const : 0;
        if (pt != NULL && pt->unqual_self != NULL) pt = pt->unqual_self;
        if (pt != NULL && pt->kind == WASMICC_CX_FUNC) {
            for (i = 0u; i < e->as.overload_set.count; ++i) {
                wasmicc_cx_sym *s = e->as.overload_set.syms[i];
                size_t off = s->is_member_func ? 1u : 0u;
                if (s->type != NULL && s->type->kind == WASMICC_CX_FUNC &&
                    s->type->param_count == pt->param_count + off &&
                    s->is_const_method == want_const) {
                    int eq = 1;
                    for (k = 0u; k < pt->param_count; ++k) {
                        if (!wasmicc_cx_type_equal_unqual(s->type->params[k + off], pt->params[k])) {
                            eq = 0; break;
                        }
                    }
                    if (eq) { pick = s; break; }
                }
            }
        }
        if (pick == NULL) pick = e->as.overload_set.syms[0];
        cx_check_fn_access(p, e->as.overload_set.owner_class, pick, NULL, 0, e->span);
        if (mp_ty == NULL || mp_ty->kind != WASMICC_CX_MEMPTR) {
            mp_ty = (e->type != NULL && e->type->kind == WASMICC_CX_MEMPTR)
                ? e->type : wasmicc_cx_type_memptr(p->arena, e->as.overload_set.owner_class, pick->type);
        }
        return encode_memptr_func(p, pick, mp_ty, e->span);
    }
    if (fty != NULL && fty->kind == WASMICC_CX_PTR) fty = fty->pointee;
    if (fty != NULL && fty->kind == WASMICC_CX_FUNC) {
        for (i = 0u; i < e->as.overload_set.count; ++i) {
            wasmicc_cx_sym *s = e->as.overload_set.syms[i];
            if (s->type != NULL && s->type->kind == WASMICC_CX_FUNC &&
                s->type->param_count == fty->param_count) {
                int eq = 1;
                for (k = 0u; k < fty->param_count; ++k) {
                    if (!wasmicc_cx_type_equal_unqual(s->type->params[k], fty->params[k])) { eq = 0; break; }
                }
                if (eq) { pick = s; break; }
            }
        }
    }
    if (target_ty != NULL && target_ty->kind == WASMICC_CX_MEMPTR && pick == NULL) {
        fty = target_ty->pointee;
        if (fty != NULL && fty->unqual_self != NULL) fty = fty->unqual_self;
    }
    if (pick == NULL) pick = pick_tmpl_for_target(p, e, fty);
    if (pick != NULL && pick->is_member_func && (target_ty == NULL || target_ty->kind == WASMICC_CX_MEMPTR)) {
        const wasmicc_cx_type *mt = target_ty;
        cx_use_fn(p, pick, e->span);
        if (mt == NULL) {
            const wasmicc_cx_type *own = pick->type;
            const wasmicc_cx_type *plain = wasmicc_cx_type_func(
                p->arena, own->ret, own->params + 1, own->param_count - 1u, own->is_variadic);
            if (pick->is_const_method) plain = wasmicc_cx_type_const_fn(p->arena, plain);
            mt = wasmicc_cx_type_memptr(p->arena, own->params[0]->pointee, plain);
        }
        return encode_memptr_func(p, pick, mt, e->span);
    }
    if (pick == NULL && e->as.overload_set.count > 0u) pick = e->as.overload_set.syms[0];
    if (pick == NULL) {
        cx_error_always(p, e->span, "cannot tell which function template instance is meant", NULL);
        return cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, e->span);
    }
    cx_check_fn_access(p, e->as.overload_set.obj_type, pick, NULL, 0, e->span);
    cx_use_fn(p, pick, e->span);
    {
        wasmicc_cx_expr *id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, e->span);
        id->as.ident.sym = pick;
        id->type = pick->type;
        return id;
    }
}

int cx_is_lvalue_expr(const wasmicc_cx_expr *e)
{
    if (e == NULL || e->is_xvalue) return 0;
    switch (e->kind) {
    case WASMICC_CXEXPR_IDENT:
        return e->as.ident.sym != NULL &&
               e->as.ident.sym->kind != WASMICC_CXSYM_ENUM_CONST &&
               e->as.ident.sym->kind != WASMICC_CXSYM_TYPEDEF &&
               (e->type == NULL || e->type->kind != WASMICC_CX_FUNC);
    case WASMICC_CXEXPR_INDEX:
    case WASMICC_CXEXPR_STR_LIT:
        return 1;
    case WASMICC_CXEXPR_MEMBER:
        return e->as.member.is_arrow || cx_is_lvalue_expr(e->as.member.base);
    case WASMICC_CXEXPR_UNARY:
        return e->as.unary.op == WASMICC_CUNOP_DEREF ||
               e->as.unary.op == WASMICC_CUNOP_PRE_INC ||
               e->as.unary.op == WASMICC_CUNOP_PRE_DEC;
    case WASMICC_CXEXPR_BINARY:
        return cx_is_assign(e->as.binary.op);
    default:
        return 0;
    }
}

wasmicc_cx_expr *cx_bind_ref_arg(
    cx_parser *p, const wasmicc_cx_type *ref_ty, wasmicc_cx_expr *rhs, wasmicc_span sp)
{
    const wasmicc_cx_type *pt;
    if (ref_ty == NULL || !wasmicc_cx_type_is_ref(ref_ty) || rhs == NULL) return rhs;
    pt = ref_ty->pointee != NULL ? ref_ty->pointee : wasmicc_cx_type_prim(WASMICC_CX_INT);
    if (rhs->type != NULL && rhs->type->kind == WASMICC_CX_FUNC) {
        rhs = cx_decay(p, rhs);
        if (pt->kind == WASMICC_CX_FUNC) return rhs;
    }
    if ((ref_ty->kind == WASMICC_CX_RREF || pt->is_const) && wasmicc_cx_type_is_scalar(pt) && rhs->type != NULL &&
        (wasmicc_cx_type_is_scalar(rhs->type) || rhs->type->kind == WASMICC_CX_ARRAY) &&
        !wasmicc_cx_type_equal_unqual(rhs->type, pt)) { /* binds to a new value of the other type */
        rhs = cx_make_cast(p, wasmicc_cx_type_unqual(p->arena, pt), cx_decay(p, rhs), sp);
    }
    if (rhs->kind == WASMICC_CXEXPR_MEMBER && !rhs->is_xvalue && !rhs->as.member.is_arrow && !cx_is_bits(rhs) &&
        !cx_is_lvalue_expr(rhs) && cx_type_is_record(rhs->as.member.base->type) &&
        (ref_ty->kind == WASMICC_CX_RREF || pt->is_const)) { /* a part of a temporary, not a copy of it */
        wasmicc_cx_expr *part = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, rhs->span);
        *part = *rhs;
        part->as.member.base = cx_object_of_rvalue(p, rhs->as.member.base, sp);
        rhs = cx_make_xvalue_wrap(p, part, sp);
    }
    if (ref_ty->kind == WASMICC_CX_RREF || (rhs->is_xvalue && pt->is_const)) {
        if (rhs->is_xvalue && rhs->kind == WASMICC_CXEXPR_UNARY && rhs->as.unary.op == WASMICC_CUNOP_DEREF) {
            wasmicc_cx_expr *addr = rhs->as.unary.operand;
            const wasmicc_cx_type *rt = rhs->type;
            if (rt != NULL && cx_type_is_record(rt) && cx_type_is_record(pt) &&
                !wasmicc_cx_type_equal_unqual(rt, pt) && cx_is_derived(p, rt, pt)) {
                uint32_t off = cx_compute_base_offset(rt, pt);
                return cx_adjust_ptr_offset(p, addr, wasmicc_cx_type_ptr(p->arena, pt), (int32_t)off, sp);
            }
            return cx_make_cast(p, wasmicc_cx_type_ptr(p->arena, pt), addr, sp);
        }
        if (cx_is_lvalue_expr(rhs)) {
            cx_error_types(p, sp, "'%1' needs a value that may be moved from, not a variable", "use std::move", ref_ty, NULL);
        }
    } else if (cx_is_bits(rhs)) { /* a const reference names a copy */
        if (!pt->is_const) cx_error_types(p, sp, "'%1' cannot refer to a bit-field, which has no address", NULL, ref_ty, NULL);
    } else if (cx_is_lvalue_expr(rhs)) {
        wasmicc_cx_expr *addr = cx_make_addr_of(p, rhs, sp);
        const wasmicc_cx_type *rt = rhs->type;
        if (rt != NULL && cx_type_is_record(rt) && cx_type_is_record(pt) &&
            !wasmicc_cx_type_equal_unqual(rt, pt) && cx_is_derived(p, rt, pt)) {
            uint32_t off = cx_compute_base_offset(rt, pt);
            return cx_adjust_ptr_offset(p, addr, wasmicc_cx_type_ptr(p->arena, pt), (int32_t)off, sp);
        }
        addr->type = wasmicc_cx_type_ptr(p->arena, pt);
        return addr;
    }
    if (ref_ty->kind == WASMICC_CX_LREF && !holds_const(pt) && !cx_is_bits(rhs)) {
        cx_error_types(p, sp, "'%1' needs a variable, not a value", NULL, ref_ty, NULL);
    }
    if (rhs->kind == WASMICC_CXEXPR_STMT_EXPR && rhs->as.stmt_expr.value != NULL &&
        cx_is_lvalue_expr(rhs->as.stmt_expr.value) && (ref_ty->kind == WASMICC_CX_RREF || pt->is_const)) {
        wasmicc_cx_expr *val_e = rhs->as.stmt_expr.value;
        const wasmicc_cx_type *rt = val_e->type;
        wasmicc_cx_expr *addr = cx_make_addr_of(p, val_e, sp);
        wasmicc_cx_expr *se = cx_alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
        if (rt != NULL && cx_type_is_record(rt) && cx_type_is_record(pt) &&
            !wasmicc_cx_type_equal_unqual(rt, pt) && cx_is_derived(p, rt, pt)) {
            uint32_t off = cx_compute_base_offset(rt, pt);
            addr = cx_adjust_ptr_offset(p, addr, wasmicc_cx_type_ptr(p->arena, pt), (int32_t)off, sp);
        } else {
            addr = cx_make_cast(p, wasmicc_cx_type_ptr(p->arena, pt), addr, sp);
        }
        se->as.stmt_expr.stmts = rhs->as.stmt_expr.stmts;
        se->as.stmt_expr.count = rhs->as.stmt_expr.count;
        se->as.stmt_expr.value = addr;
        se->type = wasmicc_cx_type_ptr(p->arena, pt);
        return se;
    }
    if (cx_is_class_prvalue(rhs) && rhs->kind != WASMICC_CXEXPR_STMT_EXPR && cx_type_is_nontrivial(rhs->type)) {
        return cx_bind_ref_arg(p, ref_ty, cx_own_result(p, rhs), sp);
    }
    {
        wasmicc_cx_expr *mt = cx_alloc_expr(p, WASMICC_CXEXPR_MAT_TEMP, sp);
        wasmicc_cx_expr *val = cx_decay(p, rhs);
        if (val->type != NULL && pt->c_type != NULL && val->type->c_type != pt->c_type &&
            wasmicc_cx_type_is_scalar(pt) && wasmicc_cx_type_is_scalar(val->type)) {
            val = cx_make_cast(p, wasmicc_cx_type_unqual(p->arena, pt), val, sp);
        } else if (val->type != NULL && cx_type_is_record(val->type) && cx_type_is_record(pt) &&
                   !wasmicc_cx_type_equal_unqual(val->type, pt) && cx_is_derived(p, val->type, pt)) {
            val = cx_step_to_owner_expr(p, val, 0, val->type, pt, sp);
        }
        mt->as.mat_temp.expr = val;
        mt->as.mat_temp.val_type = wasmicc_cx_type_unqual(p->arena, pt);
        mt->type = wasmicc_cx_type_ptr(p->arena, pt);
        return mt;
    }
}

/* The call operator of a lambda without captures, when a pointer to a function of type fty can stand for it. */
static wasmicc_cx_sym *lambda_call_as(
    cx_parser *p, const wasmicc_cx_type *closure, const wasmicc_cx_type *fty, wasmicc_span sp)
{
    const wasmicc_cx_member *call = cx_find_class_member(closure, "operator()", WASMICC_CXMEM_METHOD);
    wasmicc_cx_sym *sym = call != NULL ? call->sym : NULL;
    size_t k;
    if (call == NULL) {
        wasmicc_cx_targ_desc *args = NULL;
        size_t cnt = 0u;
        cx_template_def *td;
        call = cx_find_class_member(closure, "operator()", WASMICC_CXMEM_TEMPLATE);
        td = call != NULL ? (cx_template_def *)call->tmpl_def : NULL;
        if (!deduce_for_target(p, td, NULL, 0u, fty, &args, &cnt, sp)) return NULL;
        sym = cx_declare_func_template(p, td, args, cnt, sp);
        cx_use_fn(p, sym, sp);
    }
    if (sym == NULL || sym->type->param_count != fty->param_count + 1u || sym->type->is_variadic != fty->is_variadic ||
        !wasmicc_cx_type_equal_unqual(sym->type->ret, fty->ret)) {
        return NULL;
    }
    for (k = 0u; k < fty->param_count; ++k) {
        if (!wasmicc_cx_type_equal_unqual(sym->type->params[k + 1u], fty->params[k])) return NULL;
    }
    return sym;
}

static void eval_std_ics(
    cx_parser *p, const wasmicc_cx_type *st, int st_lval, int st_const,
    int st_is_null, const wasmicc_cx_type *dst, cx_ics *out)
{
    const wasmicc_cx_type *dt = wasmicc_cx_type_strip_ref(dst);
    out->rank = ICS_BAD;
    out->sub = 0;
    out->to_list = 0;
    out->from_null = 0;
    out->by_const_ref = 0;
    out->user_fn = NULL;
    out->user_is_ctor = 0;
    if (st == NULL || dt == NULL) return;
    if (st->kind == WASMICC_CX_NULLPTR) st_is_null = 1;

    if (st->kind == WASMICC_CX_FUNC && dst != dt) {
        if (dt->kind == WASMICC_CX_FUNC) {
            if (wasmicc_cx_type_equal_unqual(st, dt)) out->rank = ICS_EXACT;
            out->sub = dst->kind == WASMICC_CX_RREF; /* T & is preferred for a function */
            return;
        }
        st = wasmicc_cx_type_decay(p->arena, st);
        st_lval = 0;
        st_const = 0;
    }
    if (dst->kind == WASMICC_CX_RREF && !wasmicc_cx_type_equal_unqual(st, dt) &&
        !(cx_type_is_record(st) && cx_type_is_record(dt))) {
        /* a new value of another type binds to it below */
    } else if (dst->kind == WASMICC_CX_RREF) {
        if (st_lval) return;
        if (dst->pointee != NULL && st_const && !holds_const(dst->pointee)) return;
        if (wasmicc_cx_type_equal_unqual(st, dt)) {
            out->rank = ICS_EXACT;
            out->sub = (dst->pointee != NULL && holds_const(dst->pointee) && !st_const) ? 1 : 0;
            return;
        }
        if (cx_type_is_record(st) && cx_type_is_record(dt) && cx_is_derived(p, st, dt)) {
            out->rank = ICS_CONV;
            out->sub = (dst->pointee != NULL && holds_const(dst->pointee) && !st_const) ? 1 : 0;
            return;
        }
        return;
    }

    if (dst->kind == WASMICC_CX_LREF) {
        if (dst->pointee != NULL && !holds_const(dst->pointee)) {
            if (!st_lval || st_const) return;
            if (wasmicc_cx_type_equal_unqual(st, dt)) {
                out->rank = ICS_EXACT;
                out->sub = 0;
                return;
            }
            if (cx_type_is_record(st) && cx_type_is_record(dt) &&
                cx_is_derived(p, st, dt)) {
                out->rank = ICS_CONV;
                out->sub = 0;
                return;
            }
            return;
        }
        /* const T & */
        if (wasmicc_cx_type_equal_unqual(st, dt)) {
            out->rank = ICS_EXACT;
            out->sub = st_lval ? (st_const ? 0 : 1) : 2;
            return;
        }
        if (cx_type_is_record(st) && cx_type_is_record(dt) &&
            cx_is_derived(p, st, dt)) {
            out->rank = ICS_CONV;
            out->sub = st_lval ? (st_const ? 0 : 1) : 2;
            return;
        }
        out->by_const_ref = 1;
    }

    st = wasmicc_cx_type_decay(p->arena, st);
    if (wasmicc_cx_type_equal_unqual(st, dt)) {
        out->rank = ICS_EXACT;
        if (st->kind == WASMICC_CX_PTR && dt->kind == WASMICC_CX_PTR &&
            st->pointee != NULL && dt->pointee != NULL) {
            if (holds_const(st->pointee) && !holds_const(dt->pointee)) { out->rank = ICS_BAD; return; }
            out->sub = (!holds_const(st->pointee) && holds_const(dt->pointee)) ? 1 : 0;
        }
        return;
    }

    if (cx_type_is_record(st) && cx_type_is_record(dt) &&
        cx_is_derived(p, st, dt)) {
        out->rank = ICS_CONV;
        out->sub = 0;
        return;
    }

    /* Qualification conversion T* -> const T*, Derived* -> Base*, T* -> void* */
    if (st->kind == WASMICC_CX_PTR && dt->kind == WASMICC_CX_PTR) {
        if (st_is_null) {
            out->rank = ICS_CONV; out->from_null = 1; return;
        }
        if (st->pointee != NULL && dt->pointee != NULL) {
            if (holds_const(st->pointee) && !holds_const(dt->pointee)) return;
            if (wasmicc_cx_type_equal_unqual(st->pointee, dt->pointee)) {
                out->rank = ICS_EXACT;
                out->sub = (!holds_const(st->pointee) && holds_const(dt->pointee)) ? 1 : 0;
                return;
            }
            if (cx_type_is_record(st->pointee) && cx_type_is_record(dt->pointee) &&
                cx_is_derived(p, st->pointee, dt->pointee)) {
                out->rank = ICS_CONV;
                out->sub = (!holds_const(st->pointee) && holds_const(dt->pointee)) ? 1 : 0;
                return;
            }
            if (dt->pointee->kind == WASMICC_CX_VOID && st->pointee->kind != WASMICC_CX_FUNC) {
                out->rank = ICS_CONV;
                out->sub = !holds_const(st->pointee) && holds_const(dt->pointee) ? 3 : 2;
                return;
            }
        }
        return;
    }
    if (dt->kind == WASMICC_CX_PTR && dt->pointee != NULL && dt->pointee->kind == WASMICC_CX_FUNC &&
        st->kind == WASMICC_CX_STRUCT && st->cls != NULL && st->cls->is_captureless_lambda) {
        if (lambda_call_as(p, st, dt->pointee, cx_peek(p)->span) != NULL) out->rank = ICS_CONV;
        return;
    }
    if (dt->kind == WASMICC_CX_PTR && st_is_null) {
        out->rank = ICS_CONV; out->from_null = 1; return;
    }
    if (dt->kind == WASMICC_CX_MEMPTR) {
        if (st_is_null) {
            out->rank = ICS_CONV; out->from_null = 1; return;
        }
        if (st->kind == WASMICC_CX_MEMPTR &&
            wasmicc_cx_type_equal_unqual(st->pointee, dt->pointee)) {
            if (wasmicc_cx_type_equal_unqual(st->owner_class, dt->owner_class)) {
                out->rank = ICS_EXACT; out->sub = 0; return;
            }
            if (st->owner_class != NULL && dt->owner_class != NULL &&
                cx_is_derived(p, dt->owner_class, st->owner_class)) {
                out->rank = ICS_CONV; out->sub = 0; return;
            }
        }
    }

    /* Integral promotions & float->double promotion */
    if ((st->kind == WASMICC_CX_BOOL || st->kind == WASMICC_CX_CHAR ||
         st->kind == WASMICC_CX_SCHAR || st->kind == WASMICC_CX_UCHAR ||
         st->kind == WASMICC_CX_WCHAR || st->kind == WASMICC_CX_CHAR16 ||
         st->kind == WASMICC_CX_SHORT || st->kind == WASMICC_CX_USHORT) &&
        dt->kind == WASMICC_CX_INT) {
        out->rank = ICS_PROMO; out->sub = 0; return;
    }
    if (st->kind == WASMICC_CX_ENUM && !st->is_scoped_enum && dt->kind != WASMICC_CX_ENUM) {
        const int is_own = st->is_fixed_enum && dt->kind == st->enum_underlying->kind;
        if (is_own || dt->kind == wasmicc_cx_type_promote(st)->kind) {
            out->rank = ICS_PROMO; out->sub = is_own ? 0 : 1; return; /* its own type is the better one */
        }
    }
    if ((st->kind == WASMICC_CX_FLOAT && dt->kind == WASMICC_CX_DOUBLE) ||
        (st->kind == WASMICC_CX_CHAR32 && dt->kind == WASMICC_CX_UINT)) {
        out->rank = ICS_PROMO; out->sub = 0; return;
    }

    /* Standard arithmetic & pointer->bool conversions */
    if (wasmicc_cx_type_is_arith(st) && wasmicc_cx_type_is_arith(dt) && dt->kind != WASMICC_CX_ENUM) {
        out->rank = ICS_CONV;
        return;
    }
    if ((st->kind == WASMICC_CX_PTR || st->kind == WASMICC_CX_MEMPTR) && dt->kind == WASMICC_CX_BOOL) {
        out->rank = ICS_CONV; out->sub = 4; return; /* worse than every other conversion of a pointer */
    }
}


static void eval_expr_ics(cx_parser *p, wasmicc_cx_expr *arg, const wasmicc_cx_type *dst, cx_ics *out);

/* Says whether arg converts to dst without a cast. */
int cx_can_convert(cx_parser *p, wasmicc_cx_expr *arg, const wasmicc_cx_type *dst)
{
    cx_ics ics;
    eval_expr_ics(p, arg, dst, &ics);
    return ics.rank != ICS_BAD;
}

/* Moves *io_at past the values that initialise the parts of aggregate ty in order; returns 0 when one does not fit. */
static int fill_aggregate(cx_parser *p, const wasmicc_cx_type *ty, wasmicc_cx_expr **v, size_t cnt, size_t *io_at)
{
    size_t k, n = ty->kind == WASMICC_CX_ARRAY ? ty->array_len : ty->kind == WASMICC_CX_UNION ? 1u : ty->field_count;
    for (k = 0u; k < n && *io_at < cnt; ++k) {
        const wasmicc_cx_type *pt = ty->kind == WASMICC_CX_ARRAY ? ty->elem : ty->field_types[k];
        wasmicc_cx_expr *a = v[*io_at];
        size_t start = *io_at;
        if (cx_can_convert(p, a, pt) || (pt->kind == WASMICC_CX_ARRAY && a->kind == WASMICC_CXEXPR_STR_LIT)) {
            ++*io_at;
            continue;
        }
        /* the values of a nested aggregate may stand without their own braces */
        if (a->kind == WASMICC_CXEXPR_BRACED_INIT || !cx_is_aggregate_ty(pt)) return 0;
        if (!fill_aggregate(p, pt, v, cnt, io_at) || *io_at == start) return 0;
    }
    return 1;
}

/* Says whether a list of values can initialise an aggregate of type ty. */
static int list_fits_aggregate(cx_parser *p, const wasmicc_cx_type *ty, wasmicc_cx_expr **v, size_t cnt)
{
    size_t at = 0u;
    if (cnt == 1u && v[0]->type != NULL && wasmicc_cx_type_equal_unqual(v[0]->type, ty)) return 1;
    if (cnt == 1u && ty->kind == WASMICC_CX_ARRAY && v[0]->kind == WASMICC_CXEXPR_STR_LIT) return 1;
    return fill_aggregate(p, ty, v, cnt, &at) && at == cnt;
}

/* Says whether a list of values can initialise a class or an array of type ty. */
static int list_fits(
    cx_parser *p, const wasmicc_cx_type *ty, wasmicc_cx_expr **v, size_t cnt, int allow_explicit, wasmicc_span sp)
{
    const wasmicc_cx_type *elem = NULL;
    int ambiguous = 0;
    if (ty->kind == WASMICC_CX_ARRAY || ty->cls == NULL || !ty->cls->has_user_ctor) {
        return list_fits_aggregate(p, ty, v, cnt);
    }
    return cx_find_list_ctor(p, ty, v, cnt, allow_explicit, &elem, sp) != NULL ||
           pick_ctor(p, ty, v, cnt, allow_explicit, 0, &ambiguous, sp) != NULL;
}

/* Says whether dst can take the result of a conversion function that returns ret. */
static int conv_binds(const wasmicc_cx_type *ret, const wasmicc_cx_type *dst)
{
    if (!wasmicc_cx_type_is_ref(dst) || (dst->kind == WASMICC_CX_LREF && dst->pointee->is_const)) return 1;
    if (!wasmicc_cx_type_equal_unqual(wasmicc_cx_type_strip_ref(ret), dst->pointee)) return dst->kind == WASMICC_CX_RREF;
    if (dst->kind == WASMICC_CX_RREF) return ret->kind != WASMICC_CX_LREF;
    return ret->kind == WASMICC_CX_LREF && !ret->pointee->is_const;
}

static void eval_expr_ics(cx_parser *p, wasmicc_cx_expr *arg, const wasmicc_cx_type *dst, cx_ics *out)
{
    const wasmicc_cx_type *dt = wasmicc_cx_type_strip_ref(dst);
    out->rank = ICS_BAD;
    out->sub = 0;
    out->to_list = 0;
    out->from_null = 0;
    out->by_const_ref = dst != NULL && dst->kind == WASMICC_CX_LREF;
    out->user_fn = NULL;
    out->user_is_ctor = 0;
    out->by_explicit = 0;
    if (arg == NULL || dst == NULL) return;
    cx_complete_class(p, arg->type, arg->span);
    if (arg->type == NULL || !wasmicc_cx_type_equal_unqual(arg->type, dt)) cx_complete_class(p, dt, arg->span);

    if (arg->kind == WASMICC_CXEXPR_BRACED_INIT) {
        const wasmicc_cx_type *il_elem = NULL;
        wasmicc_cx_expr **v = arg->as.braced_init.elems;
        size_t cnt = arg->as.braced_init.elem_count, k;
        if (dst->kind == WASMICC_CX_LREF && !holds_const(dst->pointee)) return;
        if (cx_is_init_list_type(dt, &il_elem)) {
            cx_ics worst;
            memset(&worst, 0, sizeof(worst));
            for (k = 0u; k < cnt; ++k) {
                cx_ics one;
                eval_expr_ics(p, v[k], il_elem, &one);
                if (one.rank == ICS_BAD) return;
                if (one.rank > worst.rank) worst = one;
            }
            out->rank = worst.rank;
            out->sub = worst.sub;
            out->to_list = 1;
            return;
        }
        if (dt->unqual_self != NULL) dt = dt->unqual_self;
        if (cx_type_is_record(dt) || dt->kind == WASMICC_CX_ARRAY) {
            if (cnt == 1u && v[0]->type != NULL && wasmicc_cx_type_equal_unqual(v[0]->type, dt)) out->rank = ICS_EXACT;
            else if (list_fits(p, dt, v, cnt, 0, arg->span)) out->rank = dt->kind == WASMICC_CX_ARRAY ? ICS_EXACT : ICS_USER;
            else if (dt->cls != NULL && dt->cls->has_user_ctor && list_fits(p, dt, v, cnt, 1, arg->span)) {
                out->rank = ICS_USER;
                out->by_explicit = 1;
            }
            return;
        }
        if (arg->as.braced_init.elem_count == 1u) {
            eval_expr_ics(p, arg->as.braced_init.elems[0], dst, out);
            return;
        }
        if (arg->as.braced_init.elem_count == 0u && wasmicc_cx_type_is_scalar(dt)) {
            out->rank = ICS_EXACT; out->sub = 0; return;
        }
        return;
    }

    if (arg->kind == WASMICC_CXEXPR_OVERLOAD_SET && !arg->as.overload_set.is_addr_of_member &&
        arg->as.overload_set.tmpl_cands != NULL && dt->kind == WASMICC_CX_PTR &&
        dt->pointee->kind == WASMICC_CX_FUNC && pick_tmpl_for_target(p, arg, dt->pointee) != NULL) {
        out->rank = ICS_EXACT;
        return;
    }

    eval_std_ics(
        p, arg->type, cx_is_lvalue_expr(arg), arg->type != NULL && holds_const(arg->type),
        arg->is_null_const, dst, out);
    if (out->rank != ICS_BAD) return;

    /* User-defined conversion operator on arg->type */
    if (arg->type != NULL && (arg->type->kind == WASMICC_CX_STRUCT || arg->type->kind == WASMICC_CX_UNION)) {
        wasmicc_cx_sym *cs = cx_find_conv_op_sym(arg->type, dt, 0);
        if (cs != NULL && conv_binds(cs->type->ret, dst)) {
            out->rank = ICS_USER;
            out->sub = wasmicc_cx_type_equal_unqual(wasmicc_cx_type_strip_ref(cs->type->ret), dt) ? 0 : 1;
            out->by_const_ref = dst->kind == WASMICC_CX_LREF && cs->type->ret->kind != WASMICC_CX_LREF;
            out->user_fn = cs;
            out->user_is_ctor = 0;
            return;
        }
    }

    if (dt != NULL && dt->unqual_self != NULL) dt = dt->unqual_self;
    /* Converting constructor of the target class */
    if (dst->kind == WASMICC_CX_LREF && (dst->pointee == NULL || !dst->pointee->is_const)) return;
    if (dt != NULL && (dt->kind == WASMICC_CX_STRUCT || dt->kind == WASMICC_CX_UNION) && dt->cls != NULL) {
        int ambiguous = 0;
        const call_cand *c = pick_ctor(p, dt, &arg, 1u, 0, 1, &ambiguous, arg->span);
        if (c != NULL && c->sym != NULL) {
            out->rank = ICS_USER;
            out->by_const_ref = dst->kind == WASMICC_CX_LREF;
            out->user_fn = c->sym;
            out->user_is_ctor = 1;
        }
    }
}

/* Finds the conversion function that makes a ty from arg, unless a constructor of ty takes arg itself. */
wasmicc_cx_sym *cx_find_conv_to_class(
    cx_parser *p, const wasmicc_cx_type *ty, wasmicc_cx_expr *arg, int allow_explicit, wasmicc_span sp)
{
    const call_cand *ctor;
    wasmicc_cx_sym *cs;
    int ambiguous = 0;
    if (!cx_type_is_record(arg->type)) return NULL;
    cs = cx_find_conv_op_sym(arg->type, ty, allow_explicit);
    if (cs == NULL || !wasmicc_cx_type_equal_unqual(wasmicc_cx_type_strip_ref(cs->type->ret), ty)) return NULL;
    ctor = pick_ctor(p, ty, &arg, 1u, allow_explicit, 1, &ambiguous, sp);
    return ctor != NULL ? NULL : cs;
}

wasmicc_cx_expr *cx_materialize_braced_arg(
    cx_parser *p, const wasmicc_cx_expr *b, const wasmicc_cx_type *target_ty)
{
    const wasmicc_cx_type *dt = wasmicc_cx_type_unqual(p->arena, wasmicc_cx_type_strip_ref(target_ty));
    if (cx_type_is_record(dt) || dt->kind == WASMICC_CX_ARRAY) {
        return cx_make_object(p, dt, b->as.braced_init.elems, b->as.braced_init.elem_count, CXINIT_COPY_LIST, b->span);
    }
    if (b->as.braced_init.elem_count > 1u) cx_error_types(p, b->as.braced_init.elems[1]->span, "too many values for '%1'", NULL, dt, NULL);
    if (b->as.braced_init.elem_count >= 1u) {
        wasmicc_cx_expr *v = b->as.braced_init.elems[0];
        if (v->kind == WASMICC_CXEXPR_BRACED_INIT) return cx_materialize_braced_arg(p, v, target_ty);
        cx_check_narrowing(p, dt, v);
        return cx_decay(p, cx_coerce_for_target(p, dt, v, b->span));
    }
    return cx_make_cast(p, dt, cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, b->span), b->span);
}

/* Turns a finished call into the value it stands for: an object for a reference, a temporary for a class. */
wasmicc_cx_expr *cx_finish_call(cx_parser *p, wasmicc_cx_expr *call)
{
    wasmicc_cx_expr *d;
    cx_complete_class(p, wasmicc_cx_type_strip_ref(call->type), call->span);
    if (call->type == NULL || !wasmicc_cx_type_is_ref(call->type)) return cx_own_result(p, call);
    d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, call->span);
    d->as.unary.op = WASMICC_CUNOP_DEREF;
    d->as.unary.operand = call;
    d->type = call->type->pointee;
    d->is_xvalue = call->type->kind == WASMICC_CX_RREF && call->type->pointee->kind != WASMICC_CX_FUNC;
    return d;
}

wasmicc_cx_expr *cx_apply_conv_op(
    cx_parser *p, wasmicc_cx_sym *conv_sym, wasmicc_cx_expr *obj, wasmicc_span sp)
{
    wasmicc_cx_expr **aa = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_expr *));
    cx_check_fn_access(p, obj->type, conv_sym, NULL, 1, sp);
    cx_use_fn(p, conv_sym, sp);
    aa[0] = cx_is_lvalue_expr(obj) ? cx_make_addr_of(p, obj, sp)
        : cx_bind_ref_arg(p, wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_qual(p->arena, obj->type, 1, 0)), obj, sp);
    if (!wasmicc_cx_type_equal_unqual(conv_sym->type->params[0]->pointee, obj->type)) {
        aa[0] = cx_make_cast(p, conv_sym->type->params[0], aa[0], sp); /* a function of a base class */
    }
    if (conv_sym->is_virtual && conv_sym->vslot >= 0) {
        return cx_finish_call(p, cx_emit_virtual_call_expr(p, conv_sym->vslot, conv_sym->type, aa, 1u, sp));
    }
    return cx_finish_call(p, cx_make_call_expr(p, conv_sym, aa, 1u, sp));
}

/* Converts one call argument to the parameter type pt; pt is NULL for a variable argument. */
static wasmicc_cx_expr *convert_arg(
    cx_parser *p, const wasmicc_cx_type *pt, wasmicc_cx_expr *a, const cx_ics *ics)
{
    const wasmicc_cx_type *to = pt == NULL ? NULL : wasmicc_cx_type_is_ref(pt) || pt->kind == WASMICC_CX_PTR ? pt->pointee : pt;
    const wasmicc_cx_type *from = a->type != NULL && pt != NULL && pt->kind == WASMICC_CX_PTR ? a->type->pointee : a->type;
    if (to != NULL && from != NULL && cx_type_is_record(to) && cx_type_is_record(from) &&
        !wasmicc_cx_type_equal_unqual(from, to) && cx_is_derived(p, from, to)) {
        cx_check_base_access(p, from, to, a->span);
    }
    if (pt != NULL && pt->kind == WASMICC_CX_LREF && a->type != NULL && a->type->is_const && !pt->pointee->is_const &&
        cx_is_lvalue_expr(a) && (wasmicc_cx_type_equal_unqual(a->type, pt->pointee) || cx_is_derived(p, a->type, pt->pointee))) {
        cx_error_types(p, a->span, "'%1' could change this value, but it is const", "write 'const %2 &'", pt, pt->pointee);
    }
    if (pt == NULL) return cx_decay(p, a);
    if (wasmicc_cx_type_is_ref(pt)) {
        if (a->kind == WASMICC_CXEXPR_BRACED_INIT) {
            a = cx_materialize_braced_arg(p, a, pt);
        } else if (ics->rank == ICS_USER && ics->user_fn != NULL) {
            a = ics->user_is_ctor ? cx_make_object(p, pt->pointee, &a, 1u, CXINIT_COPY, a->span)
                                  : cx_apply_conv_op(p, ics->user_fn, a, a->span);
        } else if (a->kind == WASMICC_CXEXPR_OVERLOAD_SET) {
            a = cx_coerce_overload_for_target(p, a, pt->pointee);
        }
        return cx_bind_ref_arg(p, pt, a, a->span);
    }
    if (cx_type_is_record(pt) &&
        (cx_type_is_nontrivial(pt) || a->type == NULL || !wasmicc_cx_type_equal_unqual(a->type, pt))) {
        return cx_make_object(p, pt, &a, 1u, CXINIT_COPY, a->span);
    }
    return cx_decay(p, cx_coerce_for_target(p, pt, a, a->span));
}

/* Converts a constructor argument to the type of its parameter. */
wasmicc_cx_expr *cx_convert_arg(cx_parser *p, const wasmicc_cx_type *pt, wasmicc_cx_expr *a)
{
    cx_ics ics;
    memset(&ics, 0, sizeof(ics));
    if (pt != NULL) eval_expr_ics(p, a, pt, &ics);
    return convert_arg(p, pt, a, &ics);
}

/* Says why candidate c does not fit the call. */
static void report_misfit(
    cx_parser *p, const call_cand *c, wasmicc_cx_expr *const *args, size_t acnt, wasmicc_span sp)
{
    const wasmicc_cx_sym *s = c->sym;
    const size_t given = acnt - c->skip, params = c->fty->param_count - c->off;
    const size_t req = needed_args(s, params);
    size_t want, k;
    if (given < req || (given > params && !c->fty->is_variadic)) {
        const char *msg = count_text(req, params, c->fty->is_variadic, given, &want);
        cx_error_with(p, sp, msg, NULL, s->name, cx_number_text(p, (uint32_t)want), cx_number_text(p, (uint32_t)given));
        return;
    }
    for (k = c->skip; c->ics != NULL && k < acnt; ++k) {
        const wasmicc_cx_type *pt = cand_param(c, k);
        if (pt == NULL || c->ics[k].rank != ICS_BAD) continue;
        if (pt->kind == WASMICC_CX_LREF && !holds_const(pt->pointee) && !cx_is_lvalue_expr(args[k])) {
            cx_error_types(p, args[k]->span, "'%1' needs a variable, not a value", NULL, pt, NULL);
        } else if (pt->kind == WASMICC_CX_RREF && cx_is_lvalue_expr(args[k]) &&
                   wasmicc_cx_type_equal_unqual(pt->pointee, args[k]->type)) {
            cx_error_types(p, args[k]->span, "'%1' needs a value that may be moved from, not a variable", "use std::move", pt, NULL);
        } else if (args[k]->type != NULL && args[k]->kind != WASMICC_CXEXPR_BRACED_INIT && args[k]->kind != WASMICC_CXEXPR_OVERLOAD_SET) {
            cx_error_convert(p, pt, args[k], args[k]->span);
        }
        break;
    }
    cx_error_with(p, sp, "'%1' does not take these arguments", NULL, s->name, NULL, NULL);
}

/* Reports a call that fails only because the object is const; 0 when it fails for another reason. */
static int report_const_object(cx_parser *p, const call_set *set, const char *op, const wasmicc_cx_type *obj_ty, wasmicc_span sp)
{
    const wasmicc_cx_type *rec = obj_ty;
    const wasmicc_cx_member *at;
    const wasmicc_cx_sym *s = NULL;
    const char *fix = "declare '%1' const if it changes nothing";
    size_t i;
    if (rec == NULL || !rec->is_const || rec->cls == NULL) return 0;
    for (i = 0u; i < set->cnt; ++i) {
        s = set->v[i].sym;
        if (s == NULL || !s->is_member_func || s->is_const_method) return 0;
    }
    if (s == NULL) return 0;
    if (cx_in_library(p, s->span)) {
        at = op != NULL && strcmp(op, "[]") == 0 ? cx_find_class_member(rec, "at", WASMICC_CXMEM_METHOD) : NULL;
        fix = at != NULL ? "use 'at'" : NULL;
    }
    cx_error_with(p, sp, "'%1' can change its object, but this object is const", fix, op != NULL ? op : s->name, NULL, NULL);
    return 1;
}

/* Reports a call that no function of set fits; op is the operator when it was not written as a call. */
static void report_no_match(
    cx_parser *p, const call_set *set, const char *op, const wasmicc_cx_type *obj_ty, wasmicc_cx_expr *const *args, size_t acnt, wasmicc_span sp)
{
    size_t i, k;
    if (p->soft_mode == CXSOFT_NONE) {
        if (cx_is_broken_type(obj_ty)) return;
        for (k = 0u; k < acnt; ++k) if (args[k]->type != NULL && cx_is_broken_type(args[k]->type)) return;
        for (i = 0u; i < set->cnt; ++i) {
            const wasmicc_cx_type *fty = set->v[i].fty;
            for (k = 0u; fty != NULL && k < fty->param_count; ++k) if (cx_is_broken_type(fty->params[k])) return;
        }
    }
    if (p->soft_mode != CXSOFT_NONE || p->is_quiet) {
        cx_error_always(p, sp, "", NULL);
    } else if (report_const_object(p, set, op, obj_ty, sp)) {
        return;
    } else if (set->cnt == 1u && set->tmpls == NULL && set->v[0].sym != NULL && set->v[0].fty != NULL &&
               set->v[0].fty->kind == WASMICC_CX_FUNC && op == NULL) {
        report_misfit(p, &set->v[0], args, acnt, sp);
    } else {
        name_failed_call(p, set, op, obj_ty, args, acnt, sp);
    }
}

/* Chooses among set and builds the call; returns NULL without an error when optional and none fits. */
static wasmicc_cx_expr *resolve_set(
    cx_parser *p, call_set *set, wasmicc_cx_expr *bound_this, const wasmicc_cx_type *obj_ty, int obj_is_lval,
    int is_qualified, const char *op, int optional, wasmicc_cx_expr **raw_args, size_t raw_acnt, wasmicc_span sp)
{
    size_t i, k;
    const call_cand *best;
    const cx_ics *best_ics;
    int ambiguous = 0, keeps_copy;
    wasmicc_cx_sym *chosen;
    const wasmicc_cx_type *fty;
    size_t param_off, total_acnt;
    wasmicc_cx_expr **final_args;
    wasmicc_cx_expr *call;

    for (i = 0u; i < set->cnt; ++i) rate_cand(p, &set->v[i], obj_ty, obj_is_lval, raw_args, raw_acnt, 0);
    best = pick_cand(p, set, raw_acnt, &ambiguous);
    if (best == NULL) {
        wasmicc_cx_expr *bad;
        if (optional) return NULL;
        bad = cx_int_lit(p, 0, p->soft_mode == CXSOFT_NONE ? cx_unknown_type(p) : wasmicc_cx_type_prim(WASMICC_CX_INT), sp);
        for (i = 0u; i < raw_acnt; ++i) if (p->soft_mode == CXSOFT_NONE && cx_type_is_dependent(raw_args[i]->type)) return bad;
        report_no_match(p, set, op, obj_ty, raw_args, raw_acnt, sp);
        return bad;
    }
    if (ambiguous && cx_error_call(p, sp, "more than one '%1' fits this call equally well", best->sym->name, NULL, NULL)) {
        note_equals(p, set, best, raw_acnt);
    }
    chosen = best->sym;
    keeps_copy = chosen->is_member_func && cx_in_library(p, chosen->span) && /* such as push_back */
                 (strncmp(chosen->name, "push", 4u) == 0 || strcmp(chosen->name, "insert") == 0);
    best_ics = best->ics + best->skip;
    raw_args += best->skip;
    raw_acnt -= best->skip;
    if (chosen->is_deleted) cx_error_with(p, sp, "'%1' is deleted for these arguments", NULL, chosen->name, NULL, NULL);
    if (chosen->is_member_func && bound_this == NULL && p->in_unevaluated == 0 && best->skip == 0u && set->v[0].skip == 0u &&
        obj_ty != NULL) {
        cx_error_with(p, sp, "'%1' needs an object, because it is not static", NULL, chosen->name, NULL, NULL);
        return cx_int_lit(p, 0, p->soft_mode == CXSOFT_NONE ? cx_unknown_type(p) : wasmicc_cx_type_prim(WASMICC_CX_INT), sp);
    }
    cx_check_fn_access(p, obj_ty, chosen, best->td, chosen->is_member_func && !is_qualified, sp);
    cx_use_fn(p, chosen, sp);

    fty = chosen->type;
    param_off = chosen->is_member_func ? 1u : 0u;
    total_acnt = param_off + raw_acnt;
    if (fty != NULL && fty->param_count > total_acnt && chosen->default_args != NULL) {
        total_acnt = fty->param_count;
    }
    final_args = total_acnt > 0u
        ? (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, total_acnt * sizeof(wasmicc_cx_expr *)) : NULL;

    if (chosen->is_member_func) {
        if (bound_this != NULL && fty != NULL && fty->param_count >= 1u &&
            fty->params[0] != NULL && fty->params[0]->kind == WASMICC_CX_PTR &&
            bound_this->type != NULL && bound_this->type->kind == WASMICC_CX_PTR &&
            cx_type_is_record(bound_this->type->pointee) &&
            cx_type_is_record(fty->params[0]->pointee) &&
            !wasmicc_cx_type_equal_unqual(bound_this->type->pointee, fty->params[0]->pointee) &&
            cx_is_derived(p, bound_this->type->pointee, fty->params[0]->pointee)) {
            uint32_t off = cx_compute_base_offset(bound_this->type->pointee, fty->params[0]->pointee);
            bound_this = cx_adjust_ptr_offset(p, bound_this, fty->params[0], (int32_t)off, sp);
        }
        final_args[0] = bound_this;
    }
    for (k = 0u; k < raw_acnt; ++k) {
        const wasmicc_cx_type *pt = (fty != NULL && (k + param_off) < fty->param_count)
            ? fty->params[k + param_off] : NULL;
        if (keeps_copy && pt != NULL && wasmicc_cx_type_is_ref(pt)) cx_warn_sliced(p, wasmicc_cx_type_strip_ref(pt), raw_args[k]);
        final_args[k + param_off] = convert_arg(p, pt, raw_args[k], &best_ics[k]);
    }
    if (fty != NULL && param_off + raw_acnt < total_acnt && chosen->default_args != NULL) {
        for (k = raw_acnt; param_off + k < total_acnt; ++k) {
            wasmicc_cx_expr *da = (k < chosen->default_arg_count && chosen->default_args[k] != NULL)
                ? chosen->default_args[k] : cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
            final_args[k + param_off] = cx_convert_arg(p, fty->params[k + param_off], cx_use_deferred(p, da, NULL));
        }
    }

    if (!is_qualified && chosen->is_member_func && chosen->is_virtual && chosen->vslot >= 0) {
        call = cx_emit_virtual_call_expr(p, chosen->vslot, fty, final_args, total_acnt, sp);
    } else {
        call = cx_make_call_expr(p, chosen, final_args, total_acnt, sp);
    }
    return cx_finish_call(p, call);
}

wasmicc_cx_expr *cx_resolve_and_build_call_tmpl(
    cx_parser *p, wasmicc_cx_sym *const *in_cands, size_t in_cnt,
    void *tmpl_cands, const wasmicc_cx_targ_desc *exp_targs, size_t exp_cnt,
    wasmicc_cx_expr *bound_this, const wasmicc_cx_type *obj_ty, int obj_is_lval,
    int is_qualified, wasmicc_cx_expr **raw_args, size_t raw_acnt, wasmicc_span sp)
{
    call_set set = { NULL, 0u, 0u, NULL, NULL, 0u };
    size_t i;
    for (i = 0u; i < in_cnt; ++i) (void)add_cand(p, &set, in_cands[i], NULL, 0u);
    add_tmpl_cands(p, &set, (cx_template_def *)tmpl_cands, exp_targs, exp_cnt, raw_args, raw_acnt, 0u, sp);
    return resolve_set(p, &set, bound_this, obj_ty, obj_is_lval, is_qualified, NULL, 0, raw_args, raw_acnt, sp);
}

wasmicc_cx_expr *cx_resolve_and_build_call(
    cx_parser *p, wasmicc_cx_sym *const *cands, size_t cand_cnt,
    wasmicc_cx_expr *bound_this, const wasmicc_cx_type *obj_ty, int obj_is_lval,
    wasmicc_cx_expr **raw_args, size_t raw_acnt, wasmicc_span sp)
{
    return cx_resolve_and_build_call_tmpl(
        p, cands, cand_cnt, NULL, NULL, 0u, bound_this, obj_ty, obj_is_lval, 0, raw_args, raw_acnt, sp);
}

/* Says whether the built-in operator may still apply when no overload does. */
static int builtin_op_possible(cx_parser *p, const char *opname, wasmicc_cx_expr *const *args, size_t acnt)
{
    const int is_call = strcmp(opname, "operator()") == 0;
    const int takes_bool = strcmp(opname, "operator!") == 0 || strcmp(opname, "operator&&") == 0 || strcmp(opname, "operator||") == 0;
    int has_class = 0;
    size_t i, k;
    if (strcmp(opname, "operator,") == 0) return 1;
    if (strcmp(opname, "operator=") == 0) return class_of_expr(args[0]) == NULL || cx_can_convert(p, args[1], class_of_expr(args[0]));
    if (acnt == 1u && strcmp(opname, "operator&") == 0) return 1;
    for (i = 0u; i < acnt; ++i) {
        const wasmicc_cx_type *t = class_of_expr(args[i]);
        if (t == NULL || t->cls == NULL) continue;
        has_class = 1;
        for (; t != NULL && t->cls != NULL; t = t->cls->base_class) {
            for (k = 0u; k < t->cls->member_count; ++k) {
                const wasmicc_cx_member *m = &t->cls->members[k];
                const wasmicc_cx_type *ret = m->is_conversion && m->type != NULL ? wasmicc_cx_type_strip_ref(m->type->ret) : NULL;
                if (ret == NULL || (m->is_explicit && !takes_bool)) continue;
                if (!is_call || ret->kind == WASMICC_CX_FUNC || (ret->kind == WASMICC_CX_PTR && ret->pointee->kind == WASMICC_CX_FUNC)) return 1;
            }
        }
    }
    return !has_class;
}

/* Tries member and free overloads of an operator together; NULL when the built-in one applies. */
wasmicc_cx_expr *cx_try_overloaded_op(
    cx_parser *p, const char *opname, wasmicc_cx_expr **args, size_t acnt, wasmicc_span sp)
{
    static const char *const member_only[] = { "operator=", "operator()", "operator[]", "operator->" };
    const wasmicc_cx_type *obj_ty = NULL;
    wasmicc_cx_expr *obj_ptr = NULL;
    call_set set = { NULL, 0u, 0u, NULL, NULL, 0u };
    wasmicc_cx_sym **syms = NULL;
    size_t cnt = 0u, cap = 0u, i;
    int obj_lval = 0, overloadable = 0, free_ok = 1;

    for (i = 0u; i < acnt; ++i) {
        if (class_of_expr(args[i]) != NULL) {
            cx_complete_class(p, args[i]->type, sp);
            overloadable = 1;
        }
        if (args[i] != NULL && args[i]->type != NULL && args[i]->type->kind == WASMICC_CX_ENUM) overloadable = 1;
    }
    if (!overloadable) return NULL;
    for (i = 0u; i < sizeof(member_only) / sizeof(member_only[0]); ++i) {
        if (strcmp(opname, member_only[i]) == 0) free_ok = 0;
    }

    if (class_of_expr(args[0]) != NULL && class_of_expr(args[0])->cls != NULL) {
        const wasmicc_cx_type *ut = class_of_expr(args[0]);
        cx_template_def *td = cx_find_class_member_template(ut, opname);
        cx_collect_hierarchy_methods(ut, opname, &syms, &cnt, &cap, p->arena);
        for (i = 0u; i < cnt; ++i) (void)add_cand(p, &set, syms[i], NULL, 1u);
        if (td != NULL) add_tmpl_cands(p, &set, td, NULL, 0u, args, acnt, 1u, sp);
        if (set.cnt > 0u) {
            const wasmicc_cx_type *home = ut;
            while (home != NULL && home->cls != NULL && cx_find_class_member(home, opname, -1) == NULL) home = home->cls->base_class;
            for (i = 0u; i < set.cnt; ++i) set.v[i].home = home;
            obj_ty = args[0]->type;
            obj_lval = cx_is_lvalue_expr(args[0]);
            obj_ptr = obj_lval ? cx_make_addr_of(p, args[0], sp)
                : cx_bind_ref_arg(p, wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_qual(p->arena, ut, 1, 0)), args[0], sp);
        }
    }
    if (free_ok) {
        cx_template_def *tmpls = NULL;
        syms = NULL;
        cnt = 0u;
        cap = 0u;
        cx_collect_lexical_cands(p, opname, &syms, &cnt, &cap, &tmpls);
        for (i = 0u; i < acnt; ++i) {
            cx_collect_adl_cands_for_type(p, args[i]->type, opname, &syms, &cnt, &cap, &tmpls);
        }
        for (i = 0u; i < cnt; ++i) (void)add_cand(p, &set, syms[i], NULL, 0u);
        add_tmpl_cands(p, &set, tmpls, NULL, 0u, args, acnt, 0u, sp);
    }
    if (set.cnt == 0u && set.tmpls == NULL) return NULL;
    return resolve_set(p, &set, obj_ptr, obj_ty, obj_lval, 0, opname + 8,
                       builtin_op_possible(p, opname, args, acnt), args, acnt, sp);
}

/* ---------- Operands of built-in operators ---------- */

/* Converts a class value to the number, pointer or function that a built-in operator works on; other is the type beside it. */
wasmicc_cx_expr *cx_scalar_operand(
    cx_parser *p, wasmicc_cx_expr *e, const wasmicc_cx_type *other, wasmicc_span sp)
{
    const wasmicc_cx_type *t = e->type, *found = NULL;
    wasmicc_cx_sym *conv;
    size_t i;
    int several = 0;
    if (!cx_type_is_record(t)) return e;
    for (t = t->unqual_self != NULL ? t->unqual_self : t; t != NULL && t->cls != NULL; t = t->cls->base_class) {
        for (i = 0u; i < t->cls->member_count; ++i) {
            const wasmicc_cx_member *m = &t->cls->members[i];
            const wasmicc_cx_type *ret = m->is_conversion && m->type != NULL ? wasmicc_cx_type_strip_ref(m->type->ret) : NULL;
            if (ret == NULL || m->is_explicit) continue;
            if (!wasmicc_cx_type_is_scalar(ret) && ret->kind != WASMICC_CX_FUNC) continue;
            if (found != NULL && wasmicc_cx_type_equal_unqual(ret, found)) continue;
            if (found != NULL) several = 1;
            if (found == NULL || (other != NULL && wasmicc_cx_type_equal_unqual(ret, other))) found = ret;
        }
    }
    if (found == NULL) return e;
    if (several && (other == NULL || !wasmicc_cx_type_equal_unqual(found, other))) {
        cx_error_types(p, sp, "more than one conversion of '%1' fits here", NULL, e->type, NULL);
    }
    conv = cx_find_conv_op_sym(e->type, found, 0);
    if (conv != NULL) return cx_apply_conv_op(p, conv, e, sp);
    cx_error_types(p, e->span, "'operator %1' can change its object, but this object is const", NULL, found, NULL);
    return e;
}

static int is_null_value(const wasmicc_cx_expr *e)
{
    return e->is_null_const || e->type->kind == WASMICC_CX_NULLPTR ||
           (e->kind == WASMICC_CXEXPR_INT_LIT && e->as.int_lit.val == 0 && wasmicc_cx_type_is_int(e->type));
}

/* Says whether the built-in operator op takes these operands. */
static int operands_fit(cx_parser *p, wasmicc_c_binop op, wasmicc_cx_expr *l, wasmicc_cx_expr *r)
{
    const wasmicc_cx_type *lt = l->type, *rt = r->type;
    int la = wasmicc_cx_type_is_arith(lt), ra = wasmicc_cx_type_is_arith(rt);
    int lp = lt->kind == WASMICC_CX_PTR, rp = rt->kind == WASMICC_CX_PTR;
    int is_equality = op == WASMICC_CBIN_EQ || op == WASMICC_CBIN_NE;
    switch (op) {
    case WASMICC_CBIN_LOGAND:
    case WASMICC_CBIN_LOGOR:
        return (la || lp || lt->kind == WASMICC_CX_MEMPTR) && (ra || rp || rt->kind == WASMICC_CX_MEMPTR);
    case WASMICC_CBIN_ADD:
        return (la && ra) || (lp && wasmicc_cx_type_is_int(rt)) || (rp && wasmicc_cx_type_is_int(lt));
    case WASMICC_CBIN_SUB:
        return (la && ra) || (lp && wasmicc_cx_type_is_int(rt)) ||
               (lp && rp && wasmicc_cx_type_equal_unqual(lt->pointee, rt->pointee));
    case WASMICC_CBIN_MUL:
    case WASMICC_CBIN_DIV:
        return la && ra;
    case WASMICC_CBIN_LT:
    case WASMICC_CBIN_LE:
    case WASMICC_CBIN_GT:
    case WASMICC_CBIN_GE:
    case WASMICC_CBIN_EQ:
    case WASMICC_CBIN_NE:
        if (la && ra) return 1;
        if (lt->kind == WASMICC_CX_ENUM) return wasmicc_cx_type_equal_unqual(lt, rt);
        if (is_equality && (is_null_value(l) || is_null_value(r))) return !(la && !is_null_value(l)) && !(ra && !is_null_value(r));
        return ((lp && rp) || (is_equality && lt->kind == WASMICC_CX_MEMPTR && rt->kind == WASMICC_CX_MEMPTR)) &&
               (cx_can_convert(p, l, rt) || cx_can_convert(p, r, lt) ||
                (lp && wasmicc_cx_type_equal_unqual(lt->pointee, rt->pointee)));
    case WASMICC_CBIN_COMMA:
        return 1;
    default:
        return wasmicc_cx_type_is_int(lt) && wasmicc_cx_type_is_int(rt);
    }
}

/* Checks the conversion of one of two pointers to the base class that the other one points to. */
static void check_pointer_pair(cx_parser *p, const wasmicc_cx_type *a, const wasmicc_cx_type *b, wasmicc_span sp)
{
    if (a->kind != WASMICC_CX_PTR || b->kind != WASMICC_CX_PTR) return;
    a = a->pointee;
    b = b->pointee;
    if (!cx_type_is_record(a) || !cx_type_is_record(b)) return;
    if (cx_is_derived(p, a, b)) cx_check_base_access(p, a, b, sp);
    else if (cx_is_derived(p, b, a)) cx_check_base_access(p, b, a, sp);
}

/* Reports a step from a pointer of type t when what it points to has no size; 0 after an error. */
int cx_check_pointee_size(cx_parser *p, const wasmicc_cx_type *t, wasmicc_span sp)
{
    if (t->kind != WASMICC_CX_PTR || t->pointee == NULL) return 1;
    if (t->pointee->kind != WASMICC_CX_VOID && t->pointee->kind != WASMICC_CX_FUNC) return 1;
    cx_error_types(p, sp, "arithmetic on '%1' is not possible, because what it points to has no size",
                   t->pointee->kind == WASMICC_CX_VOID ? "cast it to 'char *'" : NULL, t, NULL);
    return 0;
}

/* Converts both operands of a built-in operator to values and reports the ones it does not take. */
void cx_fit_operands(cx_parser *p, wasmicc_c_binop op, wasmicc_cx_expr **io_l, wasmicc_cx_expr **io_r, wasmicc_span sp)
{
    const wasmicc_cx_type *lt = (*io_l)->type;
    if (op != WASMICC_CBIN_COMMA) {
        *io_l = cx_scalar_operand(p, *io_l, (*io_r)->type, sp);
        *io_r = cx_scalar_operand(p, *io_r, lt, sp);
    }
    *io_l = cx_decay(p, *io_l);
    *io_r = cx_decay(p, *io_r);
    if ((*io_l)->type == NULL || (*io_r)->type == NULL || cx_type_is_dependent((*io_l)->type) ||
        cx_type_is_dependent((*io_r)->type)) {
        return;
    }
    if (operands_fit(p, op, *io_l, *io_r)) {
        if ((op == WASMICC_CBIN_ADD || op == WASMICC_CBIN_SUB) &&
            (!cx_check_pointee_size(p, (*io_l)->type, sp) || !cx_check_pointee_size(p, (*io_r)->type, sp))) {
            return;
        }
        if (op != WASMICC_CBIN_COMMA && op != WASMICC_CBIN_LOGAND && op != WASMICC_CBIN_LOGOR) {
            check_pointer_pair(p, (*io_l)->type, (*io_r)->type, sp);
        }
        return;
    }
    cx_error_operands(p, sp, cx_binop_to_opname(op) != NULL ? cx_binop_to_opname(op) + 8 : ",", (*io_l)->type, (*io_r)->type);
}

/* The function pointer type that a lambda without captures converts to, else NULL. */
static const wasmicc_cx_type *lambda_pointer_type(cx_parser *p, const wasmicc_cx_type *t)
{
    const wasmicc_cx_member *call;
    if (t == NULL || t->kind != WASMICC_CX_STRUCT || t->cls == NULL || !t->cls->is_captureless_lambda) return NULL;
    call = cx_find_class_member(t, "operator()", WASMICC_CXMEM_METHOD);
    if (call == NULL || call->sym == NULL) return NULL;
    return wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_func(
        p->arena, call->sym->type->ret, call->type->params, call->type->param_count, call->type->is_variadic));
}

/* Converts the operand of a built-in unary operator to a value and reports one it does not take. */
wasmicc_cx_expr *cx_fit_operand(cx_parser *p, wasmicc_c_unop op, wasmicc_cx_expr *e, wasmicc_span sp)
{
    const wasmicc_cx_type *t = op == WASMICC_CUNOP_POS ? lambda_pointer_type(p, e->type) : NULL;
    int ok;
    if (t != NULL) e = cx_coerce_for_target(p, t, e, sp);
    e = cx_decay(p, cx_scalar_operand(p, e, NULL, sp));
    t = e->type;
    if (t == NULL || cx_type_is_dependent(t)) return e;
    switch (op) {
    case WASMICC_CUNOP_DEREF:  ok = t->kind == WASMICC_CX_PTR; break;
    case WASMICC_CUNOP_BITNOT: ok = wasmicc_cx_type_is_int(t); break;
    case WASMICC_CUNOP_POS:    ok = wasmicc_cx_type_is_arith(t) || t->kind == WASMICC_CX_PTR; break;
    default:                   ok = wasmicc_cx_type_is_arith(t); break;
    }
    if (ok && op == WASMICC_CUNOP_DEREF && t->pointee->kind == WASMICC_CX_VOID) {
        cx_error_types(p, sp, "'*' cannot read through '%1'", "cast it to a pointer to the type it points to", t, NULL);
    }
    if (!ok && op == WASMICC_CUNOP_DEREF) cx_error_types(p, sp, "'*' needs a pointer, not '%1'", NULL, t, NULL);
    else if (!ok) cx_error_operands(p, sp, op == WASMICC_CUNOP_BITNOT ? "~" : op == WASMICC_CUNOP_POS ? "+" : "-", t, NULL);
    return e;
}

wasmicc_cx_expr *cx_coerce_for_target(
    cx_parser *p, const wasmicc_cx_type *dst_ty, wasmicc_cx_expr *e, wasmicc_span sp)
{
    cx_ics ics;
    if (e == NULL || dst_ty == NULL) return e;
    if (e->kind == WASMICC_CXEXPR_OVERLOAD_SET) {
        e = cx_decay(p, cx_coerce_overload_for_target(p, e, dst_ty));
    }
    if (e->kind == WASMICC_CXEXPR_BRACED_INIT) {
        return cx_materialize_braced_arg(p, e, dst_ty);
    }
    if (dst_ty->kind == WASMICC_CX_MEMPTR) {
        if (e->is_null_const || e->type->kind == WASMICC_CX_NULLPTR ||
            (e->kind == WASMICC_CXEXPR_INT_LIT && e->as.int_lit.val == 0)) {
            return cx_make_cast(p, dst_ty, e, sp);
        }
        if (e->type != NULL && e->type->kind == WASMICC_CX_MEMPTR) {
            return cx_make_cast(p, dst_ty, e, sp);
        }
    }
    if (dst_ty->kind == WASMICC_CX_PTR && dst_ty->pointee != NULL && dst_ty->pointee->kind == WASMICC_CX_FUNC &&
        e->type != NULL) {
        const wasmicc_cx_type *ut = e->type->unqual_self != NULL ? e->type->unqual_self : e->type;
        if (ut->kind == WASMICC_CX_STRUCT && ut->cls != NULL && ut->cls->is_captureless_lambda) {
            const wasmicc_cx_type *fty = dst_ty->pointee;
            wasmicc_cx_sym *call_sym = lambda_call_as(p, ut, fty, sp);
            if (call_sym != NULL && p->cur_tu != NULL && p->cur_tu_cap != NULL) {
                wasmicc_cx_sym *tsym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
                wasmicc_cx_decl *td = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
                wasmicc_cx_sym **pms = fty->param_count > 0u ? (wasmicc_cx_sym **)wasmicc_arena_alloc(
                    p->arena, fty->param_count * sizeof(wasmicc_cx_sym *)) : NULL;
                wasmicc_cx_sym *lsym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
                wasmicc_cx_stmt *lvd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
                wasmicc_cx_expr *lid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                wasmicc_cx_expr **cargs = (wasmicc_cx_expr **)wasmicc_arena_alloc(
                    p->arena, (fty->param_count + 1u) * sizeof(wasmicc_cx_expr *));
                wasmicc_cx_expr *call_e;
                wasmicc_cx_stmt **bstmts = NULL;
                size_t bcnt = 0u, bcap = 0u, k;
                wasmicc_cx_stmt *blk = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
                wasmicc_cx_expr *fnid;
                tsym->name = cx_fmt_temp_name(p, "__ltramp_", p->temp_counter++);
                tsym->mangled_name = tsym->name; tsym->type = fty; tsym->kind = WASMICC_CXSYM_FUNC;
                tsym->is_static = 1; tsym->span = sp;
                lsym->name = "_lc"; lsym->mangled_name = lsym->name; lsym->type = ut; lsym->kind = WASMICC_CXSYM_LOCAL;
                lvd->as.var_decl.sym = lsym;
                cx_append_stmt(p, &bstmts, &bcnt, &bcap, lvd);
                lid->as.ident.sym = lsym; lid->type = ut;
                cargs[0] = cx_make_addr_of(p, lid, sp);
                for (k = 0u; k < fty->param_count; ++k) {
                    wasmicc_cx_sym *ps = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
                    wasmicc_cx_expr *pe = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                    ps->name = cx_fmt_temp_name(p, "_lp", p->temp_counter++);
                    ps->mangled_name = ps->name; ps->type = fty->params[k]; ps->kind = WASMICC_CXSYM_PARAM;
                    pms[k] = ps;
                    pe->as.ident.sym = ps; pe->type = fty->params[k];
                    cargs[k + 1u] = pe;
                }
                call_e = cx_make_call_expr(p, call_sym, cargs, fty->param_count + 1u, sp);
                if (fty->ret != NULL && fty->ret->kind == WASMICC_CX_VOID) {
                    wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
                    es->as.expr_stmt.expr = call_e;
                    cx_append_stmt(p, &bstmts, &bcnt, &bcap, es);
                } else {
                    wasmicc_cx_stmt *rs = cx_alloc_stmt(p, WASMICC_CXSTMT_RETURN, sp);
                    rs->as.ret_stmt.expr = call_e;
                    cx_append_stmt(p, &bstmts, &bcnt, &bcap, rs);
                }
                blk->as.block.stmts = bstmts; blk->as.block.count = bcnt;
                td->kind = WASMICC_CXDECL_FUNC; td->sym = tsym; td->span = sp;
                td->params = pms; td->param_count = fty->param_count; td->body = blk;
                tsym->constexpr_decl = td;
                cx_append_tu_decl(p, p->cur_tu, td, p->cur_tu_cap);
                fnid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                fnid->as.ident.sym = tsym; fnid->type = fty;
                return cx_make_addr_of(p, fnid, sp);
            }
        }
    }
    if (dst_ty->kind == WASMICC_CX_PTR && e->type != NULL) {
        const wasmicc_cx_type *st = wasmicc_cx_type_decay(p->arena, e->type);
        if (st != NULL && st->kind == WASMICC_CX_PTR &&
            cx_type_is_record(dst_ty->pointee) && cx_type_is_record(st->pointee) &&
            !wasmicc_cx_type_equal_unqual(st->pointee, dst_ty->pointee) &&
            cx_is_derived(p, st->pointee, dst_ty->pointee)) {
            cx_check_base_access(p, st->pointee, dst_ty->pointee, e->span);
            return cx_make_cast(p, dst_ty, e, sp);
        }
    }
    if (cx_type_is_record(dst_ty) && e->type != NULL && cx_type_is_record(e->type) &&
        !wasmicc_cx_type_equal_unqual(e->type, dst_ty) &&
        cx_is_derived(p, e->type, dst_ty)) {
        cx_check_base_access(p, e->type, dst_ty, e->span);
        return cx_step_to_owner_expr(p, e, 0, e->type, dst_ty, sp);
    }
    eval_expr_ics(p, e, dst_ty, &ics);
    if (ics.rank == ICS_USER && ics.user_fn != NULL) {
        e = ics.user_is_ctor
            ? cx_make_object(p, wasmicc_cx_type_strip_ref(dst_ty), &e, 1u, CXINIT_COPY, sp)
            : cx_apply_conv_op(p, ics.user_fn, e, sp);
    }
    return e;
}

wasmicc_cx_expr *cx_coerce_contextual_bool(cx_parser *p, wasmicc_cx_expr *e, wasmicc_span sp)
{
    if (e != NULL && e->type != NULL &&
        (e->type->kind == WASMICC_CX_STRUCT || e->type->kind == WASMICC_CX_UNION)) {
        wasmicc_cx_sym *cs = cx_find_conv_op_sym(e->type, wasmicc_cx_type_prim(WASMICC_CX_BOOL), 1);
        if (cs != NULL) return cx_apply_conv_op(p, cs, e, sp);
        cx_error_types(p, e->span, "cannot convert '%1' to 'bool'", NULL, e->type, NULL);
    }
    return e;
}

const char *cx_binop_to_opname(wasmicc_c_binop op)
{
    switch (op) {
    case WASMICC_CBIN_ADD:        return "operator+";
    case WASMICC_CBIN_SUB:        return "operator-";
    case WASMICC_CBIN_MUL:        return "operator*";
    case WASMICC_CBIN_DIV:        return "operator/";
    case WASMICC_CBIN_MOD:        return "operator%";
    case WASMICC_CBIN_SHL:        return "operator<<";
    case WASMICC_CBIN_SHR:        return "operator>>";
    case WASMICC_CBIN_LT:         return "operator<";
    case WASMICC_CBIN_LE:         return "operator<=";
    case WASMICC_CBIN_GT:         return "operator>";
    case WASMICC_CBIN_GE:         return "operator>=";
    case WASMICC_CBIN_EQ:         return "operator==";
    case WASMICC_CBIN_NE:         return "operator!=";
    case WASMICC_CBIN_BITAND:     return "operator&";
    case WASMICC_CBIN_BITXOR:     return "operator^";
    case WASMICC_CBIN_BITOR:      return "operator|";
    case WASMICC_CBIN_LOGAND:     return "operator&&";
    case WASMICC_CBIN_LOGOR:      return "operator||";
    case WASMICC_CBIN_ASSIGN:     return "operator=";
    case WASMICC_CBIN_ADD_ASSIGN: return "operator+=";
    case WASMICC_CBIN_SUB_ASSIGN: return "operator-=";
    case WASMICC_CBIN_MUL_ASSIGN: return "operator*=";
    case WASMICC_CBIN_DIV_ASSIGN: return "operator/=";
    case WASMICC_CBIN_MOD_ASSIGN: return "operator%=";
    case WASMICC_CBIN_SHL_ASSIGN: return "operator<<=";
    case WASMICC_CBIN_SHR_ASSIGN: return "operator>>=";
    case WASMICC_CBIN_AND_ASSIGN: return "operator&=";
    case WASMICC_CBIN_XOR_ASSIGN: return "operator^=";
    case WASMICC_CBIN_OR_ASSIGN:  return "operator|=";
    case WASMICC_CBIN_COMMA:      return "operator,";
    default: return NULL;
    }
}
