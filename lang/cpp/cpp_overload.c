/* Overload resolution, implicit conversions and overloaded operators. */
#include "cpp_internal.h"

#include <string.h>

typedef struct cx_ics {
    cx_ics_rank_fwd rank;
    int sub;
    wasmicc_cx_sym *user_fn;
    int user_is_ctor;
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

/* ---------- Candidates ---------- */

/* One function considered for a call. */
typedef struct call_cand {
    wasmicc_cx_sym *sym;         /* NULL for a compiler-provided copy constructor */
    wasmicc_cx_member *ctor;     /* the constructor, when one is being chosen */
    const cx_template_def *td;   /* the template it was made from, else NULL */
    const wasmicc_cx_type *fty;
    size_t off;                  /* leading parameters that are not in the argument list */
    size_t skip;                 /* 1 when the first argument is the object of a member operator */
    int viable;
    int this_sub;                /* how well the object fits the member function; lower is better */
    cx_ics *ics;                 /* one conversion for each argument */
} call_cand;

typedef struct call_set {
    call_cand *v;
    size_t cnt;
    size_t cap;
} call_set;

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
    for (td = list; td != NULL; td = td->next_overload) {
        wasmicc_cx_targ_desc *ded = NULL;
        size_t ded_cnt = 0u;
        wasmicc_cx_sym *sym;
        if (!cx_deduce_func_template(p, td, exp_targs, exp_cnt, args + skip, acnt - skip, &ded, &ded_cnt, sp)) continue;
        sym = cx_declare_func_template(p, td, ded, ded_cnt, sp);
        if (sym != NULL) (void)add_cand(p, set, sym, cx_tmpl_canon(td), skip);
    }
}

static const wasmicc_cx_type *cand_param(const call_cand *c, size_t k)
{
    if (k < c->skip) return NULL;
    k = k - c->skip + c->off;
    return k < c->fty->param_count ? c->fty->params[k] : NULL;
}

/* Negative when conversion a is better than b, positive when it is worse. */
static int cmp_ics(const cx_ics *a, const wasmicc_cx_type *da, const cx_ics *b, const wasmicc_cx_type *db)
{
    if (a->rank != b->rank) return a->rank < b->rank ? -1 : 1;
    if (da != NULL && db != NULL && wasmicc_cx_type_is_ref(da) != wasmicc_cx_type_is_ref(db)) return 0;
    return a->sub < b->sub ? -1 : a->sub > b->sub;
}

/* Fills in the conversions of one candidate and says whether it can be called. */
static void rate_cand(
    cx_parser *p, call_cand *c, const wasmicc_cx_type *obj_ty, int obj_is_lval,
    wasmicc_cx_expr *const *args, size_t acnt, int std_only)
{
    const wasmicc_cx_sym *s = c->sym;
    size_t given = acnt - c->skip, u_params, req = 0u, k;
    if (c->fty == NULL || c->fty->kind != WASMICC_CX_FUNC) return;
    if (s != NULL && s->is_member_func && obj_ty != NULL) {
        if (obj_ty->is_const && !s->is_const_method) return;
        if (s->ref_qual == 1 && !obj_is_lval && !s->is_const_method) return;
        if (s->ref_qual == 2 && obj_is_lval) return;
        if (!obj_ty->is_const && s->is_const_method) c->this_sub += 2;
        if (s->ref_qual == 0) c->this_sub += 1;
    }
    u_params = c->fty->param_count > c->off ? c->fty->param_count - c->off : 0u;
    for (k = 0u; k < u_params; ++k) {
        if (s == NULL || s->default_args == NULL || k >= s->default_arg_count || s->default_args[k] == NULL) req = k + 1u;
    }
    if (given < req || (!c->fty->is_variadic && given > u_params)) return;
    c->ics = (cx_ics *)wasmicc_arena_calloc(p->arena, acnt + 1u, sizeof(cx_ics));
    if (c->skip > 0u) c->ics[0].sub = c->this_sub > 1 ? 1 : 0;
    for (k = c->skip; k < acnt; ++k) {
        const wasmicc_cx_type *pt = cand_param(c, k);
        if (pt == NULL) {
            c->ics[k].rank = ICS_ELLIP;
        } else if (std_only) {
            const wasmicc_cx_type *at = args[k]->type;
            eval_std_ics(p, at, cx_is_lvalue_expr(args[k]), at != NULL && at->is_const,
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
        int c = cmp_ics(&a->ics[k], cand_param(a, k), &b->ics[k], cand_param(b, k));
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
        if (c == best || !c->viable || same_function(c->sym, best->sym)) continue;
        if (!cand_is_better(p, best, c, acnt)) *out_ambiguous = 1;
    }
    return best;
}

/* ---------- Constructors ---------- */

/* Picks the constructor of rec for these arguments; the result has no member for a plain copy. */
static const call_cand *pick_ctor(
    cx_parser *p, const wasmicc_cx_type *rec, wasmicc_cx_expr *const *args, size_t acnt,
    int allow_explicit, int std_only, int *out_ambiguous, wasmicc_span sp)
{
    const wasmicc_cx_class_info *ci = rec->cls;
    const wasmicc_cx_type *urec = rec->unqual_self != NULL ? rec->unqual_self : rec;
    call_set set = { NULL, 0u, 0u };
    size_t i;
    int copy_deleted = 0;
    for (i = 0u; i < ci->member_count; ++i) {
        wasmicc_cx_member *m = &ci->members[i];
        call_cand *c;
        if (m->kind == WASMICC_CXMEM_CTOR && m->type != NULL) {
            if (m->is_deleted && m->type->param_count == 1u &&
                wasmicc_cx_type_equal_unqual(wasmicc_cx_type_strip_ref(m->type->params[0]), urec)) {
                copy_deleted = 1;
            }
            if (m->is_explicit && !allow_explicit) continue;
            c = add_cand(p, &set, m->sym, NULL, 0u);
            c->ctor = m;
        } else if (m->kind == WASMICC_CXMEM_TEMPLATE && m->tmpl_def != NULL &&
                   ((cx_template_def *)m->tmpl_def)->is_ctor) {
            cx_template_def *td = (cx_template_def *)m->tmpl_def;
            wasmicc_cx_targ_desc *ded = NULL;
            size_t ded_cnt = 0u;
            wasmicc_cx_sym *sym;
            if (!cx_deduce_func_template(p, td, NULL, 0u, args, acnt, &ded, &ded_cnt, sp)) continue;
            sym = cx_declare_func_template(p, td, ded, ded_cnt, sp);
            if (sym == NULL || sym->fn_body == NULL) continue;
            m = ((cx_fn_body *)sym->fn_body)->member;
            if (m->is_explicit && !allow_explicit) continue;
            if (m->type->param_count == 1u && wasmicc_cx_type_equal_unqual(m->type->params[0], urec)) continue;
            c = add_cand(p, &set, sym, cx_tmpl_canon(td), 0u);
            c->ctor = m;
        } else {
            continue;
        }
        c->fty = m->type;
        c->off = 0u;
    }
    if (acnt == 1u && ci->copy_ctor_sym == NULL && ci->move_ctor_sym == NULL &&
        !ci->has_user_copy_ctor && !ci->has_user_move_ctor && !copy_deleted) {
        const wasmicc_cx_type **pt = (const wasmicc_cx_type **)wasmicc_arena_alloc(p->arena, sizeof(*pt));
        call_cand *c = add_cand(p, &set, NULL, NULL, 0u);
        pt[0] = wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_qual(p->arena, urec, 1, 0));
        c->fty = wasmicc_cx_type_func(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), pt, 1u, 0);
    }
    for (i = 0u; i < set.cnt; ++i) {
        rate_cand(p, &set.v[i], NULL, 0, args, acnt, std_only || set.v[i].ctor == NULL);
    }
    return pick_cand(p, &set, acnt, out_ambiguous);
}

