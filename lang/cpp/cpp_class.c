/* Class layout, vtables, special members and class type queries. */
#include "cpp_internal.h"
#include "cpp_mangle.h"

#include <string.h>

typedef struct cx_mem_init_entry {
    const char *name;
    wasmicc_cx_expr **args;
    size_t acnt;
    int braced; /* written with { } */
    wasmicc_span span;
} cx_mem_init_entry;

int cx_type_strict_equal(const wasmicc_cx_type *a, const wasmicc_cx_type *b)
{
    size_t i;
    if (a == b) return 1;
    if (a == NULL || b == NULL) return 0;
    if (a->kind != b->kind || a->is_const != b->is_const || a->is_volatile != b->is_volatile) return 0;
    switch (a->kind) {
    case WASMICC_CX_PTR:
    case WASMICC_CX_LREF:
    case WASMICC_CX_RREF:
        return cx_type_strict_equal(a->pointee, b->pointee);
    case WASMICC_CX_MEMPTR:
        return cx_type_strict_equal(a->owner_class, b->owner_class) &&
               cx_type_strict_equal(a->pointee, b->pointee);
    case WASMICC_CX_ARRAY:
        if (a->array_len != b->array_len || a->array_len_tparam_idx != b->array_len_tparam_idx) return 0;
        return cx_type_strict_equal(a->elem, b->elem);
    case WASMICC_CX_FUNC:
        if (a->param_count != b->param_count || a->is_variadic != b->is_variadic) return 0;
        if (!cx_type_strict_equal(a->ret, b->ret)) return 0;
        for (i = 0u; i < a->param_count; ++i) {
            if (!cx_type_strict_equal(a->params[i], b->params[i])) return 0;
        }
        return 1;
    case WASMICC_CX_STRUCT:
    case WASMICC_CX_UNION:
        if (a->cls != NULL && b->cls != NULL) return a->cls == b->cls;
        if (a->c_type != NULL && b->c_type != NULL) return a->c_type == b->c_type;
        return a->tag != NULL && b->tag != NULL && strcmp(a->tag, b->tag) == 0;
    case WASMICC_CX_ENUM:
        if (a->c_type != NULL && b->c_type != NULL) return a->c_type == b->c_type;
        return a->tag != NULL && b->tag != NULL && strcmp(a->tag, b->tag) == 0;
    case WASMICC_CX_TPARAM:
        return a->tparam_idx == b->tparam_idx && a->tmpl_def == b->tmpl_def &&
               a->tmpl_arg_count == b->tmpl_arg_count;
    default:
        return 1;
    }
}

int cx_is_trivially_destructible_ty(const wasmicc_cx_type *t)
{
    if (t == NULL) return 0;
    if (t->unqual_self != NULL) t = t->unqual_self;
    if (t->kind == WASMICC_CX_VOID) return 0;
    if (t->kind == WASMICC_CX_ARRAY) {
        if (t->array_len == 0u) return 0;
        return cx_is_trivially_destructible_ty(t->elem);
    }
    if (t->kind == WASMICC_CX_STRUCT || t->kind == WASMICC_CX_UNION) {
        return !wasmicc_cx_type_has_dtor(t);
    }
    return 1;
}

int cx_is_trivially_copyable_ty(const wasmicc_cx_type *t)
{
    if (t == NULL) return 0;
    if (t->unqual_self != NULL) t = t->unqual_self;
    if (t->kind == WASMICC_CX_VOID || wasmicc_cx_type_is_ref(t) || t->kind == WASMICC_CX_FUNC) return 0;
    if (t->kind == WASMICC_CX_ARRAY) {
        if (t->array_len == 0u) return 0;
        return cx_is_trivially_copyable_ty(t->elem);
    }
    if (t->kind == WASMICC_CX_STRUCT || t->kind == WASMICC_CX_UNION) {
        if (t->cls == NULL) return 1;
        if (t->cls->has_vtable || t->cls->has_user_dtor || t->cls->has_user_copy_ctor ||
            t->cls->has_user_move_ctor || t->cls->has_user_copy_assign || t->cls->has_user_move_assign) {
            return 0;
        }
        return !wasmicc_cx_type_has_dtor(t);
    }
    return 1;
}

wasmicc_cx_member *cx_add_class_member(cx_parser *p, wasmicc_cx_class_info *ci)
{
    if (ci->member_count == ci->member_cap) {
        size_t nc = ci->member_cap == 0u ? 16u : ci->member_cap * 2u;
        wasmicc_cx_member *nm = (wasmicc_cx_member *)wasmicc_arena_alloc(
            p->arena, nc * sizeof(wasmicc_cx_member));
        if (nm == NULL) return NULL;
        if (ci->member_count > 0u) memcpy(nm, ci->members, ci->member_count * sizeof(wasmicc_cx_member));
        ci->members = nm;
        ci->member_cap = nc;
    }
    memset(&ci->members[ci->member_count], 0, sizeof(wasmicc_cx_member));
    ci->members[ci->member_count].vslot = -1;
    return &ci->members[ci->member_count++];
}

wasmicc_cx_expr *cx_emit_vptr_store_expr(
    cx_parser *p, wasmicc_cx_expr *this_ptr, const wasmicc_cx_type *rec, wasmicc_span sp)
{
    const wasmicc_cx_type *vp = wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID));
    const wasmicc_cx_type *vpp = wasmicc_cx_type_ptr(p->arena, vp);
    const wasmicc_cx_type *vppp = wasmicc_cx_type_ptr(p->arena, vpp);
    wasmicc_cx_expr *lhs = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
    wasmicc_cx_expr *vt_id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    wasmicc_cx_expr *asn = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
    if (rec == NULL || rec->cls == NULL || rec->cls->vtable_sym == NULL) return NULL;
    lhs->as.unary.op = WASMICC_CUNOP_DEREF;
    lhs->as.unary.operand = cx_make_cast(p, vppp, this_ptr, sp);
    lhs->type = vpp;
    vt_id->as.ident.sym = rec->cls->vtable_sym;
    vt_id->type = rec->cls->vtable_sym->type;
    asn->as.binary.op = WASMICC_CBIN_ASSIGN;
    asn->as.binary.lhs = lhs;
    asn->as.binary.rhs = cx_make_cast(p, vpp, vt_id, sp);
    asn->type = vpp;
    return asn;
}

wasmicc_cx_expr *cx_emit_virtual_call_expr(
    cx_parser *p, int vslot, const wasmicc_cx_type *fty, wasmicc_cx_expr **args, size_t acnt, wasmicc_span sp)
{
    const wasmicc_cx_type *vp = wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID));
    const wasmicc_cx_type *vpp = wasmicc_cx_type_ptr(p->arena, vp);
    const wasmicc_cx_type *vppp = wasmicc_cx_type_ptr(p->arena, vpp);
    wasmicc_cx_sym *th_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    wasmicc_cx_stmt *vd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
    wasmicc_cx_expr *th_id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    wasmicc_cx_expr *vptr_d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
    wasmicc_cx_expr *slot_i = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
    wasmicc_cx_expr *fn_raw = cx_alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
    wasmicc_cx_expr *fn_cast;
    wasmicc_cx_expr *call = cx_alloc_expr(p, WASMICC_CXEXPR_CALL, sp);
    wasmicc_cx_expr **cargs;
    wasmicc_cx_stmt **bstmts = (wasmicc_cx_stmt **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_stmt *));
    wasmicc_cx_expr *se = cx_alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);

    th_sym->name = cx_fmt_temp_name(p, "_vthis", p->temp_counter++);
    th_sym->mangled_name = th_sym->name;
    th_sym->type = (acnt > 0u && args[0]->type != NULL) ? args[0]->type : vp;
    th_sym->kind = WASMICC_CXSYM_LOCAL;
    vd->as.var_decl.sym = th_sym;
    vd->as.var_decl.init = acnt > 0u ? args[0] : cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
    bstmts[0] = vd;

    th_id->as.ident.sym = th_sym;
    th_id->type = th_sym->type;
    vptr_d->as.unary.op = WASMICC_CUNOP_DEREF;
    vptr_d->as.unary.operand = cx_make_cast(p, vppp, th_id, sp);
    vptr_d->type = vpp;
    slot_i->as.int_lit.val = (int64_t)vslot;
    slot_i->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
    fn_raw->as.index_op.base = vptr_d;
    fn_raw->as.index_op.index = slot_i;
    fn_raw->type = vp;
    fn_cast = cx_make_cast(p, wasmicc_cx_type_ptr(p->arena, fty), fn_raw, sp);

    cargs = acnt > 0u ? (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, acnt * sizeof(wasmicc_cx_expr *)) : NULL;
    if (acnt > 0u) {
        cargs[0] = th_id;
        if (acnt > 1u) memcpy(cargs + 1, args + 1, (acnt - 1u) * sizeof(wasmicc_cx_expr *));
    }
    call->as.call.callee = fn_cast;
    call->as.call.args = cargs;
    call->as.call.arg_count = acnt;
    call->type = (fty != NULL && fty->ret != NULL) ? fty->ret : wasmicc_cx_type_prim(WASMICC_CX_VOID);

    se->as.stmt_expr.stmts = bstmts;
    se->as.stmt_expr.count = 1u;
    se->as.stmt_expr.value = call;
    se->type = call->type;
    return se;
}

int cx_type_is_record(const wasmicc_cx_type *ty)
{
    return ty != NULL && (ty->kind == WASMICC_CX_STRUCT || ty->kind == WASMICC_CX_UNION);
}

int cx_is_derived(const wasmicc_cx_type *derived, const wasmicc_cx_type *base)
{
    return wasmicc_cx_is_derived_from(derived, base, NULL, NULL);
}

static int cx_type_equal_strict(const wasmicc_cx_type *a, const wasmicc_cx_type *b)
{
    if (a == b) return 1;
    if (a == NULL || b == NULL) return 0;
    if (a->is_const != b->is_const || a->is_volatile != b->is_volatile) return 0;
    return wasmicc_cx_type_equal_unqual(a, b);
}

static int type_same_param_unqual_top(const wasmicc_cx_type *a, const wasmicc_cx_type *b)
{
    if (a == b) return 1;
    if (a == NULL || b == NULL) return 0;
    if (a->unqual_self != NULL) a = a->unqual_self;
    if (b->unqual_self != NULL) b = b->unqual_self;
    return cx_type_equal_strict(a, b);
}

