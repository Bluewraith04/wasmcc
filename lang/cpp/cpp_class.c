/* Class layout, vtables, special members and class type queries. */
#include "cpp_internal.h"
#include "cpp_mangle.h"

#include <string.h>

typedef struct cx_mem_init_entry {
    const char *name;
    size_t pos; /* the bracket before the arguments, which are parsed when the member is initialised */
    int braced; /* written with { } */
    wasmicc_span span;
} cx_mem_init_entry;

static int same_but_cv(const wasmicc_cx_type *a, const wasmicc_cx_type *b);

int cx_type_strict_equal(const wasmicc_cx_type *a, const wasmicc_cx_type *b)
{
    if (a == b) return 1;
    if (a == NULL || b == NULL) return 0;
    return a->is_const == b->is_const && a->is_volatile == b->is_volatile && same_but_cv(a, b);
}

/* Compares two types exactly, apart from their own const and volatile. */
static int same_but_cv(const wasmicc_cx_type *a, const wasmicc_cx_type *b)
{
    size_t i;
    if (a == b) return 1;
    if (a == NULL || b == NULL || a->kind != b->kind) return 0;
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
            if (!same_but_cv(a->params[i], b->params[i])) return 0; /* f(const int) is f(int) */
        }
        return 1;
    case WASMICC_CX_STRUCT:
    case WASMICC_CX_UNION:
        if (a->cls != NULL && b->cls != NULL) return a->cls == b->cls;
        if (a->c_type != NULL && b->c_type != NULL) return a->c_type == b->c_type;
        return a->tag != NULL && b->tag != NULL && strcmp(a->tag, b->tag) == 0;
    case WASMICC_CX_ENUM:
    case WASMICC_CX_TPARAM:
        return wasmicc_cx_type_equal_unqual(a, b);
    default:
        return 1;
    }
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