/* Appends the default arguments that the call leaves out. */
static void add_default_args(
    cx_parser *p, const wasmicc_cx_type *fty, const wasmicc_cx_sym *sym, wasmicc_cx_expr ***io_args, size_t *io_acnt)
{
    size_t acnt = *io_acnt;
    wasmicc_cx_expr **na;
    if (fty == NULL || sym == NULL || sym->default_args == NULL || acnt >= fty->param_count) return;
    na = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, fty->param_count * sizeof(wasmicc_cx_expr *));
    if (acnt > 0u) memcpy(na, *io_args, acnt * sizeof(wasmicc_cx_expr *));
    while (acnt < fty->param_count && acnt < sym->default_arg_count && sym->default_args[acnt] != NULL) {
        na[acnt] = cx_decay(p, sym->default_args[acnt]);
        acnt++;
    }
    *io_args = na;
    *io_acnt = acnt;
}

wasmicc_cx_member *cx_select_class_ctor_ex(
    cx_parser *p, const wasmicc_cx_type *rec, wasmicc_cx_expr ***io_args, size_t *io_acnt,
    int allow_explicit, wasmicc_span sp)
{
    const call_cand *best;
    int ambiguous = 0;
    if (rec == NULL || rec->cls == NULL) return NULL;
    best = pick_ctor(p, rec, *io_args, *io_acnt, allow_explicit, 0, &ambiguous, sp);
    if (best == NULL || best->ctor == NULL) return NULL;
    if (ambiguous) cx_error_always(p, sp, "call to constructor is ambiguous", NULL);
    cx_check_member_access(p, rec, best->ctor, sp);
    if (best->ctor->is_deleted) cx_error_always(p, sp, "call to deleted constructor", NULL);
    cx_use_fn(p, best->sym);
    add_default_args(p, best->ctor->type, best->sym, io_args, io_acnt);
    return best->ctor;
}