static int is_covariant_return_ok(const wasmicc_cx_type *der_ret, const wasmicc_cx_type *base_ret)
{
    if (der_ret == NULL || base_ret == NULL) return 0;
    if (cx_type_equal_strict(der_ret, base_ret)) return 1;
    if (der_ret->kind == WASMICC_CX_PTR && base_ret->kind == WASMICC_CX_PTR) {
        if (cx_type_is_record(der_ret->pointee) && cx_type_is_record(base_ret->pointee)) {
            return cx_is_derived(der_ret->pointee, base_ret->pointee) &&
                   !(der_ret->pointee->is_const && !base_ret->pointee->is_const);
        }
    }
    if (der_ret->kind == WASMICC_CX_RREF && base_ret->kind == WASMICC_CX_RREF) {
        if (cx_type_is_record(der_ret->pointee) && cx_type_is_record(base_ret->pointee)) {
            return cx_is_derived(der_ret->pointee, base_ret->pointee) &&
                   !(der_ret->pointee->is_const && !base_ret->pointee->is_const);
        }
    }
    if (der_ret->kind == WASMICC_CX_LREF && base_ret->kind == WASMICC_CX_LREF) {
        if (cx_type_is_record(der_ret->pointee) && cx_type_is_record(base_ret->pointee)) {
            return cx_is_derived(der_ret->pointee, base_ret->pointee) &&
                   !(der_ret->pointee->is_const && !base_ret->pointee->is_const);
        }
    }
    return 0;
}

static int methods_override_match(const wasmicc_cx_member *bm, const wasmicc_cx_member *dm)
{
    size_t k;
    if (bm == NULL || dm == NULL) return 0;
    if (bm->kind == WASMICC_CXMEM_DTOR && dm->kind == WASMICC_CXMEM_DTOR) return 1;
    if (bm->kind != WASMICC_CXMEM_METHOD || dm->kind != WASMICC_CXMEM_METHOD) return 0;
    if (bm->is_static || dm->is_static) return 0;
    if (bm->name == NULL || dm->name == NULL || strcmp(bm->name, dm->name) != 0) return 0;
    if (bm->is_const_method != dm->is_const_method || bm->ref_qual != dm->ref_qual) return 0;
    if (bm->type == NULL || dm->type == NULL) return 0;
    if (bm->type->param_count != dm->type->param_count || bm->type->is_variadic != dm->type->is_variadic) return 0;
    for (k = 0u; k < bm->type->param_count; ++k) {
        if (!type_same_param_unqual_top(bm->type->params[k], dm->type->params[k])) return 0;
    }
    if (strcmp(bm->name, "operator$conv") == 0) {
        return cx_type_equal_strict(dm->type->ret, bm->type->ret);
    }
    return 1;
}

void cx_build_class_vtable(cx_parser *p, wasmicc_cx_type *rec, int has_vt, wasmicc_span sp)
{
    wasmicc_cx_class_info *ci = rec != NULL ? rec->cls : NULL;
    wasmicc_cx_sym **entries = NULL;
    wasmicc_cx_member **vmembers = NULL;
    size_t sz = 0u, cap = 0u, i, k;
    if (ci == NULL) return;
    if (ci->base_class != NULL && ci->base_class->cls != NULL && ci->base_class->cls->vtable_size > 0u) {
        const wasmicc_cx_class_info *bci = ci->base_class->cls;
        sz = bci->vtable_size;
        cap = sz + 8u;
        entries = (wasmicc_cx_sym **)wasmicc_arena_alloc(p->arena, cap * sizeof(wasmicc_cx_sym *));
        vmembers = (wasmicc_cx_member **)wasmicc_arena_alloc(p->arena, cap * sizeof(wasmicc_cx_member *));
        memcpy(entries, bci->vtable_entries, sz * sizeof(wasmicc_cx_sym *));
        memcpy(vmembers, bci->vtable_members, sz * sizeof(wasmicc_cx_member *));
    }
    for (i = 0u; i < ci->member_count; ++i) {
        wasmicc_cx_member *m = &ci->members[i];
        int found_slot = -1;
        if (m->kind != WASMICC_CXMEM_METHOD && m->kind != WASMICC_CXMEM_DTOR) continue;
        if (m->is_static || m->owner_class != NULL) continue;
        for (k = 0u; k < sz; ++k) {
            if (methods_override_match(vmembers[k], m)) {
                found_slot = (int)k;
                break;
            }
        }
        if (found_slot >= 0) {
            wasmicc_cx_member *bm = vmembers[found_slot];
            if (m->kind == WASMICC_CXMEM_METHOD && !is_covariant_return_ok(m->type->ret, bm->type->ret)) {
                cx_error_always(p, m->sym != NULL ? m->sym->span : sp,
                             "virtual function overrides with an incompatible return type", NULL);
            }
            if (bm->is_final) {
                cx_error_always(p, m->sym != NULL ? m->sym->span : sp,
                             "cannot override 'final' function", NULL);
            }
            m->is_virtual = 1;
            m->vslot = (int32_t)found_slot;
            if (m->sym != NULL) {
                m->sym->is_virtual = 1;
                m->sym->vslot = (int32_t)found_slot;
            }
            entries[found_slot] = m->is_pure_virtual ? NULL : m->sym;
            vmembers[found_slot] = m;
            has_vt = 1;
        } else {
            if (m->is_override) {
                cx_error_always(p, m->sym != NULL ? m->sym->span : sp,
                             "function marked 'override' does not override any base class member", NULL);
            }
            if (m->is_virtual) {
                if (sz == cap) {
                    size_t nc = cap == 0u ? 8u : cap * 2u;
                    wasmicc_cx_sym **ne = (wasmicc_cx_sym **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_sym *));
                    wasmicc_cx_member **nm = (wasmicc_cx_member **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_member *));
                    if (sz > 0u) {
                        memcpy(ne, entries, sz * sizeof(wasmicc_cx_sym *));
                        memcpy(nm, vmembers, sz * sizeof(wasmicc_cx_member *));
                    }
                    entries = ne; vmembers = nm; cap = nc;
                }
                m->vslot = (int32_t)sz;
                if (m->sym != NULL) {
                    m->sym->is_virtual = 1;
                    m->sym->vslot = (int32_t)sz;
                }
                entries[sz] = m->is_pure_virtual ? NULL : m->sym;
                vmembers[sz] = m;
                sz++;
                has_vt = 1;
            }
        }
    }
    for (k = 0u; k < sz; ++k) {
        if (vmembers[k] != NULL && vmembers[k]->is_pure_virtual) {
            ci->is_abstract = 1;
            break;
        }
    }
    ci->has_vtable = (has_vt || sz > 0u) ? 1 : 0;
    ci->vtable_size = sz;
    ci->vtable_entries = entries;
    ci->vtable_members = vmembers;
    if (ci->has_vtable && sz > 0u && p->cur_tu != NULL && p->cur_tu_cap != NULL) {
        const wasmicc_cx_type *vp = wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID));
        const wasmicc_cx_type *vt_ty = wasmicc_cx_type_array(p->arena, vp, (uint32_t)sz);
        uint32_t ptr_sz = (vp->c_type != NULL && vp->c_type->size > 0u) ? vp->c_type->size : 4u;
        wasmicc_cx_sym *vsym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        wasmicc_cx_init_item *items = (wasmicc_cx_init_item *)wasmicc_arena_calloc(
            p->arena, sz, sizeof(wasmicc_cx_init_item));
        wasmicc_cx_expr *init_e = cx_alloc_expr(p, WASMICC_CXEXPR_INIT_LIST, sp);
        wasmicc_cx_decl *d = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
        vsym->name = cx_fmt_temp_name(p, "__wasmicc_vt_", p->temp_counter++);
        vsym->mangled_name = vsym->name;
        vsym->type = vt_ty;
        vsym->kind = WASMICC_CXSYM_GLOBAL;
        vsym->is_static = 1;
        for (k = 0u; k < sz; ++k) {
            wasmicc_cx_expr *slot_e;
            if (entries[k] != NULL) {
                wasmicc_cx_expr *fn = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                fn->as.ident.sym = entries[k];
                fn->type = entries[k]->type;
                slot_e = cx_make_cast(p, vp, cx_decay(p, fn), sp);
            } else {
                wasmicc_cx_expr *z = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                z->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                slot_e = cx_make_cast(p, vp, z, sp);
            }
            items[k].offset = (uint32_t)(k * (size_t)ptr_sz);
            items[k].target_type = vp;
            items[k].value = slot_e;
        }
        init_e->as.init_list.items = items;
        init_e->as.init_list.item_count = sz;
        init_e->type = vt_ty;
        d->kind = WASMICC_CXDECL_GLOBAL_VAR;
        d->sym = vsym;
        d->span = sp;
        d->init = init_e;
        cx_append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
        ci->vtable_sym = vsym;
    }
}

void cx_ensure_implicit_dtor(cx_parser *p, wasmicc_cx_type *rec, wasmicc_span sp)
{
    wasmicc_cx_class_info *ci = rec->cls;
    size_t i;
    int need = 0;
    int base_virt = 0;
    (void)sp;
    if (ci == NULL || ci->has_user_dtor || ci->dtor_sym != NULL) return;
    if (ci->base_class != NULL && ci->base_class->cls != NULL && ci->base_class->cls->dtor_sym != NULL) {
        need = 1;
        base_virt = ci->base_class->cls->dtor_sym->is_virtual;
    }
    if (!need) {
        for (i = 0u; i < ci->member_count; ++i) {
            if (ci->members[i].kind == WASMICC_CXMEM_FIELD &&
                wasmicc_cx_type_has_dtor(ci->members[i].type)) {
                need = 1;
                break;
            }
        }
    }
    if (!need) return;
    {
        const wasmicc_cx_type *this_pt = wasmicc_cx_type_ptr(p->arena, rec);
        const wasmicc_cx_type *c_fty = wasmicc_cx_type_func(
            p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), &this_pt, 1u, 0);
        const wasmicc_cx_type *u_fty = wasmicc_cx_type_func(
            p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), NULL, 0u, 0);
        wasmicc_cx_sym *dsym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        wasmicc_cx_member *cm;
        dsym->name = rec->tag != NULL ? rec->tag : "~";
        dsym->mangled_name = wasmicc_cx_mangle_method(
            p->arena, ci->ns_parts, ci->ns_count, 0, 2, dsym->name, NULL);
        dsym->type = c_fty;
        dsym->kind = WASMICC_CXSYM_FUNC;
        dsym->is_inline = 1;
        dsym->is_virtual = base_virt;
        cm = cx_add_class_member(p, ci);
        if (cm != NULL) {
            cm->kind = WASMICC_CXMEM_DTOR;
            cm->access = WASMICC_CXACC_PUBLIC;
            cm->name = dsym->name;
            cm->type = u_fty;
            cm->sym = dsym;
            cm->is_virtual = base_virt;
            cm->is_defaulted = 1;
        }
        ci->dtor_sym = dsym;
    }
}

