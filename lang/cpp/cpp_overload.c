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

static void eval_expr_ics(cx_parser *p, const wasmicc_cx_expr *arg, const wasmicc_cx_type *dst, cx_ics *out);

wasmicc_cx_member *cx_select_class_ctor_ex(
    cx_parser *p, const wasmicc_cx_type *rec, wasmicc_cx_expr ***io_args, size_t *io_acnt,
    int allow_explicit, wasmicc_span sp)
{
    const wasmicc_cx_class_info *ci;
    size_t i, k;
    int best_idx = -1;
    cx_ics best_ics[32];
    wasmicc_cx_member *best = NULL;
    size_t acnt = *io_acnt;
    if (rec == NULL || rec->cls == NULL) return NULL;
    ci = rec->cls;
    for (i = 0u; i < ci->member_count; ++i) {
        wasmicc_cx_member *m = &ci->members[i];
        const wasmicc_cx_type *fty;
        size_t req = 0u, maxp;
        cx_ics cur_ics[32];
        int ok = 1;
        if (m->kind != WASMICC_CXMEM_CTOR || m->type == NULL) continue;
        if (!allow_explicit && m->is_explicit) continue;
        fty = m->type;
        maxp = fty->param_count;
        if (m->sym != NULL && m->sym->default_args != NULL) {
            for (k = 0u; k < maxp && k < m->sym->default_arg_count; ++k) {
                if (m->sym->default_args[k] == NULL) req = k + 1u;
            }
        } else {
            req = maxp;
        }
        if (acnt < req || (!fty->is_variadic && acnt > maxp)) continue;
        for (k = 0u; k < acnt && k < 32u; ++k) {
            if (k < maxp) {
                eval_expr_ics(p, (*io_args)[k], fty->params[k], &cur_ics[k]);
            } else {
                cur_ics[k].rank = ICS_ELLIP;
                cur_ics[k].sub = 0;
                cur_ics[k].user_fn = NULL;
                cur_ics[k].user_is_ctor = 0;
            }
            if (cur_ics[k].rank == ICS_BAD) { ok = 0; break; }
        }
        if (!ok) continue;
        if (best_idx < 0) {
            best_idx = (int)i;
            best = m;
            for (k = 0u; k < acnt && k < 32u; ++k) best_ics[k] = cur_ics[k];
        } else {
            int cur_better = 0, best_better = 0;
            if (acnt == maxp && best->type != NULL && acnt < best->type->param_count) cur_better = 1;
            for (k = 0u; k < acnt && k < 32u; ++k) {
                if (cur_ics[k].rank < best_ics[k].rank ||
                    (cur_ics[k].rank == best_ics[k].rank && cur_ics[k].sub < best_ics[k].sub)) {
                    cur_better = 1;
                } else if (best_ics[k].rank < cur_ics[k].rank ||
                           (best_ics[k].rank == cur_ics[k].rank && best_ics[k].sub < cur_ics[k].sub)) {
                    best_better = 1;
                }
            }
            if (cur_better && !best_better) {
                best_idx = (int)i;
                best = m;
                for (k = 0u; k < acnt && k < 32u; ++k) best_ics[k] = cur_ics[k];
            }
        }
    }
    if (best != NULL) {
        cx_check_member_access(p, rec, best, sp);
        if (best->is_deleted) cx_error_always(p, sp, "call to deleted constructor", NULL);
        if (best->type != NULL && acnt < best->type->param_count && best->sym != NULL &&
            best->sym->default_args != NULL) {
            wasmicc_cx_expr **na = (wasmicc_cx_expr **)wasmicc_arena_alloc(
                p->arena, best->type->param_count * sizeof(wasmicc_cx_expr *));
            if (acnt > 0u) memcpy(na, *io_args, acnt * sizeof(wasmicc_cx_expr *));
            while (acnt < best->type->param_count) {
                if (acnt < best->sym->default_arg_count && best->sym->default_args[acnt] != NULL) {
                    na[acnt] = cx_decay(p, best->sym->default_args[acnt]);
                    acnt++;
                } else {
                    break;
                }
            }
            *io_args = na;
            *io_acnt = acnt;
        }
    }
    return best;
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

wasmicc_cx_expr *cx_coerce_overload_for_target(
    cx_parser *p, wasmicc_cx_expr *e, const wasmicc_cx_type *target_ty)
{
    const wasmicc_cx_type *fty = target_ty;
    size_t i, k;
    wasmicc_cx_sym *pick = NULL;
    if (e == NULL || e->kind != WASMICC_CXEXPR_OVERLOAD_SET || e->as.overload_set.count == 0u) return e;
    if (e->as.overload_set.is_addr_of_member) {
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
    if (pick == NULL) pick = e->as.overload_set.syms[0];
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
        wasmicc_cx_expr *addr = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
        const wasmicc_cx_type *rt = rhs->type;
        addr->as.unary.op = WASMICC_CUNOP_ADDR;
        addr->as.unary.operand = rhs;
        addr->type = wasmicc_cx_type_ptr(p->arena, rt != NULL ? rt : pt);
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
            out->sub = st_lval ? (st_const ? 1 : 0) : 2;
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
         st->kind == WASMICC_CX_SHORT || st->kind == WASMICC_CX_USHORT ||
         (st->kind == WASMICC_CX_ENUM && !st->is_scoped_enum)) &&
        dt->kind == WASMICC_CX_INT) {
        out->rank = ICS_PROMO; out->sub = 0; return;
    }
    if (st->kind == WASMICC_CX_FLOAT && dt->kind == WASMICC_CX_DOUBLE) {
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

static void eval_expr_ics(cx_parser *p, const wasmicc_cx_expr *arg, const wasmicc_cx_type *dst, cx_ics *out)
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
    /* Non-explicit single-arg converting constructor on dst */
    if (dt != NULL && (dt->kind == WASMICC_CX_STRUCT || dt->kind == WASMICC_CX_UNION) &&
        dt->cls != NULL) {
        size_t i;
        for (i = 0u; i < dt->cls->member_count; ++i) {
            const wasmicc_cx_member *m = &dt->cls->members[i];
            if (m->kind == WASMICC_CXMEM_CTOR && !m->is_explicit && !m->is_deleted &&
                m->type != NULL && m->type->param_count == 1u && m->sym != NULL) {
                cx_ics inner;
                eval_std_ics(
                    p, arg->type, cx_is_lvalue_expr(arg), arg->type != NULL ? arg->type->is_const : 0,
                    arg->is_null_const, m->type->params[0], &inner);
                if (inner.rank != ICS_BAD) {
                    out->rank = ICS_USER;
                    out->sub = (int)inner.rank;
                    out->user_fn = m->sym;
                    out->user_is_ctor = 1;
                    return;
                }
            }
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
    size_t cnt = 0u, cap = 0u;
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
    cs->as.expr_stmt.expr = cx_make_ctor_call_with_this(p, ctor_sym, NULL, cx_make_addr_of(p, tid, sp), &arg, 1u, sp);
    cx_append_stmt(p, &stmts, &cnt, &cap, cs);
    se = cx_alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
    se->as.stmt_expr.stmts = stmts; se->as.stmt_expr.count = cnt;
    se->as.stmt_expr.value = tid; se->type = dt;
    return se;
}

wasmicc_cx_expr *cx_resolve_and_build_call_tmpl(
    cx_parser *p, wasmicc_cx_sym *const *in_cands, size_t in_cnt,
    void *tmpl_cands, const wasmicc_cx_targ_desc *exp_targs, size_t exp_cnt,
    wasmicc_cx_expr *bound_this, const wasmicc_cx_type *obj_ty, int obj_is_lval,
    int is_qualified, wasmicc_cx_expr **raw_args, size_t raw_acnt, wasmicc_span sp)
{
    size_t i, k;
    wasmicc_cx_sym *cands[64];
    int cand_is_tmpl[64];
    size_t cand_cnt = 0u;
    int best_idx = -1;
    int ambiguous = 0;
    cx_ics best_ics[32];
    int best_this_sub = 99;
    wasmicc_cx_sym *chosen;
    const wasmicc_cx_type *fty;
    size_t param_off, total_acnt;
    wasmicc_cx_expr **final_args;
    wasmicc_cx_expr *call;

    for (i = 0u; i < in_cnt && cand_cnt < 64u; ++i) {
        cands[cand_cnt] = in_cands[i];
        cand_is_tmpl[cand_cnt] = 0;
        cand_cnt++;
    }
    if (tmpl_cands != NULL) {
        cx_template_def *td;
        for (td = (cx_template_def *)tmpl_cands; td != NULL && cand_cnt < 64u; td = td->next_overload) {
            wasmicc_cx_targ_desc *ded_args = NULL;
            size_t ded_cnt = 0u;
            if (cx_deduce_func_template(p, td, exp_targs, exp_cnt, raw_args, raw_acnt, &ded_args, &ded_cnt, sp)) {
                wasmicc_cx_sym *tsym = cx_instantiate_func_template(p, td, ded_args, ded_cnt, obj_ty, sp);
                if (tsym != NULL) {
                    cands[cand_cnt] = tsym;
                    cand_is_tmpl[cand_cnt] = 1;
                    cand_cnt++;
                }
            }
        }
    }

    if (cand_cnt == 0u) {
        cx_error_always(p, sp, "no matching function for call", NULL);
        return cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
    }

    for (i = 0u; i < cand_cnt; ++i) {
        wasmicc_cx_sym *s = cands[i];
        const wasmicc_cx_type *st = s->type;
        size_t off = s->is_member_func ? 1u : 0u;
        size_t u_params, req = 0u;
        int this_sub = 0;
        cx_ics cur_ics[32];
        int ok = 1;
        if (st == NULL || st->kind != WASMICC_CX_FUNC) continue;
        if (s->is_member_func && obj_ty != NULL) {
            if (obj_ty->is_const && !s->is_const_method) continue;
            if (s->ref_qual == 1 && !obj_is_lval) continue;
            if (s->ref_qual == 2 && obj_is_lval) continue;
            if (!obj_ty->is_const && s->is_const_method) this_sub += 2;
            if (s->ref_qual == 0) this_sub += 1;
        }
        u_params = st->param_count >= off ? st->param_count - off : 0u;
        if (s->default_args != NULL) {
            for (k = 0u; k < u_params && k < s->default_arg_count; ++k) {
                if (s->default_args[k] == NULL) req = k + 1u;
            }
        } else {
            req = u_params;
        }
        if (raw_acnt < req || (!st->is_variadic && raw_acnt > u_params)) continue;

        for (k = 0u; k < raw_acnt && k < 32u; ++k) {
            if (k < u_params) {
                eval_expr_ics(p, raw_args[k], st->params[k + off], &cur_ics[k]);
            } else {
                cur_ics[k].rank = ICS_ELLIP;
                cur_ics[k].sub = 0;
                cur_ics[k].user_fn = NULL;
            }
            if (cur_ics[k].rank == ICS_BAD) { ok = 0; break; }
        }
        if (!ok) continue;

        if (best_idx < 0) {
            best_idx = (int)i;
            best_this_sub = this_sub;
            for (k = 0u; k < raw_acnt && k < 32u; ++k) best_ics[k] = cur_ics[k];
            ambiguous = 0;
        } else {
            int cur_better = 0, best_better = 0;
            if (this_sub < best_this_sub) cur_better = 1;
            else if (best_this_sub < this_sub) best_better = 1;
            for (k = 0u; k < raw_acnt && k < 32u; ++k) {
                if (cur_ics[k].rank < best_ics[k].rank ||
                    (cur_ics[k].rank == best_ics[k].rank && cur_ics[k].sub < best_ics[k].sub)) {
                    cur_better = 1;
                } else if (best_ics[k].rank < cur_ics[k].rank ||
                           (best_ics[k].rank == cur_ics[k].rank && best_ics[k].sub < cur_ics[k].sub)) {
                    best_better = 1;
                }
            }
            if (cur_better && !best_better) {
                best_idx = (int)i;
                best_this_sub = this_sub;
                for (k = 0u; k < raw_acnt && k < 32u; ++k) best_ics[k] = cur_ics[k];
                ambiguous = 0;
            } else if (!cur_better && !best_better) {
                if (!cand_is_tmpl[i] && cand_is_tmpl[best_idx]) {
                    best_idx = (int)i;
                    best_this_sub = this_sub;
                    for (k = 0u; k < raw_acnt && k < 32u; ++k) best_ics[k] = cur_ics[k];
                    ambiguous = 0;
                } else if (cand_is_tmpl[i] && !cand_is_tmpl[best_idx]) {
                    /* non-template stays better */
                } else {
                    ambiguous = 1;
                }
            } else if (cur_better && best_better) {
                ambiguous = 1;
            }
        }
    }

    if (best_idx < 0) {
        cx_error_always(p, sp, "no matching function for call", NULL);
        chosen = cands[0];
        for (k = 0u; k < raw_acnt && k < 32u; ++k) {
            best_ics[k].rank = ICS_EXACT; best_ics[k].user_fn = NULL;
        }
    } else {
        if (ambiguous) cx_error_always(p, sp, "call to overloaded function is ambiguous", NULL);
        chosen = cands[best_idx];
        if (chosen->is_deleted) cx_error_always(p, sp, "call to deleted function", NULL);
    }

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
        wasmicc_cx_expr *a = raw_args[k];
        if (a->kind == WASMICC_CXEXPR_BRACED_INIT && pt != NULL) {
            a = cx_materialize_braced_arg(p, a, pt);
        } else if (k < 32u && best_ics[k].rank == ICS_USER && best_ics[k].user_fn != NULL) {
            a = best_ics[k].user_is_ctor
                ? apply_converting_ctor(p, best_ics[k].user_fn, pt, a, a->span)
                : cx_apply_conv_op(p, best_ics[k].user_fn, a, a->span);
        }
        if (pt != NULL && wasmicc_cx_type_is_ref(pt)) {
            final_args[k + param_off] = cx_bind_ref_arg(p, pt, a, a->span);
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
            final_args[k + param_off] = se;
        } else {
            if (pt != NULL) a = cx_coerce_for_target(p, pt, a, a->span);
            final_args[k + param_off] = cx_decay(p, a);
        }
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

wasmicc_cx_expr *cx_resolve_and_build_call(
    cx_parser *p, wasmicc_cx_sym *const *cands, size_t cand_cnt,
    wasmicc_cx_expr *bound_this, const wasmicc_cx_type *obj_ty, int obj_is_lval,
    wasmicc_cx_expr **raw_args, size_t raw_acnt, wasmicc_span sp)
{
    return cx_resolve_and_build_call_tmpl(
        p, cands, cand_cnt, NULL, NULL, 0u, bound_this, obj_ty, obj_is_lval, 0, raw_args, raw_acnt, sp);
}

wasmicc_cx_expr *cx_try_overloaded_op(
    cx_parser *p, const char *opname, wasmicc_cx_expr **args, size_t acnt, wasmicc_span sp)
{
    int has_cls_or_enum = 0;
    size_t i;
    wasmicc_cx_sym **cands = NULL;
    size_t cnt = 0u, cap = 0u;
    wasmicc_cx_expr *obj_ptr = NULL;
    const wasmicc_cx_type *obj_ty = NULL;
    int obj_lval = 0;

    for (i = 0u; i < acnt; ++i) {
        const wasmicc_cx_type *t = args[i] != NULL ? args[i]->type : NULL;
        if (t != NULL && (t->kind == WASMICC_CX_STRUCT || t->kind == WASMICC_CX_UNION || t->kind == WASMICC_CX_ENUM)) {
            has_cls_or_enum = 1;
            break;
        }
    }
    if (!has_cls_or_enum) return NULL;

    /* 1. Try member operator on args[0] if it is a class */
    if (acnt >= 1u && args[0]->type != NULL &&
        (args[0]->type->kind == WASMICC_CX_STRUCT || args[0]->type->kind == WASMICC_CX_UNION)) {
        const wasmicc_cx_type *ut = args[0]->type->unqual_self != NULL ? args[0]->type->unqual_self : args[0]->type;
        if (ut->cls != NULL) {
            cx_template_def *op_td = cx_find_class_member_template(ut, opname);
            for (i = 0u; i < ut->cls->member_count; ++i) {
                const wasmicc_cx_member *m = &ut->cls->members[i];
                if (m->kind == WASMICC_CXMEM_METHOD && m->name != NULL &&
                    strcmp(m->name, opname) == 0 && m->sym != NULL) {
                    if (m->type != NULL &&
                        (m->type->param_count == acnt - 1u ||
                         (strcmp(opname, "operator()") == 0 && m->type->param_count >= acnt - 1u))) {
                        cx_add_cand_sym(&cands, &cnt, &cap, p->arena, m->sym);
                    }
                }
            }
            if (cnt > 0u || op_td != NULL) {
                obj_ty = args[0]->type;
                obj_lval = cx_is_lvalue_expr(args[0]);
                obj_ptr = obj_lval ? cx_make_addr_of(p, args[0], sp)
                    : cx_bind_ref_arg(p, wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_qual(p->arena, ut, 1, 0)), args[0], sp);
                return cx_resolve_and_build_call_tmpl(
                    p, cands, cnt, op_td, NULL, 0u, obj_ptr, obj_ty, obj_lval, 0, args + 1, acnt - 1u, sp);
            }
        }
    }

    /* 2. Free / ADL non-member operator (operator= must be a member) */
    if (strcmp(opname, "operator=") == 0) return NULL;
    cx_collect_lexical_cands(p, opname, &cands, &cnt, &cap);
    for (i = 0u; i < acnt; ++i) {
        cx_collect_adl_cands_for_type(p, args[i]->type, opname, &cands, &cnt, &cap);
    }
    if (cnt > 0u) {
        return cx_resolve_and_build_call(p, cands, cnt, NULL, NULL, 0, args, acnt, sp);
    }
    return NULL;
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