wasmicc_cx_member *cx_select_class_ctor(
    cx_parser *p, const wasmicc_cx_type *rec, wasmicc_cx_expr ***io_args, size_t *io_acnt, wasmicc_span sp)
{
    return cx_select_class_ctor_ex(p, rec, io_args, io_acnt, 1, sp);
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
        if (!cx_deduce_from_func_type(p, td, exp, exp_cnt, is_fn ? fty : NULL, &args, &cnt, e->span)) continue;
        if (best != NULL && (!is_fn || cx_tmpl_compare(p, td, best, fty->param_count) <= 0)) {
            if (!is_fn) return NULL;
            continue;
        }
        best = td;
        best_args = args;
        best_cnt = cnt;
    }
    return best != NULL ? cx_declare_func_template(p, best, best_args, best_cnt, e->span) : NULL;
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
    if (pick == NULL) pick = pick_tmpl_for_target(p, e, fty);
    if (pick == NULL && e->as.overload_set.count > 0u) pick = e->as.overload_set.syms[0];
    if (pick == NULL) {
        cx_error_always(p, e->span, "cannot tell which function template instance is meant", NULL);
        return cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, e->span);
    }
    cx_use_fn(p, pick);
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
        return 1;
    case WASMICC_CXEXPR_MEMBER:
        return e->as.member.is_arrow || cx_is_lvalue_expr(e->as.member.base);
    case WASMICC_CXEXPR_UNARY:
        return e->as.unary.op == WASMICC_CUNOP_DEREF ||
               e->as.unary.op == WASMICC_CUNOP_PRE_INC ||
               e->as.unary.op == WASMICC_CUNOP_PRE_DEC;
    case WASMICC_CXEXPR_BINARY:
        return e->as.binary.op == WASMICC_CBIN_ASSIGN ||
               (e->as.binary.op >= WASMICC_CBIN_ADD_ASSIGN && e->as.binary.op <= WASMICC_CBIN_SHR_ASSIGN);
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
    if (ref_ty->kind == WASMICC_CX_RREF) {
        if (rhs->is_xvalue && rhs->kind == WASMICC_CXEXPR_UNARY && rhs->as.unary.op == WASMICC_CUNOP_DEREF) {
            wasmicc_cx_expr *addr = rhs->as.unary.operand;
            const wasmicc_cx_type *rt = rhs->type;
            if (rt != NULL && cx_type_is_record(rt) && cx_type_is_record(pt) &&
                !wasmicc_cx_type_equal_unqual(rt, pt) && cx_is_derived(rt, pt)) {
                uint32_t off = cx_compute_base_offset(rt, pt);
                return cx_adjust_ptr_offset(p, addr, wasmicc_cx_type_ptr(p->arena, pt), (int32_t)off, sp);
            }
            return cx_make_cast(p, wasmicc_cx_type_ptr(p->arena, pt), addr, sp);
        }
        if (cx_is_lvalue_expr(rhs)) {
            cx_error_always(p, sp, "cannot bind rvalue reference to lvalue", NULL);
        }
    } else if (cx_is_lvalue_expr(rhs)) {
        wasmicc_cx_expr *addr = cx_make_addr_of(p, rhs, sp);
        const wasmicc_cx_type *rt = rhs->type;
        if (rt != NULL && cx_type_is_record(rt) && cx_type_is_record(pt) &&
            !wasmicc_cx_type_equal_unqual(rt, pt) && cx_is_derived(rt, pt)) {
            uint32_t off = cx_compute_base_offset(rt, pt);
            return cx_adjust_ptr_offset(p, addr, wasmicc_cx_type_ptr(p->arena, pt), (int32_t)off, sp);
        }
        addr->type = wasmicc_cx_type_ptr(p->arena, pt);
        return addr;
    }
    if (ref_ty->kind == WASMICC_CX_LREF && !pt->is_const) {
        cx_error_always(p, sp, "cannot bind non-const lvalue reference to temporary", NULL);
    }
    if (rhs->kind == WASMICC_CXEXPR_STMT_EXPR && rhs->as.stmt_expr.value != NULL &&
        cx_is_lvalue_expr(rhs->as.stmt_expr.value) && (ref_ty->kind == WASMICC_CX_RREF || pt->is_const)) {
        wasmicc_cx_expr *val_e = rhs->as.stmt_expr.value;
        const wasmicc_cx_type *rt = val_e->type;
        wasmicc_cx_expr *addr = cx_make_addr_of(p, val_e, sp);
        wasmicc_cx_expr *se = cx_alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
        if (rt != NULL && cx_type_is_record(rt) && cx_type_is_record(pt) &&
            !wasmicc_cx_type_equal_unqual(rt, pt) && cx_is_derived(rt, pt)) {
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
    {
        wasmicc_cx_expr *mt = cx_alloc_expr(p, WASMICC_CXEXPR_MAT_TEMP, sp);
        wasmicc_cx_expr *val = cx_decay(p, rhs);
        if (val->type != NULL && pt->c_type != NULL && val->type->c_type != pt->c_type &&
            wasmicc_cx_type_is_scalar(pt) && wasmicc_cx_type_is_scalar(val->type)) {
            val = cx_make_cast(p, wasmicc_cx_type_unqual(p->arena, pt), val, sp);
        } else if (val->type != NULL && cx_type_is_record(val->type) && cx_type_is_record(pt) &&
                   !wasmicc_cx_type_equal_unqual(val->type, pt) && cx_is_derived(val->type, pt)) {
            val = cx_step_to_owner_expr(p, val, 0, val->type, pt, sp);
        }
        mt->as.mat_temp.expr = val;
        mt->as.mat_temp.val_type = wasmicc_cx_type_unqual(p->arena, pt);
        mt->type = wasmicc_cx_type_ptr(p->arena, pt);
        return mt;
    }
}

static void eval_std_ics(
    cx_parser *p, const wasmicc_cx_type *st, int st_lval, int st_const,
    int st_is_null, const wasmicc_cx_type *dst, cx_ics *out)
{
    const wasmicc_cx_type *dt = wasmicc_cx_type_strip_ref(dst);
    out->rank = ICS_BAD;
    out->sub = 0;
    out->user_fn = NULL;
    out->user_is_ctor = 0;
    if (st == NULL || dt == NULL) return;

    if (dst->kind == WASMICC_CX_RREF) {
        if (st_lval) return;
        if (dst->pointee != NULL && st_const && !dst->pointee->is_const) return;
        if (wasmicc_cx_type_equal_unqual(st, dt)) {
            out->rank = ICS_EXACT;
            out->sub = (dst->pointee != NULL && dst->pointee->is_const && !st_const) ? 1 : 0;
            return;
        }
        if (cx_type_is_record(st) && cx_type_is_record(dt) && cx_is_derived(st, dt)) {
            out->rank = ICS_CONV;
            out->sub = 0;
            return;
        }
        return;
    }

    if (dst->kind == WASMICC_CX_LREF) {
        if (dst->pointee != NULL && !dst->pointee->is_const) {
            if (!st_lval || st_const) return;
            if (wasmicc_cx_type_equal_unqual(st, dt)) {
                out->rank = ICS_EXACT;
                out->sub = 0;
                return;
            }
            if (cx_type_is_record(st) && cx_type_is_record(dt) &&
                cx_is_derived(st, dt)) {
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
            cx_is_derived(st, dt)) {
            out->rank = ICS_CONV;
            out->sub = st_lval ? 0 : 1;
            return;
        }
    }

    st = wasmicc_cx_type_decay(p->arena, st);
    if (wasmicc_cx_type_equal_unqual(st, dt)) {
        out->rank = ICS_EXACT;
        if (st->kind == WASMICC_CX_PTR && dt->kind == WASMICC_CX_PTR &&
            st->pointee != NULL && dt->pointee != NULL) {
            if (st->pointee->is_const && !dt->pointee->is_const) { out->rank = ICS_BAD; return; }
            out->sub = (!st->pointee->is_const && dt->pointee->is_const) ? 1 : 0;
        }
        return;
    }

    if (cx_type_is_record(st) && cx_type_is_record(dt) &&
        cx_is_derived(st, dt)) {
        out->rank = ICS_CONV;
        out->sub = 0;
        return;
    }

    /* Qualification conversion T* -> const T*, Derived* -> Base*, T* -> void* */
    if (st->kind == WASMICC_CX_PTR && dt->kind == WASMICC_CX_PTR) {
        if (st_is_null) {
            out->rank = ICS_CONV; out->sub = 1; return;
        }
        if (st->pointee != NULL && dt->pointee != NULL) {
            if (st->pointee->is_const && !dt->pointee->is_const) return;
            if (wasmicc_cx_type_equal_unqual(st->pointee, dt->pointee)) {
                out->rank = ICS_EXACT;
                out->sub = (!st->pointee->is_const && dt->pointee->is_const) ? 1 : 0;
                return;
            }
            if (cx_type_is_record(st->pointee) && cx_type_is_record(dt->pointee) &&
                cx_is_derived(st->pointee, dt->pointee)) {
                out->rank = ICS_CONV; out->sub = 0; return;
            }
            if (dt->pointee->kind == WASMICC_CX_VOID) {
                out->rank = ICS_CONV; out->sub = 2; return;
            }
        }
        return;
    }
    if (dt->kind == WASMICC_CX_PTR && dt->pointee != NULL && dt->pointee->kind == WASMICC_CX_FUNC &&
        st->kind == WASMICC_CX_STRUCT && st->cls != NULL && st->cls->is_captureless_lambda) {
        out->rank = ICS_CONV; out->sub = 0; return;
    }
    if (dt->kind == WASMICC_CX_PTR && st_is_null) {
        out->rank = ICS_CONV; out->sub = 1; return;
    }
    if (dt->kind == WASMICC_CX_MEMPTR) {
        if (st_is_null) {
            out->rank = ICS_CONV; out->sub = 1; return;
        }
        if (st->kind == WASMICC_CX_MEMPTR &&
            wasmicc_cx_type_equal_unqual(st->pointee, dt->pointee)) {
            if (wasmicc_cx_type_equal_unqual(st->owner_class, dt->owner_class)) {
                out->rank = ICS_EXACT; out->sub = 0; return;
            }
            if (st->owner_class != NULL && dt->owner_class != NULL &&
                cx_is_derived(dt->owner_class, st->owner_class)) {
                out->rank = ICS_CONV; out->sub = 0; return;
            }
        }
    }

    /* Integral promotions & float->double promotion */
    if ((st->kind == WASMICC_CX_BOOL || st->kind == WASMICC_CX_CHAR ||
         st->kind == WASMICC_CX_SCHAR || st->kind == WASMICC_CX_UCHAR ||
         st->kind == WASMICC_CX_WCHAR || st->kind == WASMICC_CX_CHAR16 ||
         st->kind == WASMICC_CX_SHORT || st->kind == WASMICC_CX_USHORT ||
         (st->kind == WASMICC_CX_ENUM && !st->is_scoped_enum)) &&
        dt->kind == WASMICC_CX_INT) {
        out->rank = ICS_PROMO; out->sub = 0; return;
    }
    if ((st->kind == WASMICC_CX_FLOAT && dt->kind == WASMICC_CX_DOUBLE) ||
        (st->kind == WASMICC_CX_CHAR32 && dt->kind == WASMICC_CX_UINT)) {
        out->rank = ICS_PROMO; out->sub = 0; return;
    }

    /* Standard arithmetic & pointer->bool conversions */
    if (wasmicc_cx_type_is_arith(st) && wasmicc_cx_type_is_arith(dt)) {
        out->rank = ICS_CONV;
        out->sub = (dt->kind == WASMICC_CX_BOOL) ? 1 : 0;
        return;
    }
    if (st->kind == WASMICC_CX_PTR && dt->kind == WASMICC_CX_BOOL) {
        out->rank = ICS_CONV; out->sub = 2; return;
    }
}

int cx_is_convertible_ty(cx_parser *p, const wasmicc_cx_type *from, const wasmicc_cx_type *to)
{
    const wasmicc_cx_type *uf, *ut;
    cx_ics ics;
    if (from == NULL || to == NULL) return 0;
    uf = wasmicc_cx_type_strip_ref(from);
    ut = wasmicc_cx_type_strip_ref(to);
    if (uf->kind == WASMICC_CX_VOID && ut->kind == WASMICC_CX_VOID) return 1;
    if (uf->kind == WASMICC_CX_VOID || ut->kind == WASMICC_CX_VOID) return 0;
    if (to->kind == WASMICC_CX_LREF) {
        int is_lv = (from->kind == WASMICC_CX_LREF);
        eval_std_ics(p, uf, is_lv, uf->is_const, 0, to, &ics);
        return ics.rank != ICS_BAD;
    }
    if (to->kind == WASMICC_CX_RREF) {
        int is_lv = (from->kind == WASMICC_CX_LREF);
        eval_std_ics(p, uf, is_lv, uf->is_const, 0, to, &ics);
        return ics.rank != ICS_BAD;
    }
    eval_std_ics(p, wasmicc_cx_type_decay(p->arena, uf), 0, 0, 0, to, &ics);
    return ics.rank != ICS_BAD;
}

static void eval_expr_ics(cx_parser *p, wasmicc_cx_expr *arg, const wasmicc_cx_type *dst, cx_ics *out)
{
    const wasmicc_cx_type *dt = wasmicc_cx_type_strip_ref(dst);
    out->rank = ICS_BAD;
    out->sub = 0;
    out->user_fn = NULL;
    out->user_is_ctor = 0;
    if (arg == NULL || dst == NULL) return;

    if (arg->kind == WASMICC_CXEXPR_BRACED_INIT) {
        const wasmicc_cx_type *il_elem = NULL;
        if (cx_is_init_list_type(dt, &il_elem)) {
            out->rank = ICS_EXACT; out->sub = 0; return;
        }
        if (dt != NULL && (dt->kind == WASMICC_CX_STRUCT || dt->kind == WASMICC_CX_UNION)) {
            out->rank = ICS_EXACT; out->sub = 0; return;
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
        p, arg->type, cx_is_lvalue_expr(arg), arg->type != NULL ? arg->type->is_const : 0,
        arg->is_null_const, dst, out);
    if (out->rank != ICS_BAD) return;

    /* User-defined conversion operator on arg->type */
    if (arg->type != NULL && (arg->type->kind == WASMICC_CX_STRUCT || arg->type->kind == WASMICC_CX_UNION)) {
        wasmicc_cx_sym *cs = cx_find_conv_op_sym(arg->type, dt, 0);
        if (cs != NULL) {
            out->rank = ICS_USER;
            out->sub = (cs->type != NULL && cs->type->ret != NULL &&
                        wasmicc_cx_type_equal_unqual(cs->type->ret, dt)) ? 0 : 1;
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
            out->sub = (int)c->ics[0].rank;
            out->user_fn = c->sym;
            out->user_is_ctor = 1;
        }
    }
}

wasmicc_cx_expr *cx_materialize_braced_arg(
    cx_parser *p, const wasmicc_cx_expr *b, const wasmicc_cx_type *target_ty)
{
    const wasmicc_cx_type *dt = wasmicc_cx_type_unqual(p->arena, wasmicc_cx_type_strip_ref(target_ty));
    const wasmicc_cx_type *il_elem = NULL;
    wasmicc_span sp = b->span;
    if (cx_is_init_list_type(dt, &il_elem)) {
        return cx_build_initializer_list_expr(p, dt, il_elem, b->as.braced_init.elems, b->as.braced_init.elem_count, sp);
    }
    if (dt != NULL && (dt->kind == WASMICC_CX_STRUCT || dt->kind == WASMICC_CX_UNION)) {
        wasmicc_cx_sym *tmp = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        wasmicc_cx_stmt **stmts = NULL;
        size_t cnt = 0u, cap = 0u;
        wasmicc_cx_stmt *vd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
        wasmicc_cx_expr *rid, *se;
        tmp->name = cx_fmt_temp_name(p, "_btmp", p->temp_counter++);
        tmp->mangled_name = tmp->name; tmp->type = dt; tmp->kind = WASMICC_CXSYM_LOCAL;
        if (dt->cls != NULL && dt->cls->has_user_ctor) {
            wasmicc_cx_expr *tid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
            vd->as.var_decl.sym = tmp;
            cx_append_stmt(p, &stmts, &cnt, &cap, vd);
            tid->as.ident.sym = tmp; tid->type = dt;
            cx_append_stmt(p, &stmts, &cnt, &cap, cx_emit_object_init_stmts(
                p, cx_make_addr_of(p, tid, sp), dt, b->as.braced_init.elems, b->as.braced_init.elem_count, sp));
        } else {
            wasmicc_cx_expr *il = cx_alloc_expr(p, WASMICC_CXEXPR_INIT_LIST, sp);
            wasmicc_cx_init_item *items = NULL;
            size_t icnt_l = 0u, icap_l = 0u, ai = 0u;
            if (b->as.braced_init.elem_count > 0u && dt->c_type != NULL) {
                cx_append_agg_init_flat(p, dt, b->as.braced_init.elems, b->as.braced_init.elem_count,
                                     &ai, 0u, &items, &icnt_l, &icap_l);
            }
            il->as.init_list.items = items;
            il->as.init_list.item_count = icnt_l;
            il->type = dt;
            vd->as.var_decl.sym = tmp;
            vd->as.var_decl.init = il;
            cx_append_stmt(p, &stmts, &cnt, &cap, vd);
        }
        rid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        rid->as.ident.sym = tmp; rid->type = dt;
        se = cx_alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
        se->as.stmt_expr.stmts = stmts; se->as.stmt_expr.count = cnt;
        se->as.stmt_expr.value = rid; se->type = dt;
        return se;
    }
    if (b->as.braced_init.elem_count >= 1u) return cx_decay(p, b->as.braced_init.elems[0]);
    return cx_make_cast(p, dt, cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp), sp);
}

wasmicc_cx_expr *cx_apply_conv_op(
    cx_parser *p, wasmicc_cx_sym *conv_sym, wasmicc_cx_expr *obj, wasmicc_span sp)
{
    wasmicc_cx_expr **aa = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_expr *));
    aa[0] = cx_is_lvalue_expr(obj) ? cx_make_addr_of(p, obj, sp)
        : cx_bind_ref_arg(p, wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_qual(p->arena, obj->type, 1, 0)), obj, sp);
    return cx_make_call_expr(p, conv_sym, aa, 1u, sp);
}