uint32_t cx_compute_base_offset(const wasmicc_cx_type *derived, const wasmicc_cx_type *base)
{
    uint32_t off = 0u;
    const wasmicc_cx_type *cur = derived;
    if (cur != NULL && cur->unqual_self != NULL) cur = cur->unqual_self;
    if (base != NULL && base->unqual_self != NULL) base = base->unqual_self;
    while (cur != NULL && cur != base &&
           !(cur->c_type != NULL && base != NULL && cur->c_type == base->c_type)) {
        if (cur->cls == NULL || cur->cls->base_class == NULL) break;
        off += cur->cls->base_offset;
        cur = cur->cls->base_class;
        if (cur->unqual_self != NULL) cur = cur->unqual_self;
    }
    return off;
}

uint32_t cx_compute_member_offset_in_class(const wasmicc_cx_type *rec, const char *name)
{
    const wasmicc_cx_type *owner = NULL;
    wasmicc_cx_access comb = WASMICC_CXACC_PUBLIC;
    const wasmicc_cx_member *cm = cx_find_member_in_hierarchy(rec, name, WASMICC_CXMEM_FIELD, &owner, &comb);
    uint32_t boff = 0u;
    const wasmicc_c_field *cf = NULL;
    (void)comb;
    if (cm == NULL || owner == NULL) return 0u;
    boff = cx_compute_base_offset(rec, owner);
    if (owner->c_type != NULL) cf = wasmicc_c_type_find_field(owner->c_type, name);
    return boff + (cf != NULL ? cf->offset : 0u);
}

void cx_collect_hierarchy_methods(
    const wasmicc_cx_type *rec, const char *name,
    wasmicc_cx_sym ***cands, size_t *cnt, size_t *cap, wasmicc_arena *arena)
{
    const wasmicc_cx_type *cur = rec;
    int depth = 0;
    while (cur != NULL && depth < 32) {
        size_t i;
        if (cur->unqual_self != NULL) cur = cur->unqual_self;
        if (cur->cls == NULL) break;
        for (i = 0u; i < cur->cls->member_count; ++i) {
            const wasmicc_cx_member *m = &cur->cls->members[i];
            if (m->kind == WASMICC_CXMEM_METHOD && m->name != NULL &&
                strcmp(m->name, name) == 0 && m->sym != NULL) {
                cx_add_cand_sym(cands, cnt, cap, arena, m->sym);
            }
        }
        if (*cnt > 0u) break;
        cur = cur->cls->base_class;
        depth++;
    }
}

void cx_populate_implicit_dtor_body(cx_parser *p, wasmicc_cx_type *rec, wasmicc_span sp)
{
    wasmicc_cx_class_info *ci = rec->cls;
    size_t i;
    int is_def_dtor = 0;
    wasmicc_cx_sym *dsym, *this_sym;
    wasmicc_cx_stmt **stmts = NULL;
    size_t cnt = 0u, cap = 0u;
    wasmicc_cx_decl *d;
    wasmicc_cx_stmt *blk;
    const wasmicc_cx_type *this_pt;
    if (ci == NULL || ci->dtor_sym == NULL) return;
    if (!ci->has_user_dtor) {
        is_def_dtor = 1;
    } else {
        for (i = 0u; i < ci->member_count; ++i) {
            const wasmicc_cx_member *m = &ci->members[i];
            if (m->kind == WASMICC_CXMEM_DTOR && m->is_defaulted && m->body_end == m->body_start) {
                is_def_dtor = 1;
                break;
            }
        }
    }
    if (!is_def_dtor) return;
    dsym = ci->dtor_sym;
    this_pt = wasmicc_cx_type_ptr(p->arena, rec);
    this_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    this_sym->name = "this";
    this_sym->mangled_name = "this";
    this_sym->type = this_pt;
    this_sym->kind = WASMICC_CXSYM_PARAM;
    if (ci->has_vtable && ci->vtable_sym != NULL) {
        wasmicc_cx_expr *th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        wasmicc_cx_stmt *vs = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
        th->as.ident.sym = this_sym;
        th->type = this_pt;
        vs->as.expr_stmt.expr = cx_emit_vptr_store_expr(p, th, rec, sp);
        if (vs->as.expr_stmt.expr != NULL) cx_append_stmt(p, &stmts, &cnt, &cap, vs);
    }
    for (i = ci->member_count; i > 0u; --i) {
        const wasmicc_cx_member *fm = &ci->members[i - 1u];
        if (fm->kind == WASMICC_CXMEM_FIELD && wasmicc_cx_type_has_dtor(fm->type)) {
            wasmicc_cx_expr *th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
            wasmicc_cx_expr *mem = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
            wasmicc_cx_stmt *fd;
            th->as.ident.sym = this_sym;
            th->type = this_pt;
            mem->as.member.base = th;
            mem->as.member.field_name = fm->name;
            mem->as.member.field = wasmicc_c_type_find_field(rec->c_type, fm->name);
            mem->as.member.is_arrow = 1;
            mem->type = fm->type;
            fd = cx_emit_dtor_call_stmt(p, cx_make_addr_of(p, mem, sp), fm->type, sp);
            if (fd != NULL) cx_append_stmt(p, &stmts, &cnt, &cap, fd);
        }
    }
    if (ci->base_class != NULL && ci->base_class->cls != NULL && ci->base_class->cls->dtor_sym != NULL) {
        wasmicc_cx_expr *th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        wasmicc_cx_expr *bptr;
        wasmicc_cx_expr **args = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_expr *));
        wasmicc_cx_stmt *bd = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
        th->as.ident.sym = this_sym;
        th->type = this_pt;
        bptr = cx_adjust_ptr_offset(p, th, wasmicc_cx_type_ptr(p->arena, ci->base_class),
                                 (int32_t)ci->base_offset, sp);
        args[0] = bptr;
        bd->as.expr_stmt.expr = cx_make_call_expr(p, ci->base_class->cls->dtor_sym, args, 1u, sp);
        cx_append_stmt(p, &stmts, &cnt, &cap, bd);
    }
    blk = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
    blk->as.block.stmts = stmts;
    blk->as.block.count = cnt;
    d = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
    d->kind = WASMICC_CXDECL_FUNC;
    d->sym = dsym;
    d->span = sp;
    d->param_count = 1u;
    d->params = (wasmicc_cx_sym **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_sym *));
    d->params[0] = this_sym;
    d->body = blk;
    if (p->cur_tu != NULL && p->cur_tu_cap != NULL) cx_append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
}

typedef struct cx_stmt_list {
    wasmicc_cx_stmt ***stmts;
    size_t *cnt;
    size_t *cap;
} cx_stmt_list;

static void append_assign(
    cx_parser *p, const cx_stmt_list *out, wasmicc_cx_expr *lhs, wasmicc_cx_expr *rhs, wasmicc_span sp)
{
    wasmicc_cx_expr *asn = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
    wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
    asn->as.binary.op = WASMICC_CBIN_ASSIGN;
    asn->as.binary.lhs = lhs;
    asn->as.binary.rhs = rhs;
    asn->type = lhs->type;
    es->as.expr_stmt.expr = asn;
    cx_append_stmt(p, out->stmts, out->cnt, out->cap, es);
}

static wasmicc_cx_expr *size_lit(cx_parser *p, uint64_t v, wasmicc_span sp)
{
    wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
    e->as.int_lit.val = (int64_t)v;
    e->type = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
    return e;
}

static wasmicc_cx_expr *element_of(cx_parser *p, wasmicc_cx_expr *arr, wasmicc_cx_expr *idx, wasmicc_span sp)
{
    wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
    e->as.index_op.base = arr;
    e->as.index_op.index = idx;
    e->type = arr->type->elem;
    return e;
}

static int is_class_type(const wasmicc_cx_type *t)
{
    return t != NULL && (t->kind == WASMICC_CX_STRUCT || t->kind == WASMICC_CX_UNION) && t->cls != NULL;
}

/* Says whether an object of type t runs a constructor when nothing initialises it. */
static int has_default_ctor(const wasmicc_cx_type *t)
{
    while (t != NULL && t->kind == WASMICC_CX_ARRAY) t = t->elem;
    return is_class_type(t) && (t->cls->has_user_ctor || t->cls->def_ctor_sym != NULL);
}

static void init_object(
    cx_parser *p, const cx_stmt_list *out, wasmicc_cx_expr *obj,
    wasmicc_cx_expr **args, size_t acnt, int braced, wasmicc_span sp);

/* Initialises the elements of an array from first on with an empty initialiser. */
static void init_rest_of_array(
    cx_parser *p, const cx_stmt_list *out, wasmicc_cx_expr *arr, uint64_t first, wasmicc_span sp)
{
    const wasmicc_cx_type *ul = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
    wasmicc_cx_sym *isym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    wasmicc_cx_stmt *loop = cx_alloc_stmt(p, WASMICC_CXSTMT_FOR, sp);
    wasmicc_cx_stmt *decl = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
    wasmicc_cx_stmt *body = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
    wasmicc_cx_expr *id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    wasmicc_cx_expr *cond = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
    wasmicc_cx_expr *step = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
    size_t cap = 0u;
    cx_stmt_list inner;
    isym->name = cx_fmt_temp_name(p, "_mi", p->temp_counter++);
    isym->mangled_name = isym->name;
    isym->type = ul;
    isym->kind = WASMICC_CXSYM_LOCAL;
    decl->as.var_decl.sym = isym;
    decl->as.var_decl.init = size_lit(p, first, sp);
    id->as.ident.sym = isym;
    id->type = ul;
    cond->as.binary.op = WASMICC_CBIN_LT;
    cond->as.binary.lhs = id;
    cond->as.binary.rhs = size_lit(p, arr->type->array_len, sp);
    cond->type = wasmicc_cx_type_prim(WASMICC_CX_BOOL);
    step->as.unary.op = WASMICC_CUNOP_PRE_INC;
    step->as.unary.operand = id;
    step->type = ul;
    inner.stmts = &body->as.block.stmts;
    inner.cnt = &body->as.block.count;
    inner.cap = &cap;
    init_object(p, &inner, element_of(p, arr, id, sp), NULL, 0u, 1, sp);
    loop->as.for_stmt.init = decl;
    loop->as.for_stmt.cond = cond;
    loop->as.for_stmt.step = step;
    loop->as.for_stmt.body = body;
    cx_append_stmt(p, out->stmts, out->cnt, out->cap, loop);
}