/* Says whether derived, which is completed for this, has base among its bases. */
int cx_is_derived(cx_parser *p, const wasmicc_cx_type *derived, const wasmicc_cx_type *base)
{
    if (!cx_type_is_record(derived) || !cx_type_is_record(base)) return 0;
    if (!wasmicc_cx_type_equal_unqual(derived, base)) cx_complete_class(p, derived, cx_peek(p)->span);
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

/* Says whether two functions take the same parameters. */
static int same_params(const wasmicc_cx_type *a, const wasmicc_cx_type *b)
{
    size_t k;
    if (a->param_count != b->param_count || a->is_variadic != b->is_variadic) return 0;
    for (k = 0u; k < a->param_count; ++k) {
        if (!type_same_param_unqual_top(a->params[k], b->params[k])) return 0;
    }
    return 1;
}

static int is_covariant_return_ok(cx_parser *p, const wasmicc_cx_type *der_ret, const wasmicc_cx_type *base_ret)
{
    if (der_ret == NULL || base_ret == NULL) return 0;
    if (cx_type_equal_strict(der_ret, base_ret)) return 1;
    if (der_ret->kind == WASMICC_CX_PTR && base_ret->kind == WASMICC_CX_PTR) {
        if (cx_type_is_record(der_ret->pointee) && cx_type_is_record(base_ret->pointee)) {
            return cx_is_derived(p, der_ret->pointee, base_ret->pointee) &&
                   !(der_ret->pointee->is_const && !base_ret->pointee->is_const);
        }
    }
    if (der_ret->kind == WASMICC_CX_RREF && base_ret->kind == WASMICC_CX_RREF) {
        if (cx_type_is_record(der_ret->pointee) && cx_type_is_record(base_ret->pointee)) {
            return cx_is_derived(p, der_ret->pointee, base_ret->pointee) &&
                   !(der_ret->pointee->is_const && !base_ret->pointee->is_const);
        }
    }
    if (der_ret->kind == WASMICC_CX_LREF && base_ret->kind == WASMICC_CX_LREF) {
        if (cx_type_is_record(der_ret->pointee) && cx_type_is_record(base_ret->pointee)) {
            return cx_is_derived(p, der_ret->pointee, base_ret->pointee) &&
                   !(der_ret->pointee->is_const && !base_ret->pointee->is_const);
        }
    }
    return 0;
}

static int methods_override_match(const wasmicc_cx_member *bm, const wasmicc_cx_member *dm)
{
    if (bm == NULL || dm == NULL) return 0;
    if (bm->kind == WASMICC_CXMEM_DTOR && dm->kind == WASMICC_CXMEM_DTOR) return 1;
    if (bm->kind != WASMICC_CXMEM_METHOD || dm->kind != WASMICC_CXMEM_METHOD) return 0;
    if (bm->is_static || dm->is_static) return 0;
    if (bm->name == NULL || dm->name == NULL || strcmp(bm->name, dm->name) != 0) return 0;
    if (bm->is_const_method != dm->is_const_method || bm->ref_qual != dm->ref_qual) return 0;
    if (bm->type == NULL || dm->type == NULL) return 0;
    if (!same_params(bm->type, dm->type)) return 0;
    if (strcmp(bm->name, "operator$conv") == 0) {
        return cx_type_equal_strict(dm->type->ret, bm->type->ret);
    }
    return 1;
}

/* Says whether the copy assignment that rec gets by itself overrides a function of its base class. */
static int overrides_by_copying(const wasmicc_cx_type *rec)
{
    const wasmicc_cx_class_info *bci = rec->cls->base_class != NULL ? rec->cls->base_class->cls : NULL;
    size_t k;
    for (k = 0u; bci != NULL && k < bci->vtable_size; ++k) {
        const wasmicc_cx_member *m = bci->vtable_members[k];
        const wasmicc_cx_type *pt = m != NULL && m->kind == WASMICC_CXMEM_METHOD && strcmp(m->name, "operator=") == 0 &&
                                    m->type->param_count == 1u ? m->type->params[0] : NULL;
        if (pt != NULL && pt->kind == WASMICC_CX_LREF && pt->pointee->is_const &&
            wasmicc_cx_type_equal_unqual(pt->pointee, rec)) return 1;
    }
    return 0;
}

void cx_build_class_vtable(cx_parser *p, wasmicc_cx_type *rec, int has_vt, wasmicc_span sp)
{
    wasmicc_cx_class_info *ci = rec != NULL ? rec->cls : NULL;
    wasmicc_cx_sym **entries = NULL;
    wasmicc_cx_member **vmembers = NULL;
    size_t sz = 0u, cap = 0u, i, k;
    if (ci == NULL) return;
    if (!ci->has_user_copy_assign && overrides_by_copying(rec)) {
        const size_t at = ci->member_count;
        cx_need_named_assign(p, rec, "operator=", sp);
        if (ci->member_count > at) { /* virtual, so its body is written with the class */
            ci->copy_assign_sym = ci->members[at].sym;
            ci->copy_assign_sym->fn_body = NULL;
        }
    }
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
        if (m->owner_class != NULL) continue;
        if (m->is_static) {
            for (k = 0u; k < sz && !methods_override_match(vmembers[k], m); ++k) {}
            if (k == sz && !m->is_override && !m->is_final && !m->is_pure_virtual) continue;
            p->is_quiet = 0;
            cx_error_with(p, m->sym != NULL ? m->sym->span : sp,
                          k < sz ? "'%1' is virtual in the base class, so it cannot be static here"
                                 : "'%1' is static, so it cannot be virtual", NULL, m->name, NULL, NULL);
            continue;
        }
        for (k = 0u; k < sz; ++k) {
            if (methods_override_match(vmembers[k], m)) {
                found_slot = (int)k;
                break;
            }
        }
        if (found_slot >= 0) {
            wasmicc_cx_member *bm = vmembers[found_slot];
            p->is_quiet = 0; /* each member can have an error of its own */
            if (m->kind == WASMICC_CXMEM_METHOD && !is_covariant_return_ok(p, m->type->ret, bm->type->ret)) {
                cx_error_with(p, m->sym != NULL ? m->sym->span : sp,
                              "'%1' must return '%2', like the function that it overrides", NULL, m->name,
                              cx_type_text(p, bm->type->ret), NULL);
            }
            if (bm->is_final) {
                cx_error_with(p, m->sym != NULL ? m->sym->span : sp,
                              "'%1' is final in the base class, so it cannot be overridden", NULL, m->name, NULL, NULL);
            }
            m->is_virtual = 1;
            m->vslot = (int32_t)found_slot;
            if (m->sym != NULL) {
                m->sym->is_virtual = 1;
                m->sym->vslot = (int32_t)found_slot;
            }
            entries[found_slot] = m->is_pure_virtual ? NULL : m->sym;
            vmembers[found_slot] = m;
            if (m->kind == WASMICC_CXMEM_DTOR) {
                entries[found_slot + 1] = m->is_pure_virtual || m->is_deleted ? NULL : cx_make_deleting_dtor(p, rec, sp);
                vmembers[found_slot + 1] = m;
            }
            has_vt = 1;
        } else {
            if (m->is_override && ci->lacks_base) {
                continue;
            } else if (m->is_override) {
                const char *near = ci->base_class != NULL ? cx_find_similar_member(ci->base_class, m->name, 1) : NULL;
                p->is_quiet = 0;
                cx_error_with(p, m->sym != NULL ? m->sym->span : sp, "'%1' overrides nothing in the base class",
                              near != NULL ? "did you mean '%2'?" : NULL, m->name, near, NULL);
            } else if (!m->is_virtual && (m->is_final || m->is_pure_virtual)) {
                p->is_quiet = 0;
                cx_error_with(p, m->sym != NULL ? m->sym->span : sp,
                              m->is_final ? "'%1' is not virtual, so it cannot be final" : "'%1' is not virtual, so it cannot be '= 0'",
                              "add 'virtual'", m->name, NULL, NULL);
            }
            if (m->is_virtual) {
                if (sz + 2u > cap) {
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
                if (m->kind == WASMICC_CXMEM_DTOR) { /* the next slot destroys and frees */
                    entries[sz] = m->is_pure_virtual || m->is_deleted ? NULL : cx_make_deleting_dtor(p, rec, sp);
                    vmembers[sz] = m;
                    sz++;
                }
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

/* The bytes of class t that hold its members: a derived class may use the padding after them. */
uint32_t cx_data_size(const wasmicc_cx_type *t)
{
    uint32_t end = 0u;
    size_t i;
    if (t->unqual_self != NULL) t = t->unqual_self;
    if (t->cls == NULL || t->kind != WASMICC_CX_STRUCT || cx_is_pod_ty(t)) {
        return t->cls != NULL && cx_is_empty_ty(t) ? 0u : t->c_type->size;
    }
    if (cx_is_empty_ty(t)) return 0u;
    for (i = 0u; i < t->field_count; ++i) {
        const wasmicc_c_field *f = &t->c_type->fields[i];
        uint32_t stop = f->offset;
        if (f->is_bitfield) stop += (f->bit_offset + f->bit_width + 7u) / 8u;
        else if (f->name != NULL && strcmp(f->name, "__base") == 0) stop += t->cls->base_data_size;
        else stop += f->type->size;
        if (stop > end) end = stop;
    }
    return end;
}

/* Lays out class ty; members start in the padding of its base, and an empty base takes no space. */
void cx_layout_class(
    cx_parser *p, wasmicc_cx_type *ty, wasmicc_c_field *fields, const wasmicc_cx_type **types, size_t count)
{
    const wasmicc_cx_type *base = ty->cls->base_class;
    wasmicc_c_type *cty = (wasmicc_c_type *)ty->c_type, *shape;
    size_t at = 0u, i;
    uint32_t used;
    if (base == NULL || base->c_type == NULL) {
        wasmicc_cx_type_layout_record(p->arena, ty, fields, types, count);
        return;
    }
    while (strcmp(fields[at].name, "__base") != 0) at++;
    used = ty->cls->base_data_size = cx_data_size(base);
    shape = (wasmicc_c_type *)wasmicc_arena_alloc(p->arena, sizeof(*shape));
    *shape = *base->c_type;
    shape->size = used;
    /* Two objects of one type cannot share an address. */
    if (used == 0u && at == 0u && count > 1u && cx_shares_first(types[1], base)) shape->size = 1u;
    fields[at].type = shape;
    wasmicc_cx_type_layout_record(p->arena, ty, fields, types, count);
    for (i = 0u; i < 2u; ++i) {
        wasmicc_c_field *f = i == 0u ? &fields[at] : (wasmicc_c_field *)&cty->fields[at];
        f->type = base->c_type;
        if (used == 0u) f->offset = 0u;
    }
    if (cty->size == 0u) cty->size = cty->align;
}

/* Finds the unnamed union inside rec that holds member name, or NULL. */
static const wasmicc_cx_type *unnamed_union_with(const wasmicc_cx_type *rec, const char *name)
{
    size_t i;
    for (i = 0u; i < rec->field_count; ++i) {
        const wasmicc_cx_type *ty = rec->field_types[i];
        if (!rec->c_type->fields[i].is_anon || ty == NULL || wasmicc_cx_find_field_type(ty, name) == NULL) continue;
        return ty->kind == WASMICC_CX_UNION ? ty : unnamed_union_with(ty, name);
    }
    return NULL;
}

/* Finds the union that holds data member m of rec: rec itself or an unnamed one inside it; NULL if there is none. */
static const wasmicc_cx_type *union_holding(const wasmicc_cx_type *rec, const wasmicc_cx_member *m)
{
    if (rec->unqual_self != NULL) rec = rec->unqual_self;
    if (rec->kind == WASMICC_CX_UNION) return rec;
    return m->owner_class != NULL && m->name != NULL ? unnamed_union_with(rec, m->name) : NULL;
}

/* Says whether m is a data member that rec makes and destroys itself, which it does not do for members of a union. */
int cx_lives_with(const wasmicc_cx_type *rec, const wasmicc_cx_member *m)
{
    return cx_is_own_field(rec, m) && union_holding(rec, m) == NULL;
}

/* Says whether a member of union u has a default initializer. */
static int union_has_default(const wasmicc_cx_type *u)
{
    size_t i;
    for (i = 0u; i < u->cls->member_count; ++i) {
        if (u->cls->members[i].kind == WASMICC_CXMEM_FIELD && u->cls->members[i].default_init != NULL) return 1;
    }
    return 0;
}

/* Says whether a member of a union in rec has a destructor of its own, so that rec cannot have a generated one. */
static int union_blocks_dtor(const wasmicc_cx_type *rec)
{
    size_t i;
    for (i = 0u; i < rec->cls->member_count; ++i) {
        const wasmicc_cx_member *m = &rec->cls->members[i];
        if (cx_is_own_field(rec, m) && wasmicc_cx_type_has_dtor(m->type) && !cx_lives_with(rec, m)) return 1;
    }
    return 0;
}

void cx_ensure_implicit_dtor(cx_parser *p, wasmicc_cx_type *rec, wasmicc_span sp)
{
    wasmicc_cx_class_info *ci = rec->cls;
    size_t i;
    int need = 0;
    int base_virt = 0;
    (void)sp;
    if (ci == NULL || ci->has_user_dtor || ci->dtor_sym != NULL) return;
    if (union_blocks_dtor(rec)) {
        wasmicc_cx_member *cm = cx_add_class_member(p, ci);
        cm->kind = WASMICC_CXMEM_DTOR;
        cm->access = WASMICC_CXACC_PUBLIC;
        cm->name = rec->tag != NULL ? rec->tag : "~";
        cm->type = wasmicc_cx_type_func(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), NULL, 0u, 0);
        cm->is_deleted = 1;
        return;
    }
    if (ci->base_class != NULL && ci->base_class->cls != NULL && ci->base_class->cls->dtor_sym != NULL) {
        need = 1;
        base_virt = ci->base_class->cls->dtor_sym->is_virtual;
    }
    if (!need) {
        for (i = 0u; i < ci->member_count; ++i) {
            if (cx_lives_with(rec, &ci->members[i]) && wasmicc_cx_type_has_dtor(ci->members[i].type)) {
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
            wasmicc_cx_member *m = &ci->members[i];
            if (m->kind == WASMICC_CXMEM_DTOR && m->is_defaulted && m->body_end == m->body_start) {
                if (union_blocks_dtor(rec)) {
                    m->is_deleted = 1;
                    ci->dtor_sym = NULL;
                    return;
                }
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
        if (cx_lives_with(rec, fm) && wasmicc_cx_type_has_dtor(fm->type)) {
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

/* Says whether data members a and b of rec share a union without being parts of one member of it. */
static int share_union(const wasmicc_cx_type *rec, const char *a, const char *b)
{
    const wasmicc_cx_type *u = rec->kind == WASMICC_CX_UNION ? rec : unnamed_union_with(rec, a);
    size_t i;
    if (u == NULL || wasmicc_cx_find_field_type(u, b) == NULL) return 0;
    for (i = 0u; i < u->field_count; ++i) {
        const wasmicc_cx_type *part = u->field_types[i];
        if (!u->c_type->fields[i].is_anon || part == NULL || wasmicc_cx_find_field_type(part, a) == NULL) continue;
        return wasmicc_cx_find_field_type(part, b) == NULL || share_union(part, a, b);
    }
    return 1;
}

/* Reports a constructor initialiser for something that an earlier one has given a value. */
static void check_mem_init(cx_parser *p, const wasmicc_cx_type *rec, const cx_mem_init_entry *entries, size_t cnt)
{
    const cx_mem_init_entry *e = &entries[cnt];
    size_t i;
    for (i = 0u; i < cnt; ++i) {
        const char *old = entries[i].name;
        if (e->name == NULL ? old == NULL : old != NULL && strcmp(old, e->name) == 0) {
            cx_error_with(p, e->span, "'%1' already has a value here", "remove one of them",
                          e->name != NULL ? e->name : cx_class_short_name(rec->cls->base_class), NULL, NULL);
            return;
        }
        if (e->name != NULL && old != NULL && share_union(rec, old, e->name)) {
            cx_error_with(p, e->span, "'%1' and '%2' share a union, so only one can have a value", NULL, old, e->name, NULL);
            return;
        }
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
    if (t->kind == WASMICC_TOK_IDENT) {
        const char *near = cx_find_similar_member(rec, t->text, 0);
        if (!cx_is_broken_member(rec, t->text)) cx_error_with(p, sp, "'%1' has no member or base class named '%2'", near != NULL ? "did you mean '%3'?" : NULL,
                      cx_type_text(p, rec), t->text, near);
    } else {
        cx_error_always(p, sp, "expected the name of a member or base class", NULL);
    }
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
        e.pos = p->pos;
        e.braced = cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE);
        if (e.braced) {
            size_t from, to;
            cx_skip_braced_range(p, &from, &to);
        } else if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
            cx_skip_balanced_parens(p);
        } else {
            cx_error_always(p, cx_peek(p)->span, "expected '(' or '{' after this member", NULL);
            break;
        }
        if (cnt == cap) {
            size_t nc = cap == 0u ? 8u : cap * 2u;
            cx_mem_init_entry *ne = (cx_mem_init_entry *)wasmicc_arena_alloc(p->arena, nc * sizeof(cx_mem_init_entry));
            if (cnt > 0u) memcpy(ne, entries, cnt * sizeof(cx_mem_init_entry));
            entries = ne;
            cap = nc;
        }
        entries[cnt] = e;
        if (!*out_delegating) check_mem_init(p, rec, entries, cnt);
        cnt++;
        if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
    }
    p->pos = saved;
    *out_cnt = cnt;
    if (*out_delegating && cnt > 1u) {
        cx_error_always(p, entries[1].span, "a constructor that calls another one cannot initialize members too", NULL);
    }
    return entries;
}

/* Initialises obj as entry e says, or by default without one, and ends that full expression. */
static void emit_mem_init(
    cx_parser *p, const cx_stmt_list *out, wasmicc_cx_expr *obj, const cx_mem_init_entry *e,
    wasmicc_cx_expr *default_init, wasmicc_cx_sym *this_sym, wasmicc_span sp)
{
    size_t mark = p->full_temp_count, start = *out->cnt, saved = p->pos, acnt = 0u;
    wasmicc_cx_expr **args = NULL;
    if (e != NULL) {
        p->pos = e->pos + 1u;
        p->pending_gt = 0;
        cx_parse_arg_list(p, e->braced ? WASMICC_CPPPUNCT_RBRACE : WASMICC_CPPPUNCT_RPAREN, &args, &acnt);
        p->pos = saved;
        cx_init_object(p, out, obj, args, acnt, e->braced ? CXINIT_LIST : CXINIT_DIRECT, sp);
    } else if (default_init != NULL) {
        cx_init_member_default(p, out, obj, default_init, this_sym, sp);
    } else {
        cx_init_object(p, out, obj, NULL, 0u, CXINIT_DEFAULT, sp);
    }
    cx_finish_temps(p, mark, out, start, sp);
}

static wasmicc_cx_expr *object_at(cx_parser *p, wasmicc_cx_expr *ptr, const wasmicc_cx_type *ty, wasmicc_span sp)
{
    wasmicc_cx_expr *obj = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
    obj->as.unary.op = WASMICC_CUNOP_DEREF;
    obj->as.unary.operand = ptr;
    obj->type = ty;
    return obj;
}

/* Says whether nothing initialises member m of rec, which the constructor does not name. */
static int stays_unset(
    const wasmicc_cx_type *rec, const wasmicc_cx_member *m, const cx_mem_init_entry *entries, size_t ecnt)
{
    const wasmicc_cx_type *u;
    size_t i;
    if (!cx_is_own_field(rec, m)) return 1;
    u = union_holding(rec, m);
    if (u == NULL) return m->default_init == NULL && !cx_has_default_init(m->type);
    for (i = 0u; i < ecnt; ++i) { /* only one member of a union is initialised */
        if (entries[i].name != NULL && wasmicc_cx_find_field_type(u, entries[i].name) != NULL) return 1;
    }
    return m->default_init == NULL;
}

/* Emits what runs before a constructor's body: base, vtable pointer and members; base_call replaces the base's. */
void cx_emit_ctor_prologue(
    cx_parser *p, wasmicc_cx_type *rec, wasmicc_cx_sym *this_sym,
    size_t init_start, size_t init_end, wasmicc_cx_expr *base_call,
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
        if (ecnt > 0u) {
            emit_mem_init(p, &out, object_at(p, cx_ident_of(p, this_sym, sp), rec, sp), &entries[0], NULL, this_sym,
                          entries[0].span);
        }
        return;
    }

    if (base_call != NULL) {
        cx_append_expr(p, &out, base_call, sp);
    } else if (ci->base_class != NULL && ci->base_class->cls != NULL) {
        const cx_mem_init_entry *e = NULL;
        wasmicc_cx_expr *bptr;
        for (j = 0u; j < ecnt; ++j) {
            if (entries[j].name == NULL) e = &entries[j];
        }
        bptr = cx_adjust_ptr_offset(p, cx_ident_of(p, this_sym, sp), wasmicc_cx_type_ptr(p->arena, ci->base_class),
                                    (int32_t)ci->base_offset, sp);
        emit_mem_init(p, &out, object_at(p, bptr, ci->base_class, sp), e, NULL, this_sym, e != NULL ? e->span : sp);
    }

    if (ci->has_vtable && ci->vtable_sym != NULL) {
        wasmicc_cx_expr *vstore = cx_emit_vptr_store_expr(p, cx_ident_of(p, this_sym, sp), rec, sp);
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
        if (mi == NULL && fm->default_init == NULL && cx_lives_with(rec, fm) && cx_needs_value(fm->type)) {
            cx_error_with(p, sp, wasmicc_cx_type_is_ref(fm->type) ? "this constructor leaves the reference '%1' without a value"
                                                                 : "this constructor leaves the constant '%1' without a value",
                          "write ': %1(...)' after the parameters", fm->name, NULL, NULL);
            continue;
        }
        if (mi == NULL && stays_unset(rec, fm, entries, ecnt)) continue;
        msp = mi != NULL ? mi->span : sp;
        mem = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, msp);
        mem->as.member.base = cx_ident_of(p, this_sym, msp);
        mem->as.member.field_name = fm->name;
        mem->as.member.field = wasmicc_c_type_find_field(rec->c_type, fm->name);
        mem->as.member.is_arrow = 1;
        mem->type = fm->type;
        emit_mem_init(p, &out, mem, mi, fm->default_init, this_sym, msp);
    }
}

/* Says whether the template member m gives a constructor that can be called without arguments. */
static int tmpl_ctor_takes_none(cx_parser *p, const wasmicc_cx_member *m)
{
    cx_template_def *td = m->kind == WASMICC_CXMEM_TEMPLATE ? (cx_template_def *)m->tmpl_def : NULL;
    wasmicc_cx_targ_desc *ded = NULL;
    size_t cnt = 0u;
    return td != NULL && td->is_ctor && cx_deduce_func_template(p, td, NULL, 0u, NULL, 0u, &ded, &cnt, NULL, td->span);
}

/* Says whether an object of type t cannot be made without arguments. */
int cx_lacks_default_ctor(cx_parser *p, const wasmicc_cx_type *t)
{
    const wasmicc_cx_class_info *ci;
    size_t i;
    int known;
    while (t != NULL && t->kind == WASMICC_CX_ARRAY) t = t->elem;
    if (t != NULL && t->unqual_self != NULL) t = t->unqual_self;
    if (!cx_type_is_record(t) || t->cls == NULL) return 0;
    if (cx_known_fact(t, CXFACT_NO_DEFAULT, &known)) return known;
    ci = t->cls;
    if (!ci->has_user_ctor && ci->def_ctor_sym != NULL) return 0;
    for (i = 0u; i < ci->member_count; ++i) {
        const wasmicc_cx_member *m = &ci->members[i];
        if (m->kind != WASMICC_CXMEM_CTOR || m->type == NULL) continue;
        if (m->type->param_count == 0u ||
            (m->sym != NULL && m->sym->default_args != NULL && m->sym->default_args[0] != NULL)) {
            return m->is_deleted;
        }
    }
    for (i = 0u; i < ci->member_count; ++i) if (tmpl_ctor_takes_none(p, &ci->members[i])) return 0;
    return ci->has_user_ctor || cx_keep_fact(t, CXFACT_NO_DEFAULT, cx_parts_lack_default_ctor(p, t));
}

/* Says whether a base or member of t cannot be made without arguments. */
int cx_parts_lack_default_ctor(cx_parser *p, const wasmicc_cx_type *t)
{
    const wasmicc_cx_class_info *ci = t->cls;
    size_t i;
    if (ci->base_class != NULL && cx_lacks_default_ctor(p, ci->base_class)) return 1;
    for (i = 0u; i < ci->member_count; ++i) {
        const wasmicc_cx_member *m = &ci->members[i];
        const wasmicc_cx_type *u;
        if (!cx_is_own_field(t, m) || m->default_init != NULL) continue;
        u = union_holding(t, m);
        if (u == NULL ? cx_lacks_default_ctor(p, m->type) || cx_needs_value(m->type)
                      : !union_has_default(u) && (cx_lacks_default_ctor(p, m->type) || !cx_default_is_trivial(m->type))) {
            return 1;
        }
    }
    return 0;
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
    if (cx_parts_lack_default_ctor(p, rec)) {
        if (def_user_ctor != NULL) def_user_ctor->is_deleted = 1;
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
            if (!stays_unset(rec, fm, NULL, 0u)) {
                need = 1;
                break;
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
        cx_emit_ctor_prologue(p, rec, this_sym, 0u, 0u, NULL, &stmts, &cnt, &cap, sp);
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
        csym->constexpr_decl = d; /* a generated function is constexpr when its parts are */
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

static int class_needs_ctor(const wasmicc_cx_type *ty, int is_move);

/* Looks up a fact about a finished class. */
int cx_known_fact(const wasmicc_cx_type *ty, int fact, int *out)
{
    const uint64_t bits = ty->cls != NULL ? ty->cls->facts >> (2 * fact) : 0u;
    *out = (int)(bits >> 1 & 1u);
    return (int)(bits & 1u);
}

/* Remembers a fact about a class once that cannot change any more, and returns it. */
int cx_keep_fact(const wasmicc_cx_type *ty, int fact, int value)
{
    if (ty->cls != NULL && ty->cls->is_finished) ty->cls->facts |= (uint64_t)(value ? 3u : 1u) << (2 * fact);
    return value;
}

int cx_type_needs_copy_move_ctor(const wasmicc_cx_type *ty, int is_move)
{
    const int fact = is_move ? CXFACT_MOVES : CXFACT_COPIES;
    int known;
    if (ty == NULL) return 0;
    if (ty->unqual_self != NULL) ty = ty->unqual_self;
    if (ty->kind == WASMICC_CX_ARRAY) return cx_type_needs_copy_move_ctor(ty->elem, is_move);
    if ((ty->kind != WASMICC_CX_STRUCT && ty->kind != WASMICC_CX_UNION) || ty->cls == NULL) return 0;
    if (cx_known_fact(ty, fact, &known)) return known;
    return cx_keep_fact(ty, fact, class_needs_ctor(ty, is_move));
}

static int class_needs_ctor(const wasmicc_cx_type *ty, int is_move)
{
    size_t i;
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
        if (cx_is_own_field(ty, m) && cx_type_needs_copy_move_ctor(m->type, is_move)) {
            return 1;
        }
    }
    return 0;
}

/* Says whether copying, moving or destroying an object of type ty runs code. */
int cx_type_is_nontrivial(const wasmicc_cx_type *ty)
{
    return cx_type_needs_copy_move_ctor(ty, 0) || cx_type_needs_copy_move_ctor(ty, 1) ||
        wasmicc_cx_type_has_dtor(ty);
}

/* Says whether a class has an operator= of its own, which its generated copy assignment then competes with. */
static int has_own_assign(const wasmicc_cx_class_info *ci)
{
    size_t i;
    for (i = 0u; i < ci->member_count; ++i) {
        const wasmicc_cx_member *m = &ci->members[i];
        if ((m->kind == WASMICC_CXMEM_TEMPLATE || m->kind == WASMICC_CXMEM_METHOD) && m->name != NULL &&
            strcmp(m->name, "operator=") == 0) return 1;
    }
    return 0;
}

static int class_needs_assign(const wasmicc_cx_type *ty, int is_move);

static int type_needs_copy_move_assign(const wasmicc_cx_type *ty, int is_move)
{
    const int fact = is_move ? CXFACT_MOVE_ASSIGNS : CXFACT_COPY_ASSIGNS;
    int known;
    if (ty == NULL) return 0;
    if (ty->unqual_self != NULL) ty = ty->unqual_self;
    if (ty->kind == WASMICC_CX_ARRAY) return type_needs_copy_move_assign(ty->elem, is_move);
    if ((ty->kind != WASMICC_CX_STRUCT && ty->kind != WASMICC_CX_UNION) || ty->cls == NULL) return 0;
    if (cx_known_fact(ty, fact, &known)) return known;
    return cx_keep_fact(ty, fact, class_needs_assign(ty, is_move));
}

static int class_needs_assign(const wasmicc_cx_type *ty, int is_move)
{
    size_t i;
    if (is_move) {
        if (ty->cls->has_user_move_assign || ty->cls->move_assign_sym != NULL ||
            ty->cls->has_user_copy_assign || ty->cls->copy_assign_sym != NULL) return 1;
    } else {
        if (ty->cls->has_user_copy_assign || ty->cls->copy_assign_sym != NULL) return 1;
    }
    if (ty->cls->base_class != NULL && type_needs_copy_move_assign(ty->cls->base_class, is_move)) return 1;
    for (i = 0u; i < ty->cls->member_count; ++i) {
        const wasmicc_cx_member *m = &ty->cls->members[i];
        if (cx_is_own_field(ty, m) && type_needs_copy_move_assign(m->type, is_move)) {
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

/* Gives field k of obj, an object of class rec; a reference member stands for what it refers to if through_ref. */
static wasmicc_cx_expr *field_of(
    cx_parser *p, const wasmicc_cx_type *rec, size_t k, wasmicc_cx_expr *obj, int through_ref, wasmicc_span sp)
{
    const wasmicc_c_field *f = &rec->c_type->fields[k];
    const wasmicc_cx_type *ty = rec->field_types[k];
    wasmicc_cx_expr *m;
    if (f->name == NULL) { /* an unnamed struct or union */
        const wasmicc_cx_type *at = wasmicc_cx_type_ptr(p->arena, ty);
        m = object_at(p, cx_adjust_ptr_offset(p, cx_make_addr_of(p, obj, sp), at, (int32_t)f->offset, sp), ty, sp);
        if (obj->type->is_const) m->type = cx_const_object(p, ty);
        return m;
    }
    m = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
    m->as.member.base = obj;
    m->as.member.field_name = f->name;
    m->as.member.field = f;
    m->as.member.decl_type = ty;
    m->type = cx_member_type(p, obj->type, rec, f->name, ty);
    return through_ref && wasmicc_cx_type_is_ref(ty) ? object_at(p, m, ty->pointee, sp) : m;
}

/* Appends "dst = src" for one part of a class, using its operator= if it has one. */
static void assign_part(
    cx_parser *p, const cx_stmt_list *out, wasmicc_cx_expr *dst, wasmicc_cx_expr *src, int is_move, wasmicc_span sp)
{
    wasmicc_cx_expr *res = NULL;
    if (!type_needs_copy_move_assign(dst->type, is_move)) {
        if (dst->type->kind == WASMICC_CX_ARRAY) cx_copy_block(p, out, dst, src, sp);
        else cx_append_expr(p, out, cx_assign_expr(p, dst, src, sp), sp);
        return;
    }
    if (dst->type->kind == WASMICC_CX_ARRAY) {
        const wasmicc_cx_type *ul = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
        wasmicc_cx_sym *at = cx_new_local(p, "_ai", ul);
        cx_stmt_list body;
        size_t cap = 0u;
        cx_append_loop(p, out, at, 0u, cx_int_lit(p, (int64_t)dst->type->array_len, ul, sp), &body, &cap, sp);
        assign_part(p, &body, cx_element_of(p, dst, cx_ident_of(p, at, sp), sp),
                    cx_element_of(p, src, cx_ident_of(p, at, sp), sp), is_move, sp);
        return;
    }
    {
        size_t mark = p->full_temp_count, start = *out->cnt;
        wasmicc_cx_expr *args[2];
        args[0] = dst;
        args[1] = is_move ? cx_make_xvalue_wrap(p, src, sp) : src;
        res = cx_try_overloaded_op(p, "operator=", args, 2u, sp);
        cx_append_expr(p, out, res != NULL ? res : cx_assign_expr(p, dst, src, sp), sp);
        cx_finish_temps(p, mark, out, start, sp);
    }
}

/* Appends the statements that make dst, one part of a class, a copy of src or move src into it. */
static void init_part_from(
    cx_parser *p, const cx_stmt_list *out, wasmicc_cx_expr *dst, wasmicc_cx_expr *src, int is_move, wasmicc_span sp)
{
    size_t mark = p->full_temp_count, start = *out->cnt;
    if (cx_type_is_record(dst->type) && !cx_type_needs_copy_move_ctor(dst->type, is_move)) {
        cx_append_expr(p, out, cx_assign_expr(p, dst, src, sp), sp);
        return;
    }
    if (is_move && (cx_type_is_record(dst->type) || dst->type->kind == WASMICC_CX_ARRAY ||
                    dst->type->kind == WASMICC_CX_RREF)) {
        src = cx_make_xvalue_wrap(p, src, sp);
    }
    cx_init_object(p, out, dst, &src, 1u, CXINIT_DIRECT, sp);
    cx_finish_temps(p, mark, out, start, sp);
}

/* Writes the body of a generated copy or move constructor, or operator= if is_init is 0. */
static void emit_special_body(
    cx_parser *p, wasmicc_cx_type *rec, wasmicc_cx_sym *fn, int is_init, int is_move, wasmicc_span sp)
{
    void (*const copy_part)(
        cx_parser *, const cx_stmt_list *, wasmicc_cx_expr *, wasmicc_cx_expr *, int, wasmicc_span) =
        is_init ? init_part_from : assign_part;
    wasmicc_cx_class_info *ci = rec->cls;
    wasmicc_cx_sym *this_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    wasmicc_cx_sym *o_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    wasmicc_cx_stmt *blk = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
    wasmicc_cx_expr *self, *from;
    wasmicc_cx_decl *d;
    size_t cap = 0u, i;
    cx_stmt_list out;
    out.stmts = &blk->as.block.stmts;
    out.cnt = &blk->as.block.count;
    out.cap = &cap;
    this_sym->name = "this";
    this_sym->mangled_name = "this";
    this_sym->type = wasmicc_cx_type_ptr(p->arena, rec);
    this_sym->kind = WASMICC_CXSYM_PARAM;
    o_sym->name = "o";
    o_sym->mangled_name = "o";
    o_sym->type = is_move ? wasmicc_cx_type_rref(p->arena, rec)
                          : wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_qual(p->arena, rec, 1, 0));
    o_sym->kind = WASMICC_CXSYM_PARAM;
    self = object_at(p, cx_ident_of(p, this_sym, sp), rec, sp);
    from = object_at(p, cx_ident_of(p, o_sym, sp), o_sym->type->pointee, sp);

    if (rec->kind == WASMICC_CX_UNION) {
        cx_append_expr(p, &out, cx_assign_expr(p, self, from, sp), sp);
    } else {
        for (i = 0u; i < rec->field_count; ++i) { /* the C type also lists the members of unnamed ones */
            const wasmicc_c_field *f = &rec->c_type->fields[i];
            const wasmicc_cx_type *ty = rec->field_types[i];
            if ((f->name == NULL && !f->is_anon) || ty == NULL || (f->name != NULL && strcmp(f->name, "__vptr") == 0) ||
                (!is_init && wasmicc_cx_type_is_ref(ty))) {
                continue;
            }
            copy_part(p, &out, field_of(p, rec, i, self, 0, sp), field_of(p, rec, i, from, 1, sp), is_move, sp);
        }
        if (is_init && ci->has_vtable && ci->vtable_sym != NULL) {
            wasmicc_cx_expr *vstore = cx_emit_vptr_store_expr(p, cx_ident_of(p, this_sym, sp), rec, sp);
            if (vstore != NULL) cx_append_expr(p, &out, vstore, sp);
        }
    }
    if (!is_init) {
        wasmicc_cx_stmt *ret = cx_alloc_stmt(p, WASMICC_CXSTMT_RETURN, sp);
        ret->as.ret_stmt.expr = cx_ident_of(p, this_sym, sp);
        cx_append_stmt(p, out.stmts, out.cnt, out.cap, ret);
    }

    d = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
    d->kind = WASMICC_CXDECL_FUNC;
    d->sym = fn;
    d->span = sp;
    d->param_count = 2u;
    d->params = (wasmicc_cx_sym **)wasmicc_arena_alloc(p->arena, 2u * sizeof(wasmicc_cx_sym *));
    d->params[0] = this_sym;
    d->params[1] = o_sym;
    d->body = blk;
    fn->constexpr_decl = d; /* a generated function is constexpr when its parts are */
    if (p->cur_tu != NULL && p->cur_tu_cap != NULL) cx_append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
}

/* ---------- Inherited constructors ---------- */

/* Gives the constructor of rec that passes its arguments on to from, a constructor of the base class. */
wasmicc_cx_member *cx_inherited_ctor(
    cx_parser *p, const wasmicc_cx_type *rec, const wasmicc_cx_member *from, wasmicc_span sp)
{
    wasmicc_cx_class_info *ci = rec->cls;
    const wasmicc_cx_type *fty = from->type;
    const char *name = cx_class_short_name(rec), *own;
    const wasmicc_cx_type **ptys;
    wasmicc_cx_member *m;
    wasmicc_cx_sym *sym;
    cx_fn_body *b;
    char *mangled;
    size_t len;
    for (b = (cx_fn_body *)ci->inherited_ctors; b != NULL; b = b->next_inherited) {
        if (b->inherited == from->sym) return b->member;
    }
    b = cx_new_fn_body(p);
    m = (wasmicc_cx_member *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_member));
    sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    ptys = (const wasmicc_cx_type **)wasmicc_arena_alloc(p->arena, (fty->param_count + 1u) * sizeof(*ptys));
    ptys[0] = wasmicc_cx_type_ptr(p->arena, rec);
    if (fty->param_count > 0u) memcpy(ptys + 1, fty->params, fty->param_count * sizeof(*ptys));

    own = wasmicc_cx_mangle_method(p->arena, ci->ns_parts, ci->ns_count, 0, 1, name, fty);
    len = strlen(own);
    mangled = (char *)wasmicc_arena_alloc(p->arena, len + strlen(from->sym->mangled_name) + 2u);
    memcpy(mangled, own, len);
    mangled[len] = '_';
    memcpy(mangled + len + 1u, from->sym->mangled_name, strlen(from->sym->mangled_name) + 1u);

    sym->name = name;
    sym->mangled_name = mangled;
    sym->type = wasmicc_cx_type_func(
        p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), ptys, fty->param_count + 1u, fty->is_variadic);
    sym->kind = WASMICC_CXSYM_FUNC;
    sym->span = sp;
    sym->vslot = -1;
    sym->is_inline = 1;
    sym->is_constexpr = from->sym->is_constexpr;
    sym->is_deleted = from->is_deleted;
    sym->default_args = from->sym->default_args;
    sym->default_arg_count = from->sym->default_arg_count;
    sym->fn_body = b;

    m->kind = WASMICC_CXMEM_CTOR;
    m->access = from->access;
    m->name = name;
    m->type = fty;
    m->sym = sym;
    m->is_explicit = from->is_explicit;
    m->is_deleted = from->is_deleted;
    m->is_inherited = 1;
    m->vslot = -1;

    b->sym = sym;
    b->rec = (wasmicc_cx_type *)rec;
    b->member = m;
    b->scope = (cx_scope *)ci->scope;
    b->ns = (cx_namespace *)ci->def_ns;
    b->has_body = 1;
    b->inherited = from->sym;
    b->span = sp;
    b->next_inherited = (cx_fn_body *)ci->inherited_ctors;
    ci->inherited_ctors = b;
    return m;
}

/* The same for from, made from constructor template td; the classes between rec and td's own pass it on too. */
wasmicc_cx_member *cx_inherited_from_tmpl(
    cx_parser *p, const wasmicc_cx_type *rec, const wasmicc_cx_member *from, const cx_template_def *td, wasmicc_span sp)
{
    const wasmicc_cx_type *base = rec->cls->base_class;
    size_t i;
    if (base->unqual_self != NULL) base = base->unqual_self;
    for (i = 0u; i < base->cls->member_count; ++i) {
        const wasmicc_cx_member *m = &base->cls->members[i];
        if (m->kind != WASMICC_CXMEM_TEMPLATE || m->tmpl_def != td || !m->is_inherited) continue;
        from = cx_inherited_from_tmpl(p, base, from, td, sp);
        break;
    }
    return cx_inherited_ctor(p, rec, from, sp);
}

/* Writes the body of an inherited constructor: the base gets the parameters as they came, without copies. */
void cx_write_inherited_ctor(cx_parser *p, const cx_fn_body *b)
{
    const wasmicc_cx_type *fty = b->member->type;
    const size_t cnt = fty->param_count + 1u;
    wasmicc_cx_decl *d = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
    wasmicc_cx_expr **args = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, cnt * sizeof(*args));
    wasmicc_cx_stmt *body = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, b->span);
    size_t cap = 0u, k;
    if (fty->is_variadic) {
        cx_error_always(p, b->span, "a constructor with '...' parameters cannot be inherited", NULL);
        return;
    }
    d->kind = WASMICC_CXDECL_FUNC;
    d->sym = b->sym;
    d->span = b->span;
    d->param_count = cnt;
    d->params = (wasmicc_cx_sym **)wasmicc_arena_alloc(p->arena, cnt * sizeof(*d->params));
    for (k = 0u; k < cnt; ++k) {
        wasmicc_cx_sym *s = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        s->name = k == 0u ? "this" : cx_fmt_temp_name(p, "_arg", p->temp_counter++);
        s->mangled_name = s->name;
        s->type = b->sym->type->params[k];
        s->kind = WASMICC_CXSYM_PARAM;
        d->params[k] = s;
        args[k] = cx_ident_of(p, s, b->span);
    }
    args[0] = cx_adjust_ptr_offset(p, args[0], wasmicc_cx_type_ptr(p->arena, b->rec->cls->base_class),
                                   (int32_t)b->rec->cls->base_offset, b->span);
    cx_use_fn(p, b->inherited, b->span);
    cx_emit_ctor_prologue(p, b->rec, d->params[0], 0u, 0u, cx_make_call_expr(p, b->inherited, args, cnt, b->span),
                          &body->as.block.stmts, &body->as.block.count, &cap, b->span);
    d->body = body;
    b->sym->constexpr_decl = d;
    if (p->cur_tu != NULL && p->cur_tu_cap != NULL) cx_append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
}

/* Takes over the constructors of the base class, apart from those that rec declares itself. */
void cx_inherit_ctors(cx_parser *p, wasmicc_cx_type *rec, wasmicc_span sp)
{
    const wasmicc_cx_class_info *from = rec->cls->base_class->cls;
    const size_t own = rec->cls->member_count;
    size_t i, k;
    for (i = 0u; i < from->member_count; ++i) {
        const wasmicc_cx_member *m = &from->members[i];
        if (m->kind == WASMICC_CXMEM_TEMPLATE && m->tmpl_def != NULL && ((cx_template_def *)m->tmpl_def)->is_ctor) {
            wasmicc_cx_member *cm = cx_add_class_member(p, rec->cls);
            *cm = *m;
            cm->is_inherited = 1;
        } else if (m->kind == WASMICC_CXMEM_CTOR && m->sym != NULL && m->type != NULL && m->type->param_count > 0u) {
            for (k = 0u; k < own; ++k) {
                const wasmicc_cx_member *o = &rec->cls->members[k];
                if (o->kind == WASMICC_CXMEM_CTOR && o->type != NULL && same_params(o->type, m->type)) break;
            }
            if (k < own) continue;
            {
                const wasmicc_cx_member *made = cx_inherited_ctor(p, rec, m, sp);
                *cx_add_class_member(p, rec->cls) = *made;
            }
        } else {
            continue;
        }
        rec->cls->has_user_ctor = 1;
    }
}

/* Removes functions named by a using-declaration that the class declares itself. */
void cx_drop_hidden_members(wasmicc_cx_class_info *ci)
{
    size_t i, k, kept = 0u;
    for (i = 0u; i < ci->member_count; ++i) {
        const wasmicc_cx_member *m = &ci->members[i];
        int is_hidden = 0;
        for (k = 0u; m->kind == WASMICC_CXMEM_METHOD && m->owner_class != NULL && k < ci->member_count; ++k) {
            const wasmicc_cx_member *o = &ci->members[k];
            if (o->kind == WASMICC_CXMEM_METHOD && o->owner_class == NULL && strcmp(o->name, m->name) == 0 &&
                o->is_const_method == m->is_const_method && o->ref_qual == m->ref_qual &&
                same_params(o->type, m->type) &&
                (!m->is_conversion || cx_type_equal_strict(o->type->ret, m->type->ret))) {
                is_hidden = 1;
            }
        }
        if (is_hidden) ci->members[i].name = NULL;
    }
    for (i = 0u; i < ci->member_count; ++i) {
        if (ci->members[i].kind == WASMICC_CXMEM_METHOD && ci->members[i].name == NULL) continue;
        if (kept != i) ci->members[kept] = ci->members[i];
        kept++;
    }
    ci->member_count = kept;
}

/* Keeps the body of a generated copy or move function until the function is used. */
static void defer_special_body(
    cx_parser *p, wasmicc_cx_type *rec, wasmicc_cx_sym *fn, int is_init, int is_move, wasmicc_span sp)
{
    cx_fn_body *b = cx_new_fn_body(p);
    b->sym = fn;
    b->rec = rec;
    b->scope = p->scope;
    b->ns = p->cur_ns;
    b->has_body = 1;
    b->is_copy = 1;
    b->is_init = is_init;
    b->is_move = is_move;
    b->span = sp;
    fn->fn_body = b;
}

/* Gives rec, whose objects are copied as plain data, an operator= that the program can call by that name. */
void cx_need_named_assign(cx_parser *p, const wasmicc_cx_type *rec, const char *name, wasmicc_span sp)
{
    const wasmicc_cx_type *ptys[2], *ret;
    wasmicc_cx_type *own;
    wasmicc_cx_class_info *ci;
    wasmicc_cx_member *cm;
    wasmicc_cx_sym *fn;
    if (name == NULL || strcmp(name, "operator=") != 0 || !cx_type_is_record(rec)) return;
    own = (wasmicc_cx_type *)(rec->unqual_self != NULL ? rec->unqual_self : rec);
    ci = own->cls;
    if (ci == NULL || cx_find_class_member(own, name, -1) != NULL) return;
    ret = wasmicc_cx_type_lref(p->arena, own);
    ptys[0] = wasmicc_cx_type_ptr(p->arena, own);
    ptys[1] = wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_qual(p->arena, own, 1, 0));
    cm = cx_add_class_member(p, ci);
    if (cm == NULL) return;
    fn = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    cm->kind = WASMICC_CXMEM_METHOD;
    cm->access = WASMICC_CXACC_PUBLIC;
    cm->name = name;
    cm->type = wasmicc_cx_type_func(p->arena, ret, &ptys[1], 1u, 0);
    cm->sym = fn;
    cm->is_defaulted = 1;
    fn->name = name;
    fn->mangled_name = wasmicc_cx_mangle_method(p->arena, ci->ns_parts, ci->ns_count, 0, 0, name, cm->type);
    fn->type = wasmicc_cx_type_func(p->arena, ret, ptys, 2u, 0);
    fn->kind = WASMICC_CXSYM_FUNC;
    fn->is_inline = 1;
    fn->is_member_func = 1;
    defer_special_body(p, own, fn, 0, 0, sp);
    ((cx_fn_body *)fn->fn_body)->scope = (cx_scope *)ci->scope;
    ((cx_fn_body *)fn->fn_body)->ns = (cx_namespace *)ci->def_ns;
}

/* Writes the body that defer_special_body kept. */
void cx_write_special_body(cx_parser *p, const cx_fn_body *b)
{
    emit_special_body(p, b->rec, b->sym, b->is_init, b->is_move, b->span);
}

/* Finds the constructor or operator= that takes rec by the wanted kind of reference, or NULL. */
const wasmicc_cx_member *cx_find_special(const wasmicc_cx_type *rec, cx_special_op op, int by_rref)
{
    int is_init = op == CXOP_COPY_INIT || op == CXOP_MOVE_INIT;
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
static int part_allows(const wasmicc_cx_type *ty, cx_special_op op)
{
    int is_init = op == CXOP_COPY_INIT || op == CXOP_MOVE_INIT;
    int is_move = op == CXOP_MOVE_INIT || op == CXOP_MOVE_ASSIGN;
    const wasmicc_cx_member *m = NULL;
    if (ty == NULL) return 1;
    if (ty->kind == WASMICC_CX_ARRAY) return part_allows(ty->elem, op);
    if (wasmicc_cx_type_is_ref(ty)) return is_init && (is_move || ty->kind == WASMICC_CX_LREF);
    if (ty->is_const && !is_init) return 0;
    if (!cx_type_is_record(ty) || ty->cls == NULL) return 1;
    if (is_move && !ty->is_const) m = cx_find_special(ty, op, 1);
    if (m == NULL) m = cx_find_special(ty, op, 0);
    return m == NULL || !m->is_deleted;
}

/* Says whether every base and member of rec allows op; if not, the generated function is deleted. */
static int parts_allow(const wasmicc_cx_type *rec, cx_special_op op)
{
    const wasmicc_cx_class_info *ci = rec->cls;
    size_t i;
    if (ci->base_class != NULL && !part_allows(ci->base_class, op)) return 0;
    for (i = 0u; i < ci->member_count; ++i) {
        const wasmicc_cx_member *m = &ci->members[i];
        if (m->kind == WASMICC_CXMEM_FIELD && !part_allows(m->type, op)) return 0;
        if (cx_is_own_field(rec, m) && !cx_lives_with(rec, m) && !cx_copy_is_trivial(m->type, op)) return 0;
    }
    return 1;
}

/* Marks a member that was declared = default as deleted when rec cannot support it. */
static int delete_if_impossible(const wasmicc_cx_type *rec, wasmicc_cx_member *m, cx_special_op op)
{
    if (parts_allow(rec, op)) return 0;
    m->is_deleted = 1;
    m->sym->is_deleted = 1;
    return 1;
}

/* Writes the body of a copy or move function that was declared = default; a function defined in the class waits. */
static void emit_defaulted_copy(cx_parser *p, wasmicc_cx_type *rec, wasmicc_cx_member *m, int in_class, wasmicc_span sp)
{
    void (*const write_body)(cx_parser *, wasmicc_cx_type *, wasmicc_cx_sym *, int, int, wasmicc_span) =
        in_class && m->sym != NULL && !m->is_virtual && !m->sym->is_virtual ? defer_special_body : emit_special_body;
    const wasmicc_cx_type *p0;
    int is_init = m->kind == WASMICC_CXMEM_CTOR, is_move;
    if (!m->is_defaulted || m->is_deleted || m->body_end > m->body_start || m->sym == NULL) return;
    if (m->type == NULL || m->type->param_count != 1u) return;
    if (!is_init && (m->kind != WASMICC_CXMEM_METHOD || m->is_static || m->name == NULL ||
                     strcmp(m->name, "operator=") != 0)) {
        return;
    }
    p0 = m->type->params[0];
    if (p0 == NULL || (p0->kind != WASMICC_CX_RREF && p0->kind != WASMICC_CX_LREF) ||
        !wasmicc_cx_type_equal_unqual(p0->pointee, rec)) {
        return;
    }
    is_move = p0->kind == WASMICC_CX_RREF;
    if (is_init) {
        if (!delete_if_impossible(rec, m, is_move ? CXOP_MOVE_INIT : CXOP_COPY_INIT)) {
            write_body(p, rec, m->sym, 1, is_move, sp);
        }
    } else if (!delete_if_impossible(rec, m, is_move ? CXOP_MOVE_ASSIGN : CXOP_COPY_ASSIGN)) {
        write_body(p, rec, m->sym, 0, is_move, sp);
    }
}

/* Writes the body of a member that is defined as "= default" outside the class. */
void cx_default_member(cx_parser *p, wasmicc_cx_type *rec, wasmicc_cx_member *m, wasmicc_span sp)
{
    int takes_none = m->type == NULL || m->type->param_count == 0u;
    m->is_defaulted = 1;
    if (m->kind == WASMICC_CXMEM_DTOR) cx_populate_implicit_dtor_body(p, rec, sp);
    else if (m->kind == WASMICC_CXMEM_CTOR && takes_none) cx_ensure_implicit_ctor(p, rec, sp);
    else if (m->kind == WASMICC_CXMEM_CTOR || (m->name != NULL && strcmp(m->name, "operator=") == 0)) {
        emit_defaulted_copy(p, rec, m, 0, sp);
    } else {
        cx_error_at(p, sp, "only special member functions can be defaulted", NULL);
    }
    if (m->is_deleted) cx_error_always(p, sp, "this function cannot be generated for the class", NULL);
    m->is_defaulted = 0; /* it still counts as written by the program */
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

    /* 1. Bodies for user-declared =default copy/move ctors and copy/move assigns */
    for (i = 0u; i < ci->member_count; ++i) emit_defaulted_copy(p, rec, &ci->members[i], 1, sp);

    /* 2. Implicit copy constructor */
    if (!ci->has_user_copy_ctor) {
        const wasmicc_cx_type *pt = wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_qual(p->arena, rec, 1, 0));
        const wasmicc_cx_type *u_fty = wasmicc_cx_type_func(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), &pt, 1u, 0);
        if (ci->has_user_move_ctor || ci->has_user_move_assign || !parts_allow(rec, CXOP_COPY_INIT)) {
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
            defer_special_body(p, rec, csym, 1, 0, sp);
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
        (cx_type_needs_copy_move_ctor(rec, 1) || !parts_allow(rec, CXOP_COPY_INIT)) && parts_allow(rec, CXOP_MOVE_INIT)) {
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
        defer_special_body(p, rec, csym, 1, 1, sp);
        ci->move_ctor_sym = csym;
        cm = cx_add_class_member(p, ci);
        if (cm != NULL) {
            cm->kind = WASMICC_CXMEM_CTOR; cm->access = WASMICC_CXACC_PUBLIC;
            cm->name = cname; cm->type = u_fty; cm->sym = csym; cm->is_defaulted = 1;
        }
    }

    /* 4. Implicit copy assignment */
    if (!ci->has_user_copy_assign && ci->copy_assign_sym == NULL) {
        const wasmicc_cx_type *pt = wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_qual(p->arena, rec, 1, 0));
        const wasmicc_cx_type *u_fty = wasmicc_cx_type_func(p->arena, ret_lref, &pt, 1u, 0);
        if (ci->has_user_move_ctor || ci->has_user_move_assign || !parts_allow(rec, CXOP_COPY_ASSIGN)) {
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
        } else if (type_needs_copy_move_assign(rec, 0) || has_own_assign(ci)) {
            const wasmicc_cx_type *c_ptys[2];
            const wasmicc_cx_type *c_fty;
            wasmicc_cx_sym *msym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
            wasmicc_cx_member *cm;
            c_ptys[0] = this_pt; c_ptys[1] = pt;
            c_fty = wasmicc_cx_type_func(p->arena, ret_lref, c_ptys, 2u, 0);
            msym->name = "operator=";
            msym->mangled_name = wasmicc_cx_mangle_method(p->arena, ci->ns_parts, ci->ns_count, 0, 0, "operator=", u_fty);
            msym->type = c_fty; msym->kind = WASMICC_CXSYM_FUNC; msym->is_inline = 1; msym->is_member_func = 1;
            defer_special_body(p, rec, msym, 0, 0, sp);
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
        (type_needs_copy_move_assign(rec, 1) || has_own_assign(ci) || !parts_allow(rec, CXOP_COPY_ASSIGN)) &&
        parts_allow(rec, CXOP_MOVE_ASSIGN)) {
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
        defer_special_body(p, rec, msym, 0, 1, sp);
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