static wasmicc_cx_expr *apply_converting_ctor(
    cx_parser *p, wasmicc_cx_sym *ctor_sym, const wasmicc_cx_type *dst_ty, wasmicc_cx_expr *arg, wasmicc_span sp)
{
    wasmicc_cx_sym *tmp = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    wasmicc_cx_stmt **stmts = NULL;
    size_t cnt = 0u, cap = 0u, acnt = 1u;
    wasmicc_cx_expr **args = &arg;
    wasmicc_cx_stmt *vd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
    wasmicc_cx_stmt *cs = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
    wasmicc_cx_expr *tid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    wasmicc_cx_expr *se;
    const wasmicc_cx_type *dt = wasmicc_cx_type_unqual(p->arena, wasmicc_cx_type_strip_ref(dst_ty));
    tmp->name = cx_fmt_temp_name(p, "_ctmp", p->temp_counter++);
    tmp->mangled_name = tmp->name; tmp->type = dt; tmp->kind = WASMICC_CXSYM_LOCAL;
    vd->as.var_decl.sym = tmp;
    cx_append_stmt(p, &stmts, &cnt, &cap, vd);
    tid->as.ident.sym = tmp; tid->type = dt;
    cx_use_fn(p, ctor_sym);
    if (ctor_sym->default_arg_count > 1u) {
        size_t k;
        args = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, ctor_sym->default_arg_count * sizeof(wasmicc_cx_expr *));
        args[0] = arg;
        for (k = 1u; ctor_sym->default_args != NULL && k < ctor_sym->default_arg_count; ++k) {
            args[acnt++] = ctor_sym->default_args[k];
        }
    }
    cs->as.expr_stmt.expr = cx_make_ctor_call_with_this(p, ctor_sym, NULL, cx_make_addr_of(p, tid, sp), args, acnt, sp);
    cx_append_stmt(p, &stmts, &cnt, &cap, cs);
    se = cx_alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
    se->as.stmt_expr.stmts = stmts; se->as.stmt_expr.count = cnt;
    se->as.stmt_expr.value = tid; se->type = dt;
    return se;
}