static void init_array(
    cx_parser *p, const cx_stmt_list *out, wasmicc_cx_expr *arr,
    wasmicc_cx_expr **args, size_t acnt, wasmicc_span sp)
{
    uint64_t len = arr->type->array_len, k = 0u;
    if (acnt == 1u && args[0]->kind == WASMICC_CXEXPR_STR_LIT) {
        const unsigned char *bytes = (const unsigned char *)args[0]->as.str_lit.bytes;
        size_t unit = arr->type->elem->c_type->size, n = args[0]->type->array_len - 1u, u;
        if (n > len) cx_error_at(p, sp, "string literal is too long for the array", NULL);
        for (; k < n && k < len; ++k) {
            wasmicc_cx_expr *c = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
            uint32_t v = 0u;
            for (u = 0u; u < unit; ++u) v |= (uint32_t)bytes[k * unit + u] << (8u * u);
            c->as.int_lit.val = unit == 1u ? (int8_t)v : (int32_t)v;
            c->type = wasmicc_cx_type_unqual(p->arena, arr->type->elem);
            append_assign(p, out, element_of(p, arr, size_lit(p, k, sp), sp), c, sp);
        }
    } else {
        if (acnt > len) cx_error_at(p, sp, "too many initializers for array", NULL);
        for (; k < acnt && k < len; ++k) {
            init_object(p, out, element_of(p, arr, size_lit(p, k, sp), sp), &args[k], 1u, 0, sp);
        }
    }
    if (k < len) init_rest_of_array(p, out, arr, k, sp);
}

/* Appends the statements that initialise obj from args, as in obj(args) or obj{args}. */
static void init_object(
    cx_parser *p, const cx_stmt_list *out, wasmicc_cx_expr *obj,
    wasmicc_cx_expr **args, size_t acnt, int braced, wasmicc_span sp)
{
    const wasmicc_cx_type *ty = obj->type;
    if (ty == NULL) return;
    if (acnt == 1u && args[0]->kind == WASMICC_CXEXPR_BRACED_INIT && (!braced || ty->kind != WASMICC_CX_ARRAY) &&
        !(is_class_type(ty) && ty->cls->has_user_ctor && braced)) {
        wasmicc_cx_expr *b = args[0];
        args = b->as.braced_init.elems;
        acnt = b->as.braced_init.elem_count;
        braced = 1;
    }
    if (wasmicc_cx_type_is_ref(ty)) {
        if (acnt != 1u) cx_error_at(p, sp, "a reference member needs one initializer", NULL);
        else append_assign(p, out, obj, cx_bind_ref_arg(p, ty, args[0], sp), sp);
        return;
    }
    if (ty->kind == WASMICC_CX_ARRAY) {
        init_array(p, out, obj, args, acnt, sp);
        return;
    }
    if (is_class_type(ty)) {
        const wasmicc_cx_class_info *ci = ty->cls;
        int from_same = acnt == 1u && args[0]->type != NULL &&
            (wasmicc_cx_type_equal_unqual(args[0]->type, ty) ||
             wasmicc_cx_is_derived_from(args[0]->type, ty, NULL, NULL));
        if (ci->has_user_ctor || (acnt == 0u && ci->def_ctor_sym != NULL) || from_same) {
            wasmicc_cx_stmt *os = cx_emit_object_init_stmts(p, cx_make_addr_of(p, obj, sp), ty, args, acnt, sp);
            if (os != NULL) cx_append_stmt(p, out->stmts, out->cnt, out->cap, os);
            return;
        }
        if (acnt == 0u || braced) {
            wasmicc_cx_expr *b = cx_alloc_expr(p, WASMICC_CXEXPR_BRACED_INIT, sp);
            b->as.braced_init.elems = args;
            b->as.braced_init.elem_count = acnt;
            append_assign(p, out, obj, cx_materialize_braced_arg(p, b, ty), sp);
            return;
        }
    }
    if (acnt > 1u) {
        cx_error_at(p, sp, "too many initializers", NULL);
    } else if (acnt == 0u) {
        const wasmicc_cx_type *ut = wasmicc_cx_type_unqual(p->arena, ty);
        wasmicc_cx_expr *z = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        z->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
        z->is_null_const = 1;
        append_assign(p, out, obj, cx_make_cast(p, ut, z, sp), sp);
    } else {
        append_assign(p, out, obj, cx_convert_arg(p, ty, args[0]), sp);
    }
}

/* Reads the class that a constructor initialiser names; NULL after an error. */
static const wasmicc_cx_type *parse_init_class(cx_parser *p, const wasmicc_cx_type *rec)
{
    const wasmicc_cx_type *base = rec->cls->base_class;
    const wasmicc_tok *t = cx_peek(p);
    const wasmicc_tok *next = cx_peek_n(p, 1u);
    wasmicc_span sp = t->span;
    if (t->kind == WASMICC_TOK_IDENT && next->kind == WASMICC_TOK_PUNCT &&
        (next->subkind == WASMICC_CPPPUNCT_LPAREN || next->subkind == WASMICC_CPPPUNCT_LBRACE)) {
        if (strcmp(t->text, cx_class_short_name(rec)) == 0) {
            cx_advance(p);
            return rec;
        }
        if (base != NULL && strcmp(t->text, cx_class_short_name(base)) == 0) {
            cx_advance(p);
            return base;
        }
    }
    /* A name followed by < or :: can only be a class here, though elsewhere X<T>(v) is an expression. */
    if (cx_is_type_start(p) || cx_at_punct(p, WASMICC_CPPPUNCT_COLONCOLON) ||
        (t->kind == WASMICC_TOK_IDENT && next->kind == WASMICC_TOK_PUNCT &&
         (next->subkind == WASMICC_CPPPUNCT_LT || next->subkind == WASMICC_CPPPUNCT_COLONCOLON))) {
        cx_decl_specs ds;
        cx_parse_decl_specs(p, &ds);
        if (ds.type != NULL && wasmicc_cx_type_equal_unqual(ds.type, rec)) return rec;
        if (ds.type != NULL && base != NULL && wasmicc_cx_type_equal_unqual(ds.type, base)) return base;
    }
    cx_error_at(p, sp, "initializer names neither a member nor a base class", NULL);
    return NULL;
}

/* Parses the initialiser list of a constructor; an entry without a name is for the base class. */
static cx_mem_init_entry *parse_mem_inits(
    cx_parser *p, const wasmicc_cx_type *rec, size_t start, size_t end, size_t *out_cnt, int *out_delegating)
{
    cx_mem_init_entry *entries = NULL;
    size_t cnt = 0u, cap = 0u, i, saved = p->pos;
    if (start >= end) return NULL;
    p->pos = start;
    while (p->pos < end && !cx_at_eof(p)) {
        const wasmicc_tok *t = cx_peek(p);
        cx_mem_init_entry e;
        memset(&e, 0, sizeof(e));
        e.span = t->span;
        for (i = 0u; t->kind == WASMICC_TOK_IDENT && i < rec->cls->member_count && e.name == NULL; ++i) {
            const wasmicc_cx_member *m = &rec->cls->members[i];
            if (m->kind == WASMICC_CXMEM_FIELD && m->name != NULL && strcmp(m->name, t->text) == 0) e.name = m->name;
        }
        if (e.name != NULL) {
            cx_advance(p);
        } else {
            const wasmicc_cx_type *c = parse_init_class(p, rec);
            if (c == NULL) break;
            if (c == rec) *out_delegating = 1;
        }
        e.braced = cx_match_punct(p, WASMICC_CPPPUNCT_LBRACE);
        if (!e.braced && !cx_match_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
            cx_error_at(p, cx_peek(p)->span, "expected '(' or '{' in constructor initializer", NULL);
            break;
        }
        cx_parse_arg_list(p, e.braced ? WASMICC_CPPPUNCT_RBRACE : WASMICC_CPPPUNCT_RPAREN, &e.args, &e.acnt);
        if (cnt == cap) {
            size_t nc = cap == 0u ? 8u : cap * 2u;
            cx_mem_init_entry *ne = (cx_mem_init_entry *)wasmicc_arena_alloc(p->arena, nc * sizeof(cx_mem_init_entry));
            if (cnt > 0u) memcpy(ne, entries, cnt * sizeof(cx_mem_init_entry));
            entries = ne;
            cap = nc;
        }
        entries[cnt++] = e;
        if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
    }
    p->pos = saved;
    *out_cnt = cnt;
    if (*out_delegating && cnt > 1u) {
        cx_error_at(p, entries[1].span, "a delegating constructor cannot have other initializers", NULL);
    }
    return entries;
}

static wasmicc_cx_expr *ident_of(cx_parser *p, wasmicc_cx_sym *sym, wasmicc_span sp)
{
    wasmicc_cx_expr *id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    id->as.ident.sym = sym;
    id->type = sym->type;
    return id;
}

/* Emits what runs before a constructor's body: base, vtable pointer and members. */
void cx_emit_ctor_prologue(
    cx_parser *p, wasmicc_cx_type *rec, wasmicc_cx_sym *this_sym,
    size_t init_start, size_t init_end,
    wasmicc_cx_stmt ***stmts, size_t *cnt, size_t *cap, wasmicc_span sp)
{
    wasmicc_cx_class_info *ci = rec->cls;
    size_t ecnt = 0u, i, j;
    int delegating = 0;
    cx_mem_init_entry *entries = parse_mem_inits(p, rec, init_start, init_end, &ecnt, &delegating);
    cx_stmt_list out;
    out.stmts = stmts;
    out.cnt = cnt;
    out.cap = cap;

    if (delegating) {
        wasmicc_cx_stmt *os = ecnt == 0u ? NULL : cx_emit_object_init_stmts(
            p, ident_of(p, this_sym, sp), rec, entries[0].args, entries[0].acnt, entries[0].span);
        if (os != NULL) cx_append_stmt(p, stmts, cnt, cap, os);
        return;
    }

    if (ci->base_class != NULL && ci->base_class->cls != NULL) {
        cx_mem_init_entry none;
        const cx_mem_init_entry *e = &none;
        wasmicc_cx_expr *bptr;
        wasmicc_cx_stmt *bos;
        memset(&none, 0, sizeof(none));
        none.span = sp;
        for (j = 0u; j < ecnt; ++j) {
            if (entries[j].name == NULL) e = &entries[j];
        }
        bptr = cx_adjust_ptr_offset(p, ident_of(p, this_sym, sp), wasmicc_cx_type_ptr(p->arena, ci->base_class),
                                    (int32_t)ci->base_offset, e->span);
        if (ci->base_class->cls->has_user_ctor || e == &none) {
            bos = cx_emit_object_init_stmts(p, bptr, ci->base_class, e->args, e->acnt, e->span);
            if (bos != NULL) cx_append_stmt(p, stmts, cnt, cap, bos);
        } else {
            wasmicc_cx_expr *obj = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, e->span);
            obj->as.unary.op = WASMICC_CUNOP_DEREF;
            obj->as.unary.operand = bptr;
            obj->type = ci->base_class;
            init_object(p, &out, obj, e->args, e->acnt, e->braced, e->span);
        }
    }

    if (ci->has_vtable && ci->vtable_sym != NULL) {
        wasmicc_cx_expr *vstore = cx_emit_vptr_store_expr(p, ident_of(p, this_sym, sp), rec, sp);
        if (vstore != NULL) {
            wasmicc_cx_stmt *vs = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
            vs->as.expr_stmt.expr = vstore;
            cx_append_stmt(p, stmts, cnt, cap, vs);
        }
    }

    for (i = 0u; i < ci->member_count; ++i) {
        const wasmicc_cx_member *fm = &ci->members[i];
        const cx_mem_init_entry *mi = NULL;
        wasmicc_cx_expr *mem;
        wasmicc_span msp;
        if (fm->kind != WASMICC_CXMEM_FIELD || fm->name == NULL) continue;
        for (j = 0u; j < ecnt && mi == NULL; ++j) {
            if (entries[j].name != NULL && strcmp(entries[j].name, fm->name) == 0) mi = &entries[j];
        }
        if (mi == NULL && fm->owner_class != NULL && (fm->owner_class != rec || fm->default_init == NULL)) continue;
        if (mi == NULL && fm->default_init == NULL && !has_default_ctor(fm->type)) {
            continue;
        }
        msp = mi != NULL ? mi->span : sp;
        mem = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, msp);
        mem->as.member.base = ident_of(p, this_sym, msp);
        mem->as.member.field_name = fm->name;
        mem->as.member.field = wasmicc_c_type_find_field(rec->c_type, fm->name);
        mem->as.member.is_arrow = 1;
        mem->type = fm->type;
        if (mi != NULL) {
            init_object(p, &out, mem, mi->args, mi->acnt, mi->braced, msp);
        } else if (fm->default_init != NULL) {
            wasmicc_cx_expr *di = fm->default_init;
            init_object(p, &out, mem, &di, 1u, 0, msp);
        } else {
            init_object(p, &out, mem, NULL, 0u, 0, msp);
        }
    }
}

void cx_ensure_implicit_ctor(cx_parser *p, wasmicc_cx_type *rec, wasmicc_span sp)
{
    wasmicc_cx_class_info *ci = rec->cls;
    size_t i;
    int need = 0;
    wasmicc_cx_member *def_user_ctor = NULL;
    if (ci == NULL) return;
    if (ci->has_user_ctor) {
        for (i = 0u; i < ci->member_count; ++i) {
            wasmicc_cx_member *cm = &ci->members[i];
            if (cm->kind == WASMICC_CXMEM_CTOR && cm->is_defaulted && cm->body_end == cm->body_start &&
                cm->type != NULL && cm->type->param_count == 0u && cm->sym != NULL) {
                def_user_ctor = cm;
                break;
            }
        }
        if (def_user_ctor == NULL) return;
        need = 1;
    } else if (ci->def_ctor_sym != NULL) {
        return;
    }
    if (!need && ci->has_vtable) need = 1;
    if (!need && ci->base_class != NULL && ci->base_class->cls != NULL &&
        (ci->base_class->cls->def_ctor_sym != NULL || ci->base_class->cls->has_user_ctor ||
         ci->base_class->cls->has_vtable)) {
        need = 1;
    }
    if (!need) {
        for (i = 0u; i < ci->member_count; ++i) {
            const wasmicc_cx_member *fm = &ci->members[i];
            if (fm->kind == WASMICC_CXMEM_FIELD && fm->owner_class == NULL) {
                if (fm->default_init != NULL) { need = 1; break; }
                if (fm->type != NULL && (fm->type->kind == WASMICC_CX_STRUCT || fm->type->kind == WASMICC_CX_UNION) &&
                    fm->type->cls != NULL && (fm->type->cls->has_user_ctor || fm->type->cls->def_ctor_sym != NULL)) {
                    need = 1;
                    break;
                }
            }
        }
    }
    if (!need) return;
    {
        const wasmicc_cx_type *this_pt = wasmicc_cx_type_ptr(p->arena, rec);
        const wasmicc_cx_type *u_fty = wasmicc_cx_type_func(
            p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), NULL, 0u, 0);
        const wasmicc_cx_type *c_fty = wasmicc_cx_type_func(
            p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), &this_pt, 1u, 0);
        wasmicc_cx_sym *csym = def_user_ctor != NULL ? def_user_ctor->sym
            : (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        wasmicc_cx_sym *this_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        wasmicc_cx_stmt **stmts = NULL;
        size_t cnt = 0u, cap = 0u;
        wasmicc_cx_stmt *blk;
        wasmicc_cx_decl *d;
        wasmicc_cx_member *cm;
        const char *cname = rec->tag != NULL ? rec->tag : "_ctor";
        if (def_user_ctor == NULL) {
            csym->name = cname;
            csym->mangled_name = wasmicc_cx_mangle_method(
                p->arena, ci->ns_parts, ci->ns_count, 0, 1, cname, u_fty);
            csym->type = c_fty;
            csym->kind = WASMICC_CXSYM_FUNC;
            csym->is_inline = 1;
        }
        this_sym->name = "this";
        this_sym->mangled_name = "this";
        this_sym->type = this_pt;
        this_sym->kind = WASMICC_CXSYM_PARAM;
        cx_emit_ctor_prologue(p, rec, this_sym, 0u, 0u, &stmts, &cnt, &cap, sp);
        blk = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
        blk->as.block.stmts = stmts;
        blk->as.block.count = cnt;
        d = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
        d->kind = WASMICC_CXDECL_FUNC;
        d->sym = csym;
        d->span = sp;
        d->param_count = 1u;
        d->params = (wasmicc_cx_sym **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_sym *));
        d->params[0] = this_sym;
        d->body = blk;
        if (p->cur_tu != NULL && p->cur_tu_cap != NULL) cx_append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
        if (def_user_ctor == NULL) {
            ci->def_ctor_sym = csym;
            cm = cx_add_class_member(p, ci);
            if (cm != NULL) {
                cm->kind = WASMICC_CXMEM_CTOR;
                cm->access = WASMICC_CXACC_PUBLIC;
                cm->name = cname;
                cm->type = u_fty;
                cm->sym = csym;
                cm->is_defaulted = 1;
            }
        }
    }
}

int cx_type_needs_copy_move_ctor(const wasmicc_cx_type *ty, int is_move)
{
    size_t i;
    if (ty == NULL) return 0;
    if (ty->unqual_self != NULL) ty = ty->unqual_self;
    if (ty->kind == WASMICC_CX_ARRAY) return cx_type_needs_copy_move_ctor(ty->elem, is_move);
    if ((ty->kind != WASMICC_CX_STRUCT && ty->kind != WASMICC_CX_UNION) || ty->cls == NULL) return 0;
    if (ty->cls->has_vtable) return 1;
    if (is_move) {
        if (ty->cls->has_user_move_ctor || ty->cls->move_ctor_sym != NULL ||
            ty->cls->has_user_copy_ctor || ty->cls->copy_ctor_sym != NULL) return 1;
    } else {
        if (ty->cls->has_user_copy_ctor || ty->cls->copy_ctor_sym != NULL) return 1;
    }
    if (ty->cls->base_class != NULL && cx_type_needs_copy_move_ctor(ty->cls->base_class, is_move)) return 1;
    for (i = 0u; i < ty->cls->member_count; ++i) {
        const wasmicc_cx_member *m = &ty->cls->members[i];
        if (m->kind == WASMICC_CXMEM_FIELD && m->owner_class == NULL &&
            cx_type_needs_copy_move_ctor(m->type, is_move)) {
            return 1;
        }
    }
    return 0;
}

static int type_needs_copy_move_assign(const wasmicc_cx_type *ty, int is_move)
{
    size_t i;
    if (ty == NULL) return 0;
    if (ty->unqual_self != NULL) ty = ty->unqual_self;
    if (ty->kind == WASMICC_CX_ARRAY) return type_needs_copy_move_assign(ty->elem, is_move);
    if ((ty->kind != WASMICC_CX_STRUCT && ty->kind != WASMICC_CX_UNION) || ty->cls == NULL) return 0;
    if (is_move) {
        if (ty->cls->has_user_move_assign || ty->cls->move_assign_sym != NULL ||
            ty->cls->has_user_copy_assign || ty->cls->copy_assign_sym != NULL) return 1;
    } else {
        if (ty->cls->has_user_copy_assign || ty->cls->copy_assign_sym != NULL) return 1;
    }
    if (ty->cls->base_class != NULL && type_needs_copy_move_assign(ty->cls->base_class, is_move)) return 1;
    for (i = 0u; i < ty->cls->member_count; ++i) {
        const wasmicc_cx_member *m = &ty->cls->members[i];
        if (m->kind == WASMICC_CXMEM_FIELD && m->owner_class == NULL &&
            type_needs_copy_move_assign(m->type, is_move)) {
            return 1;
        }
    }
    return 0;
}