/* Converts one call argument to the parameter type pt; pt is NULL for a variable argument. */
static wasmicc_cx_expr *convert_arg(
    cx_parser *p, const wasmicc_cx_type *pt, wasmicc_cx_expr *a, const cx_ics *ics)
{
    if (a->kind == WASMICC_CXEXPR_BRACED_INIT && pt != NULL) {
        a = cx_materialize_braced_arg(p, a, pt);
    } else if (ics->rank == ICS_USER && ics->user_fn != NULL) {
        a = ics->user_is_ctor
            ? apply_converting_ctor(p, ics->user_fn, pt, a, a->span)
            : cx_apply_conv_op(p, ics->user_fn, a, a->span);
    }
    if (pt != NULL && wasmicc_cx_type_is_ref(pt)) {
        return cx_bind_ref_arg(p, pt, a, a->span);
    } else if (pt != NULL && cx_type_is_record(pt) && a->type != NULL &&
               wasmicc_cx_type_equal_unqual(a->type, pt) &&
               (cx_is_lvalue_expr(a) || a->is_xvalue) &&
               (cx_type_needs_copy_move_ctor(pt, a->is_xvalue) ||
                (pt->cls != NULL && (pt->cls->has_user_move_ctor || pt->cls->has_user_move_assign)))) {
        const wasmicc_cx_type *ut = wasmicc_cx_type_unqual(p->arena, pt);
        wasmicc_cx_sym *ptmp = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        wasmicc_cx_stmt **pstmts = NULL;
        size_t pcnt_s = 0u, pcap_s = 0u;
        wasmicc_cx_stmt *vd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, a->span);
        wasmicc_cx_expr *pid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, a->span);
        wasmicc_cx_expr *se = cx_alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, a->span);
        wasmicc_cx_stmt *inits;
        ptmp->name = cx_fmt_temp_name(p, "_parg", p->temp_counter++);
        ptmp->mangled_name = ptmp->name; ptmp->type = ut; ptmp->kind = WASMICC_CXSYM_LOCAL;
        vd->as.var_decl.sym = ptmp;
        cx_append_stmt(p, &pstmts, &pcnt_s, &pcap_s, vd);
        pid->as.ident.sym = ptmp; pid->type = ut;
        inits = cx_emit_object_init_stmts_ex(p, cx_make_addr_of(p, pid, a->span), ut, &a, 1u, 0, a->span);
        if (inits != NULL) cx_append_stmt(p, &pstmts, &pcnt_s, &pcap_s, inits);
        if (wasmicc_cx_type_has_dtor(ut)) {
            wasmicc_cx_sym *asym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
            wasmicc_cx_stmt *sa = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, a->span);
            wasmicc_cx_expr *ae = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, a->span);
            wasmicc_cx_expr *aid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, a->span);
            wasmicc_cx_expr *one = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, a->span);
            asym->name = cx_fmt_temp_name(p, "_pact", p->temp_counter++);
            asym->mangled_name = asym->name; asym->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
            asym->kind = WASMICC_CXSYM_LOCAL;
            aid->as.ident.sym = asym; aid->type = asym->type;
            one->as.int_lit.val = 1; one->type = asym->type;
            ae->as.binary.op = WASMICC_CBIN_ASSIGN; ae->as.binary.lhs = aid; ae->as.binary.rhs = one;
            ae->type = asym->type; sa->as.expr_stmt.expr = ae;
            pstmts[0] = sa;
            if (p->full_temp_count == p->full_temp_cap) {
                size_t nc = p->full_temp_cap == 0u ? 8u : p->full_temp_cap * 2u;
                cx_temp_item *nt = (cx_temp_item *)wasmicc_arena_alloc(p->arena, nc * sizeof(cx_temp_item));
                if (p->full_temp_count > 0u) memcpy(nt, p->full_temps, p->full_temp_count * sizeof(cx_temp_item));
                p->full_temps = nt; p->full_temp_cap = nc;
            }
            p->full_temps[p->full_temp_count].sym = ptmp;
            p->full_temps[p->full_temp_count].active_sym = asym;
            p->full_temps[p->full_temp_count].ty = ut;
            p->full_temp_count++;
        }
        se->as.stmt_expr.stmts = pstmts; se->as.stmt_expr.count = pcnt_s;
        se->as.stmt_expr.value = pid; se->type = ut;
        return se;
    } else {
        if (pt != NULL) a = cx_coerce_for_target(p, pt, a, a->span);
        return cx_decay(p, a);
    }
}