wasmicc_cx_expr *cx_make_xvalue_wrap(cx_parser *p, wasmicc_cx_expr *lval, wasmicc_span sp)
{
    wasmicc_cx_expr *d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
    d->as.unary.op = WASMICC_CUNOP_DEREF;
    d->as.unary.operand = cx_make_addr_of(p, lval, sp);
    d->type = lval->type;
    d->is_xvalue = 1;
    return d;
}

static void emit_special_ctor_body(
    cx_parser *p, wasmicc_cx_type *rec, wasmicc_cx_sym *csym, int is_move, wasmicc_span sp)
{
    wasmicc_cx_class_info *ci = rec->cls;
    const wasmicc_cx_type *this_pt = wasmicc_cx_type_ptr(p->arena, rec);
    const wasmicc_cx_type *o_ref = is_move
        ? wasmicc_cx_type_rref(p->arena, rec)
        : wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_qual(p->arena, rec, 1, 0));
    wasmicc_cx_sym *this_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    wasmicc_cx_sym *o_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    wasmicc_cx_stmt **stmts = NULL;
    size_t cnt = 0u, cap = 0u, i;
    wasmicc_cx_stmt *blk;
    wasmicc_cx_decl *d;
    this_sym->name = "this"; this_sym->mangled_name = "this";
    this_sym->type = this_pt; this_sym->kind = WASMICC_CXSYM_PARAM;
    o_sym->name = "o"; o_sym->mangled_name = "o";
    o_sym->type = o_ref; o_sym->kind = WASMICC_CXSYM_PARAM;

    if (ci->base_class != NULL && ci->base_class->cls != NULL) {
        wasmicc_cx_expr *th_b = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        wasmicc_cx_expr *o_id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        wasmicc_cx_expr *o_dr = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
        wasmicc_cx_expr *bm = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
        wasmicc_cx_expr *bptr, *rhs_arg;
        wasmicc_cx_stmt *bos;
        th_b->as.ident.sym = this_sym; th_b->type = this_pt;
        o_id->as.ident.sym = o_sym; o_id->type = o_ref;
        o_dr->as.unary.op = WASMICC_CUNOP_DEREF; o_dr->as.unary.operand = o_id; o_dr->type = o_ref->pointee;
        bm->as.member.base = o_dr; bm->as.member.field_name = "__base";
        bm->as.member.field = wasmicc_c_type_find_field(rec->c_type, "__base");
        bm->type = ci->base_class;
        rhs_arg = is_move ? cx_make_xvalue_wrap(p, bm, sp) : bm;
        bptr = cx_adjust_ptr_offset(p, th_b, wasmicc_cx_type_ptr(p->arena, ci->base_class),
                                 (int32_t)ci->base_offset, sp);
        bos = cx_emit_object_init_stmts_ex(p, bptr, ci->base_class, &rhs_arg, 1u, 1, sp);
        if (bos != NULL) cx_append_stmt(p, &stmts, &cnt, &cap, bos);
    }
    if (ci->has_vtable && ci->vtable_sym != NULL) {
        wasmicc_cx_expr *th_v = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        wasmicc_cx_expr *vstore;
        th_v->as.ident.sym = this_sym; th_v->type = this_pt;
        vstore = cx_emit_vptr_store_expr(p, th_v, rec, sp);
        if (vstore != NULL) {
            wasmicc_cx_stmt *vs = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
            vs->as.expr_stmt.expr = vstore;
            cx_append_stmt(p, &stmts, &cnt, &cap, vs);
        }
    }
    for (i = 0u; i < ci->member_count; ++i) {
        const wasmicc_cx_member *fm = &ci->members[i];
        const wasmicc_c_field *cf;
        wasmicc_cx_expr *th, *lhs_m, *o_id, *o_dr, *rhs_m;
        if (fm->kind != WASMICC_CXMEM_FIELD || fm->name == NULL || fm->owner_class != NULL) continue;
        cf = wasmicc_c_type_find_field(rec->c_type, fm->name);
        if (cf == NULL) continue;
        th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        th->as.ident.sym = this_sym; th->type = this_pt;
        lhs_m = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
        lhs_m->as.member.base = th; lhs_m->as.member.field_name = fm->name;
        lhs_m->as.member.field = cf; lhs_m->as.member.is_arrow = 1; lhs_m->type = fm->type;

        o_id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        o_id->as.ident.sym = o_sym; o_id->type = o_ref;
        o_dr = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
        o_dr->as.unary.op = WASMICC_CUNOP_DEREF; o_dr->as.unary.operand = o_id; o_dr->type = o_ref->pointee;
        rhs_m = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
        rhs_m->as.member.base = o_dr; rhs_m->as.member.field_name = fm->name;
        rhs_m->as.member.field = cf; rhs_m->type = fm->type;

        if (fm->type != NULL && cx_type_is_record(fm->type) && cx_type_needs_copy_move_ctor(fm->type, is_move)) {
            wasmicc_cx_expr *arg = is_move ? cx_make_xvalue_wrap(p, rhs_m, sp) : rhs_m;
            wasmicc_cx_stmt *os = cx_emit_object_init_stmts_ex(
                p, cx_make_addr_of(p, lhs_m, sp), fm->type, &arg, 1u, 1, sp);
            if (os != NULL) cx_append_stmt(p, &stmts, &cnt, &cap, os);
        } else if (fm->type != NULL && fm->type->kind == WASMICC_CX_ARRAY &&
                   fm->type->elem != NULL && cx_type_is_record(fm->type->elem) &&
                   cx_type_needs_copy_move_ctor(fm->type->elem, is_move)) {
            uint32_t k;
            for (k = 0u; k < fm->type->array_len; ++k) {
                wasmicc_cx_expr *idx = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                wasmicc_cx_expr *le = cx_alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
                wasmicc_cx_expr *re = cx_alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
                wasmicc_cx_expr *arg;
                wasmicc_cx_stmt *os;
                idx->as.int_lit.val = (int64_t)k; idx->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                le->as.index_op.base = lhs_m; le->as.index_op.index = idx; le->type = fm->type->elem;
                re->as.index_op.base = rhs_m; re->as.index_op.index = idx; re->type = fm->type->elem;
                arg = is_move ? cx_make_xvalue_wrap(p, re, sp) : re;
                os = cx_emit_object_init_stmts_ex(
                    p, cx_make_addr_of(p, le, sp), fm->type->elem, &arg, 1u, 1, sp);
                if (os != NULL) cx_append_stmt(p, &stmts, &cnt, &cap, os);
            }
        } else if (fm->type != NULL && fm->type->kind != WASMICC_CX_ARRAY) {
            wasmicc_cx_expr *asn = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
            asn->as.binary.op = WASMICC_CBIN_ASSIGN;
            asn->as.binary.lhs = lhs_m; asn->as.binary.rhs = rhs_m; asn->type = fm->type;
            es->as.expr_stmt.expr = asn;
            cx_append_stmt(p, &stmts, &cnt, &cap, es);
        }
    }
    blk = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
    blk->as.block.stmts = stmts; blk->as.block.count = cnt;
    d = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
    d->kind = WASMICC_CXDECL_FUNC;
    d->sym = csym;
    d->span = sp;
    d->param_count = 2u;
    d->params = (wasmicc_cx_sym **)wasmicc_arena_alloc(p->arena, 2u * sizeof(wasmicc_cx_sym *));
    d->params[0] = this_sym;
    d->params[1] = o_sym;
    d->body = blk;
    if (p->cur_tu != NULL && p->cur_tu_cap != NULL) cx_append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
}