/* Converts a constructor argument to the type of its parameter. */
wasmicc_cx_expr *cx_convert_arg(cx_parser *p, const wasmicc_cx_type *pt, wasmicc_cx_expr *a)
{
    cx_ics ics;
    memset(&ics, 0, sizeof(ics));
    if (pt != NULL) eval_expr_ics(p, a, pt, &ics);
    return convert_arg(p, pt, a, &ics);
}

/* Chooses among set and builds the call; returns NULL without an error when optional and none fits. */
static wasmicc_cx_expr *resolve_set(
    cx_parser *p, call_set *set, wasmicc_cx_expr *bound_this, const wasmicc_cx_type *obj_ty, int obj_is_lval,
    int is_qualified, int optional, wasmicc_cx_expr **raw_args, size_t raw_acnt, wasmicc_span sp)
{
    size_t i, k;
    const call_cand *best;
    const cx_ics *best_ics;
    int ambiguous = 0;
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
        bad = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        bad->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
        cx_error_always(p, sp, "no matching function for call", NULL);
        return bad;
    }
    if (ambiguous) cx_error_always(p, sp, "call to overloaded function is ambiguous", NULL);
    chosen = best->sym;
    best_ics = best->ics + best->skip;
    raw_args += best->skip;
    raw_acnt -= best->skip;
    if (chosen->is_deleted) cx_error_always(p, sp, "call to deleted function", NULL);
    cx_use_fn(p, chosen);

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
            cx_is_derived(bound_this->type->pointee, fty->params[0]->pointee)) {
            uint32_t off = cx_compute_base_offset(bound_this->type->pointee, fty->params[0]->pointee);
            bound_this = cx_adjust_ptr_offset(p, bound_this, fty->params[0], (int32_t)off, sp);
        }
        final_args[0] = bound_this;
    }
    for (k = 0u; k < raw_acnt; ++k) {
        const wasmicc_cx_type *pt = (fty != NULL && (k + param_off) < fty->param_count)
            ? fty->params[k + param_off] : NULL;
        final_args[k + param_off] = convert_arg(p, pt, raw_args[k], &best_ics[k]);
    }
    if (fty != NULL && param_off + raw_acnt < total_acnt && chosen->default_args != NULL) {
        for (k = raw_acnt; param_off + k < total_acnt; ++k) {
            wasmicc_cx_expr *da = (k < chosen->default_arg_count && chosen->default_args[k] != NULL)
                ? chosen->default_args[k] : cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
            const wasmicc_cx_type *pt = fty->params[k + param_off];
            final_args[k + param_off] = (pt != NULL && wasmicc_cx_type_is_ref(pt))
                ? cx_bind_ref_arg(p, pt, da, sp) : cx_decay(p, da);
        }
    }

    if (!is_qualified && chosen->is_member_func && chosen->is_virtual && chosen->vslot >= 0) {
        call = cx_emit_virtual_call_expr(p, chosen->vslot, fty, final_args, total_acnt, sp);
    } else {
        call = cx_make_call_expr(p, chosen, final_args, total_acnt, sp);
    }
    if (call->type != NULL && wasmicc_cx_type_is_ref(call->type)) {
        wasmicc_cx_expr *d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
        d->as.unary.op = WASMICC_CUNOP_DEREF;
        d->as.unary.operand = call;
        d->type = call->type->pointee;
        if (call->type->kind == WASMICC_CX_RREF) d->is_xvalue = 1;
        return d;
    }
    return call;
}

wasmicc_cx_expr *cx_resolve_and_build_call_tmpl(
    cx_parser *p, wasmicc_cx_sym *const *in_cands, size_t in_cnt,
    void *tmpl_cands, const wasmicc_cx_targ_desc *exp_targs, size_t exp_cnt,
    wasmicc_cx_expr *bound_this, const wasmicc_cx_type *obj_ty, int obj_is_lval,
    int is_qualified, wasmicc_cx_expr **raw_args, size_t raw_acnt, wasmicc_span sp)
{
    call_set set = { NULL, 0u, 0u };
    size_t i;
    for (i = 0u; i < in_cnt; ++i) (void)add_cand(p, &set, in_cands[i], NULL, 0u);
    add_tmpl_cands(p, &set, (cx_template_def *)tmpl_cands, exp_targs, exp_cnt, raw_args, raw_acnt, 0u, sp);
    return resolve_set(p, &set, bound_this, obj_ty, obj_is_lval, is_qualified, 0, raw_args, raw_acnt, sp);
}

wasmicc_cx_expr *cx_resolve_and_build_call(
    cx_parser *p, wasmicc_cx_sym *const *cands, size_t cand_cnt,
    wasmicc_cx_expr *bound_this, const wasmicc_cx_type *obj_ty, int obj_is_lval,
    wasmicc_cx_expr **raw_args, size_t raw_acnt, wasmicc_span sp)
{
    return cx_resolve_and_build_call_tmpl(
        p, cands, cand_cnt, NULL, NULL, 0u, bound_this, obj_ty, obj_is_lval, 0, raw_args, raw_acnt, sp);
}