static void emit_special_assign_body(
    cx_parser *p, wasmicc_cx_type *rec, wasmicc_cx_sym *msym, int is_move, wasmicc_span sp)
{
    wasmicc_cx_class_info *ci = rec->cls;
    const wasmicc_cx_type *this_pt = wasmicc_cx_type_ptr(p->arena, rec);
    const wasmicc_cx_type *o_ref = is_move
        ? wasmicc_cx_type_rref(p->arena, rec)
        : wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_qual(p->arena, rec, 1, 0));
    wasmicc_cx_sym *this_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    wasmicc_cx_sym *o_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    wasmicc_cx_stmt **stmts = NULL;
    size_t cnt = 0u, cap = 0u, i;
    wasmicc_cx_expr *ret_th;
    wasmicc_cx_stmt *ret_s, *blk;
    wasmicc_cx_decl *d;
    this_sym->name = "this"; this_sym->mangled_name = "this";
    this_sym->type = this_pt; this_sym->kind = WASMICC_CXSYM_PARAM;
    o_sym->name = "o"; o_sym->mangled_name = "o";
    o_sym->type = o_ref; o_sym->kind = WASMICC_CXSYM_PARAM;

    if (ci->base_class != NULL && ci->base_class->cls != NULL) {
        wasmicc_cx_expr *th_b = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        wasmicc_cx_expr *bptr, *lb, *o_id, *o_dr, *rb, *rhs_arg, *op_args[2], *res;
        wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
        th_b->as.ident.sym = this_sym; th_b->type = this_pt;
        bptr = cx_adjust_ptr_offset(p, th_b, wasmicc_cx_type_ptr(p->arena, ci->base_class),
                                 (int32_t)ci->base_offset, sp);
        lb = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
        lb->as.unary.op = WASMICC_CUNOP_DEREF; lb->as.unary.operand = bptr; lb->type = ci->base_class;
        o_id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp); o_id->as.ident.sym = o_sym; o_id->type = o_ref;
        o_dr = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
        o_dr->as.unary.op = WASMICC_CUNOP_DEREF; o_dr->as.unary.operand = o_id; o_dr->type = o_ref->pointee;
        rb = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
        rb->as.member.base = o_dr; rb->as.member.field_name = "__base";
        rb->as.member.field = wasmicc_c_type_find_field(rec->c_type, "__base");
        rb->type = ci->base_class;
        rhs_arg = is_move ? cx_make_xvalue_wrap(p, rb, sp) : rb;
        op_args[0] = lb; op_args[1] = rhs_arg;
        res = cx_try_overloaded_op(p, "operator=", op_args, 2u, sp);
        if (res == NULL) {
            res = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            res->as.binary.op = WASMICC_CBIN_ASSIGN; res->as.binary.lhs = lb; res->as.binary.rhs = rb;
            res->type = ci->base_class;
        }
        es->as.expr_stmt.expr = res;
        cx_append_stmt(p, &stmts, &cnt, &cap, es);
    }

    for (i = 0u; i < ci->member_count; ++i) {
        const wasmicc_cx_member *fm = &ci->members[i];
        const wasmicc_c_field *cf;
        wasmicc_cx_expr *th, *lhs_m, *o_id, *o_dr, *rhs_m;
        if (fm->kind != WASMICC_CXMEM_FIELD || fm->name == NULL || fm->owner_class != NULL) continue;
        cf = wasmicc_c_type_find_field(rec->c_type, fm->name);
        if (cf == NULL || fm->type == NULL || wasmicc_cx_type_is_ref(fm->type)) continue;
        th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp); th->as.ident.sym = this_sym; th->type = this_pt;
        lhs_m = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
        lhs_m->as.member.base = th; lhs_m->as.member.field_name = fm->name;
        lhs_m->as.member.field = cf; lhs_m->as.member.is_arrow = 1; lhs_m->type = fm->type;

        o_id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp); o_id->as.ident.sym = o_sym; o_id->type = o_ref;
        o_dr = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
        o_dr->as.unary.op = WASMICC_CUNOP_DEREF; o_dr->as.unary.operand = o_id; o_dr->type = o_ref->pointee;
        rhs_m = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
        rhs_m->as.member.base = o_dr; rhs_m->as.member.field_name = fm->name;
        rhs_m->as.member.field = cf; rhs_m->type = fm->type;

        if (cx_type_is_record(fm->type)) {
            wasmicc_cx_expr *op_args[2], *res;
            wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
            op_args[0] = lhs_m;
            op_args[1] = is_move ? cx_make_xvalue_wrap(p, rhs_m, sp) : rhs_m;
            res = cx_try_overloaded_op(p, "operator=", op_args, 2u, sp);
            if (res == NULL) {
                res = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
                res->as.binary.op = WASMICC_CBIN_ASSIGN; res->as.binary.lhs = lhs_m; res->as.binary.rhs = rhs_m;
                res->type = fm->type;
            }
            es->as.expr_stmt.expr = res;
            cx_append_stmt(p, &stmts, &cnt, &cap, es);
        } else if (fm->type->kind == WASMICC_CX_ARRAY && fm->type->elem != NULL &&
                   fm->type->elem->kind != WASMICC_CX_ARRAY) {
            uint32_t k;
            for (k = 0u; k < fm->type->array_len; ++k) {
                wasmicc_cx_expr *idx = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                wasmicc_cx_expr *le = cx_alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
                wasmicc_cx_expr *re = cx_alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
                wasmicc_cx_expr *op_args[2], *res;
                wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
                idx->as.int_lit.val = (int64_t)k; idx->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                le->as.index_op.base = lhs_m; le->as.index_op.index = idx; le->type = fm->type->elem;
                re->as.index_op.base = rhs_m; re->as.index_op.index = idx; re->type = fm->type->elem;
                if (cx_type_is_record(fm->type->elem)) {
                    op_args[0] = le; op_args[1] = is_move ? cx_make_xvalue_wrap(p, re, sp) : re;
                    res = cx_try_overloaded_op(p, "operator=", op_args, 2u, sp);
                } else {
                    res = NULL;
                }
                if (res == NULL) {
                    res = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
                    res->as.binary.op = WASMICC_CBIN_ASSIGN; res->as.binary.lhs = le; res->as.binary.rhs = re;
                    res->type = fm->type->elem;
                }
                es->as.expr_stmt.expr = res;
                cx_append_stmt(p, &stmts, &cnt, &cap, es);
            }
        } else {
            wasmicc_cx_expr *asn = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
            asn->as.binary.op = WASMICC_CBIN_ASSIGN; asn->as.binary.lhs = lhs_m; asn->as.binary.rhs = rhs_m;
            asn->type = fm->type;
            es->as.expr_stmt.expr = asn;
            cx_append_stmt(p, &stmts, &cnt, &cap, es);
        }
    }

    ret_th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    ret_th->as.ident.sym = this_sym; ret_th->type = this_pt;
    ret_s = cx_alloc_stmt(p, WASMICC_CXSTMT_RETURN, sp);
    ret_s->as.ret_stmt.expr = ret_th;
    cx_append_stmt(p, &stmts, &cnt, &cap, ret_s);

    blk = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
    blk->as.block.stmts = stmts; blk->as.block.count = cnt;
    d = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
    d->kind = WASMICC_CXDECL_FUNC;
    d->sym = msym;
    d->span = sp;
    d->param_count = 2u;
    d->params = (wasmicc_cx_sym **)wasmicc_arena_alloc(p->arena, 2u * sizeof(wasmicc_cx_sym *));
    d->params[0] = this_sym;
    d->params[1] = o_sym;
    d->body = blk;
    if (p->cur_tu != NULL && p->cur_tu_cap != NULL) cx_append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
}

/* What a generated copy or move of one part would use. */
typedef enum special_op { COPY_INIT, MOVE_INIT, COPY_ASSIGN, MOVE_ASSIGN } special_op;

/* Finds the constructor or operator= that takes rec by the wanted kind of reference, or NULL. */
static const wasmicc_cx_member *find_special(const wasmicc_cx_type *rec, special_op op, int by_rref)
{
    int is_init = op == COPY_INIT || op == MOVE_INIT;
    size_t i;
    for (i = 0u; i < rec->cls->member_count; ++i) {
        const wasmicc_cx_member *m = &rec->cls->members[i];
        const wasmicc_cx_type *p0;
        if (m->type == NULL || m->type->kind != WASMICC_CX_FUNC || m->type->param_count == 0u) continue;
        if (is_init ? m->kind != WASMICC_CXMEM_CTOR
                    : (m->kind != WASMICC_CXMEM_METHOD || m->name == NULL || strcmp(m->name, "operator=") != 0)) {
            continue;
        }
        if (m->type->param_count > 1u &&
            (m->sym == NULL || m->sym->default_args == NULL || m->sym->default_arg_count < 2u ||
             m->sym->default_args[1] == NULL)) {
            continue;
        }
        p0 = m->type->params[0];
        if ((p0->kind == WASMICC_CX_RREF) != by_rref) continue;
        if (wasmicc_cx_type_equal_unqual(wasmicc_cx_type_strip_ref(p0), rec)) return m;
    }
    return NULL;
}

/* Says whether an object of type ty can be copied or moved by a generated function. */
static int part_allows(const wasmicc_cx_type *ty, special_op op)
{
    int is_init = op == COPY_INIT || op == MOVE_INIT;
    int is_move = op == MOVE_INIT || op == MOVE_ASSIGN;
    const wasmicc_cx_member *m = NULL;
    if (ty == NULL) return 1;
    if (ty->kind == WASMICC_CX_ARRAY) return part_allows(ty->elem, op);
    if (wasmicc_cx_type_is_ref(ty)) return is_init && (is_move || ty->kind == WASMICC_CX_LREF);
    if (ty->is_const && !is_init) return 0;
    if (!cx_type_is_record(ty) || ty->cls == NULL) return 1;
    if (is_move && !ty->is_const) m = find_special(ty, op, 1);
    if (m == NULL) m = find_special(ty, op, 0);
    return m == NULL || !m->is_deleted;
}

/* Says whether every base and member of rec allows op; if not, the generated function is deleted. */
static int parts_allow(const wasmicc_cx_type *rec, special_op op)
{
    const wasmicc_cx_class_info *ci = rec->cls;
    size_t i;
    if (ci->base_class != NULL && !part_allows(ci->base_class, op)) return 0;
    for (i = 0u; i < ci->member_count; ++i) {
        const wasmicc_cx_member *m = &ci->members[i];
        if (m->kind == WASMICC_CXMEM_FIELD && !part_allows(m->type, op)) return 0;
    }
    return 1;
}

/* Marks a member that was declared = default as deleted when rec cannot support it. */
static int delete_if_impossible(const wasmicc_cx_type *rec, wasmicc_cx_member *m, special_op op)
{
    if (parts_allow(rec, op)) return 0;
    m->is_deleted = 1;
    m->sym->is_deleted = 1;
    return 1;
}