static const wasmicc_cx_type *class_of_expr(const wasmicc_cx_expr *e)
{
    const wasmicc_cx_type *t = e != NULL ? e->type : NULL;
    if (t == NULL || (t->kind != WASMICC_CX_STRUCT && t->kind != WASMICC_CX_UNION)) return NULL;
    return t->unqual_self != NULL ? t->unqual_self : t;
}

/* Says whether the built-in operator may still apply when no overload does. */
static int builtin_op_possible(const char *opname, wasmicc_cx_expr *const *args, size_t acnt)
{
    int has_class = 0;
    size_t i, k;
    if (strcmp(opname, "operator=") == 0 || strcmp(opname, "operator,") == 0) return 1;
    for (i = 0u; i < acnt; ++i) {
        const wasmicc_cx_type *t = class_of_expr(args[i]);
        if (t == NULL || t->cls == NULL) continue;
        has_class = 1;
        for (k = 0u; k < t->cls->member_count; ++k) {
            if (t->cls->members[k].is_conversion) return 1;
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
    call_set set = { NULL, 0u, 0u };
    wasmicc_cx_sym **syms = NULL;
    size_t cnt = 0u, cap = 0u, i;
    int obj_lval = 0, overloadable = 0, free_ok = 1;

    for (i = 0u; i < acnt; ++i) {
        if (class_of_expr(args[i]) != NULL) overloadable = 1;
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
    if (set.cnt == 0u) return NULL;
    return resolve_set(p, &set, obj_ptr, obj_ty, obj_lval, 0, builtin_op_possible(opname, args, acnt), args, acnt, sp);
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
        if (e->is_null_const || (e->kind == WASMICC_CXEXPR_INT_LIT && e->as.int_lit.val == 0)) {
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
            const wasmicc_cx_member *opm = cx_find_class_member(ut, "operator()", WASMICC_CXMEM_METHOD);
            const wasmicc_cx_type *fty = dst_ty->pointee;
            if (opm != NULL && opm->sym != NULL && p->cur_tu != NULL && p->cur_tu_cap != NULL) {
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
                call_e = cx_make_call_expr(p, opm->sym, cargs, fty->param_count + 1u, sp);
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
            cx_is_derived(st->pointee, dst_ty->pointee)) {
            return cx_make_cast(p, dst_ty, e, sp);
        }
    }
    if (cx_type_is_record(dst_ty) && e->type != NULL && cx_type_is_record(e->type) &&
        !wasmicc_cx_type_equal_unqual(e->type, dst_ty) &&
        cx_is_derived(e->type, dst_ty)) {
        return cx_step_to_owner_expr(p, e, 0, e->type, dst_ty, sp);
    }
    eval_expr_ics(p, e, dst_ty, &ics);
    if (ics.rank == ICS_USER && ics.user_fn != NULL) {
        e = ics.user_is_ctor
            ? apply_converting_ctor(p, ics.user_fn, dst_ty, e, sp)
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