void cx_ensure_implicit_special_members(cx_parser *p, wasmicc_cx_type *rec, wasmicc_span sp)
{
    wasmicc_cx_class_info *ci = rec->cls;
    size_t i;
    const char *cname;
    const wasmicc_cx_type *this_pt;
    const wasmicc_cx_type *ret_lref;
    if (ci == NULL) return;
    cname = rec->tag != NULL ? rec->tag : "_ctor";
    this_pt = wasmicc_cx_type_ptr(p->arena, rec);
    ret_lref = wasmicc_cx_type_lref(p->arena, rec);

    /* 1. Emit bodies for user-declared =default copy/move ctors and copy/move assigns */
    for (i = 0u; i < ci->member_count; ++i) {
        wasmicc_cx_member *m = &ci->members[i];
        if (!m->is_defaulted || m->is_deleted || m->body_end > m->body_start || m->sym == NULL) continue;
        if (m->kind == WASMICC_CXMEM_CTOR && m->type != NULL && m->type->param_count == 1u) {
            const wasmicc_cx_type *p0 = m->type->params[0];
            if (p0 != NULL && p0->kind == WASMICC_CX_RREF &&
                wasmicc_cx_type_equal_unqual(p0->pointee, rec)) {
                if (!delete_if_impossible(rec, m, MOVE_INIT)) emit_special_ctor_body(p, rec, m->sym, 1, sp);
            } else if (p0 != NULL && p0->kind == WASMICC_CX_LREF &&
                       wasmicc_cx_type_equal_unqual(p0->pointee, rec)) {
                if (!delete_if_impossible(rec, m, COPY_INIT)) emit_special_ctor_body(p, rec, m->sym, 0, sp);
            }
        } else if (m->kind == WASMICC_CXMEM_METHOD && !m->is_static && m->name != NULL &&
                   strcmp(m->name, "operator=") == 0 && m->type != NULL && m->type->param_count == 1u) {
            const wasmicc_cx_type *p0 = m->type->params[0];
            if (p0 != NULL && p0->kind == WASMICC_CX_RREF &&
                wasmicc_cx_type_equal_unqual(p0->pointee, rec)) {
                if (!delete_if_impossible(rec, m, MOVE_ASSIGN)) emit_special_assign_body(p, rec, m->sym, 1, sp);
            } else if (p0 != NULL && p0->kind == WASMICC_CX_LREF &&
                       wasmicc_cx_type_equal_unqual(p0->pointee, rec)) {
                if (!delete_if_impossible(rec, m, COPY_ASSIGN)) emit_special_assign_body(p, rec, m->sym, 0, sp);
            }
        }
    }

    /* 2. Implicit copy constructor */
    if (!ci->has_user_copy_ctor) {
        const wasmicc_cx_type *pt = wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_qual(p->arena, rec, 1, 0));
        const wasmicc_cx_type *u_fty = wasmicc_cx_type_func(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), &pt, 1u, 0);
        if (ci->has_user_move_ctor || ci->has_user_move_assign || !parts_allow(rec, COPY_INIT)) {
            wasmicc_cx_member *cm = cx_add_class_member(p, ci);
            if (cm != NULL) {
                cm->kind = WASMICC_CXMEM_CTOR; cm->access = WASMICC_CXACC_PUBLIC;
                cm->name = cname; cm->type = u_fty; cm->is_deleted = 1;
            }
        } else if (cx_type_needs_copy_move_ctor(rec, 0)) {
            const wasmicc_cx_type *c_ptys[2];
            const wasmicc_cx_type *c_fty;
            wasmicc_cx_sym *csym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
            wasmicc_cx_member *cm;
            c_ptys[0] = this_pt; c_ptys[1] = pt;
            c_fty = wasmicc_cx_type_func(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), c_ptys, 2u, 0);
            csym->name = cname;
            csym->mangled_name = wasmicc_cx_mangle_method(p->arena, ci->ns_parts, ci->ns_count, 0, 1, cname, u_fty);
            csym->type = c_fty; csym->kind = WASMICC_CXSYM_FUNC; csym->is_inline = 1;
            emit_special_ctor_body(p, rec, csym, 0, sp);
            ci->copy_ctor_sym = csym;
            cm = cx_add_class_member(p, ci);
            if (cm != NULL) {
                cm->kind = WASMICC_CXMEM_CTOR; cm->access = WASMICC_CXACC_PUBLIC;
                cm->name = cname; cm->type = u_fty; cm->sym = csym; cm->is_defaulted = 1;
            }
        }
    }

    /* 3. Implicit move constructor */
    if (!ci->has_user_move_ctor && !ci->has_user_copy_ctor &&
        !ci->has_user_copy_assign && !ci->has_user_move_assign && !ci->has_user_dtor &&
        cx_type_needs_copy_move_ctor(rec, 1) && parts_allow(rec, MOVE_INIT)) {
        const wasmicc_cx_type *pt = wasmicc_cx_type_rref(p->arena, rec);
        const wasmicc_cx_type *u_fty = wasmicc_cx_type_func(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), &pt, 1u, 0);
        const wasmicc_cx_type *c_ptys[2];
        const wasmicc_cx_type *c_fty;
        wasmicc_cx_sym *csym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        wasmicc_cx_member *cm;
        c_ptys[0] = this_pt; c_ptys[1] = pt;
        c_fty = wasmicc_cx_type_func(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), c_ptys, 2u, 0);
        csym->name = cname;
        csym->mangled_name = wasmicc_cx_mangle_method(p->arena, ci->ns_parts, ci->ns_count, 0, 1, cname, u_fty);
        csym->type = c_fty; csym->kind = WASMICC_CXSYM_FUNC; csym->is_inline = 1;
        emit_special_ctor_body(p, rec, csym, 1, sp);
        ci->move_ctor_sym = csym;
        cm = cx_add_class_member(p, ci);
        if (cm != NULL) {
            cm->kind = WASMICC_CXMEM_CTOR; cm->access = WASMICC_CXACC_PUBLIC;
            cm->name = cname; cm->type = u_fty; cm->sym = csym; cm->is_defaulted = 1;
        }
    }

    /* 4. Implicit copy assignment */
    if (!ci->has_user_copy_assign) {
        const wasmicc_cx_type *pt = wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_qual(p->arena, rec, 1, 0));
        const wasmicc_cx_type *u_fty = wasmicc_cx_type_func(p->arena, ret_lref, &pt, 1u, 0);
        if (ci->has_user_move_ctor || ci->has_user_move_assign || !parts_allow(rec, COPY_ASSIGN)) {
            const wasmicc_cx_type *c_ptys[2];
            const wasmicc_cx_type *c_fty;
            wasmicc_cx_sym *msym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
            wasmicc_cx_member *cm;
            c_ptys[0] = this_pt; c_ptys[1] = pt;
            c_fty = wasmicc_cx_type_func(p->arena, ret_lref, c_ptys, 2u, 0);
            msym->name = "operator=";
            msym->mangled_name = wasmicc_cx_mangle_method(p->arena, ci->ns_parts, ci->ns_count, 0, 0, "operator=", u_fty);
            msym->type = c_fty; msym->kind = WASMICC_CXSYM_FUNC; msym->is_member_func = 1; msym->is_deleted = 1;
            cm = cx_add_class_member(p, ci);
            if (cm != NULL) {
                cm->kind = WASMICC_CXMEM_METHOD; cm->access = WASMICC_CXACC_PUBLIC;
                cm->name = "operator="; cm->type = u_fty; cm->sym = msym; cm->is_deleted = 1;
            }
        } else if (type_needs_copy_move_assign(rec, 0)) {
            const wasmicc_cx_type *c_ptys[2];
            const wasmicc_cx_type *c_fty;
            wasmicc_cx_sym *msym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
            wasmicc_cx_member *cm;
            c_ptys[0] = this_pt; c_ptys[1] = pt;
            c_fty = wasmicc_cx_type_func(p->arena, ret_lref, c_ptys, 2u, 0);
            msym->name = "operator=";
            msym->mangled_name = wasmicc_cx_mangle_method(p->arena, ci->ns_parts, ci->ns_count, 0, 0, "operator=", u_fty);
            msym->type = c_fty; msym->kind = WASMICC_CXSYM_FUNC; msym->is_inline = 1; msym->is_member_func = 1;
            emit_special_assign_body(p, rec, msym, 0, sp);
            ci->copy_assign_sym = msym;
            cm = cx_add_class_member(p, ci);
            if (cm != NULL) {
                cm->kind = WASMICC_CXMEM_METHOD; cm->access = WASMICC_CXACC_PUBLIC;
                cm->name = "operator="; cm->type = u_fty; cm->sym = msym; cm->is_defaulted = 1;
            }
        }
    }

    /* 5. Implicit move assignment */
    if (!ci->has_user_move_assign && !ci->has_user_copy_ctor &&
        !ci->has_user_copy_assign && !ci->has_user_move_ctor && !ci->has_user_dtor &&
        type_needs_copy_move_assign(rec, 1) && parts_allow(rec, MOVE_ASSIGN)) {
        const wasmicc_cx_type *pt = wasmicc_cx_type_rref(p->arena, rec);
        const wasmicc_cx_type *u_fty = wasmicc_cx_type_func(p->arena, ret_lref, &pt, 1u, 0);
        const wasmicc_cx_type *c_ptys[2];
        const wasmicc_cx_type *c_fty;
        wasmicc_cx_sym *msym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        wasmicc_cx_member *cm;
        c_ptys[0] = this_pt; c_ptys[1] = pt;
        c_fty = wasmicc_cx_type_func(p->arena, ret_lref, c_ptys, 2u, 0);
        msym->name = "operator=";
        msym->mangled_name = wasmicc_cx_mangle_method(p->arena, ci->ns_parts, ci->ns_count, 0, 0, "operator=", u_fty);
        msym->type = c_fty; msym->kind = WASMICC_CXSYM_FUNC; msym->is_inline = 1; msym->is_member_func = 1;
        emit_special_assign_body(p, rec, msym, 1, sp);
        ci->move_assign_sym = msym;
        cm = cx_add_class_member(p, ci);
        if (cm != NULL) {
            cm->kind = WASMICC_CXMEM_METHOD; cm->access = WASMICC_CXACC_PUBLIC;
            cm->name = "operator="; cm->type = u_fty; cm->sym = msym; cm->is_defaulted = 1;
        }
    }
}

wasmicc_cx_member *cx_match_class_ctor_decl(const wasmicc_cx_type *rec, const wasmicc_cx_type *fty)
{
    size_t i;
    if (rec == NULL || rec->cls == NULL || fty == NULL) return NULL;
    for (i = 0u; i < rec->cls->member_count; ++i) {
        wasmicc_cx_member *m = &rec->cls->members[i];
        if (m->kind == WASMICC_CXMEM_CTOR && m->type != NULL &&
            m->type->param_count == fty->param_count) {
            size_t k;
            int eq = 1;
            for (k = 0u; k < fty->param_count; ++k) {
                if (!wasmicc_cx_type_equal_unqual(m->type->params[k], fty->params[k])) { eq = 0; break; }
            }
            if (eq) return m;
        }
    }
    return NULL;
}

wasmicc_cx_member *cx_match_class_method_decl(
    const wasmicc_cx_type *rec, const char *name, const wasmicc_cx_type *fty,
    int is_const_m, int rq, int is_conv)
{
    size_t i;
    if (rec == NULL || rec->cls == NULL) return NULL;
    for (i = 0u; i < rec->cls->member_count; ++i) {
        wasmicc_cx_member *m = &rec->cls->members[i];
        if (m->kind == WASMICC_CXMEM_METHOD && m->type != NULL && m->type->kind == WASMICC_CX_FUNC &&
            m->is_conversion == is_conv &&
            ((is_conv && fty != NULL && m->type->ret != NULL &&
              wasmicc_cx_type_equal_unqual(m->type->ret, fty->ret)) ||
             (!is_conv && name != NULL && m->name != NULL && strcmp(m->name, name) == 0)) &&
            (int)m->is_const_method == is_const_m && (int)m->ref_qual == rq &&
            fty != NULL && m->type->param_count == fty->param_count) {
            size_t k;
            int eq = 1;
            for (k = 0u; k < fty->param_count; ++k) {
                if (!wasmicc_cx_type_equal_unqual(m->type->params[k], fty->params[k])) { eq = 0; break; }
            }
            if (eq) return m;
        }
    }
    return NULL;
}
