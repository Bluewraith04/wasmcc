#include "cpp_elab.h"
#include "c_build.h"
#include "cpp_internal.h"

#include <string.h>

static wasmicc_c_sym_kind cx_sym_kind_to_c(wasmicc_cx_sym_kind k)
{
    switch (k) {
    case WASMICC_CXSYM_LOCAL:      return WASMICC_CSYM_LOCAL;
    case WASMICC_CXSYM_PARAM:      return WASMICC_CSYM_PARAM;
    case WASMICC_CXSYM_GLOBAL:     return WASMICC_CSYM_GLOBAL;
    case WASMICC_CXSYM_FUNC:       return WASMICC_CSYM_FUNC;
    case WASMICC_CXSYM_TYPEDEF:    return WASMICC_CSYM_TYPEDEF;
    case WASMICC_CXSYM_ENUM_CONST: return WASMICC_CSYM_ENUM_CONST;
    default:                       return WASMICC_CSYM_LOCAL;
    }
}

static wasmicc_c_sym *elab_sym(wasmicc_arena *arena, wasmicc_cx_sym *sym)
{
    wasmicc_c_sym *cs;
    const char *cname;
    const wasmicc_c_type *cty;
    if (sym == NULL) return NULL;
    if (sym->c_sym != NULL) return sym->c_sym;

    cname = (sym->kind == WASMICC_CXSYM_FUNC || sym->kind == WASMICC_CXSYM_GLOBAL)
        ? (sym->mangled_name != NULL ? sym->mangled_name : sym->name)
        : sym->name;
    cty = sym->type != NULL && sym->type->c_type != NULL
        ? sym->type->c_type : wasmicc_c_type_prim(WASMICC_CTYPE_INT);

    cs = wasmicc_c_new_sym(arena, cname, cty, cx_sym_kind_to_c(sym->kind), sym->span);
    if (cs == NULL) return NULL;
    cs->is_static = sym->is_static;
    cs->is_extern = sym->is_extern;
    cs->is_weak = (!sym->is_static && sym->is_inline) ? 1 : 0;
    cs->is_constexpr = sym->is_constexpr;
    cs->has_const_int = sym->has_const_int;
    cs->const_int_val = sym->const_int_val;
    cs->enum_val = sym->enum_val;
    sym->c_sym = cs;
    return cs;
}

static wasmicc_c_expr *elab_expr(wasmicc_arena *arena, wasmicc_diag_list *diags, const wasmicc_cx_expr *e);
static wasmicc_c_stmt *elab_stmt(wasmicc_arena *arena, wasmicc_diag_list *diags, const wasmicc_cx_stmt *s);

static void flatten_init_list(
    wasmicc_arena *arena,
    wasmicc_diag_list *diags,
    const wasmicc_cx_expr *e,
    uint32_t base_offset,
    wasmicc_c_init_item **out_items,
    size_t *out_cnt,
    size_t *out_cap
)
{
    size_t i;
    if (e == NULL || e->kind != WASMICC_CXEXPR_INIT_LIST) return;
    for (i = 0u; i < e->as.init_list.item_count; ++i) {
        const wasmicc_cx_init_item *src = &e->as.init_list.items[i];
        uint32_t off = base_offset + src->offset;
        if (src->value != NULL && src->value->kind == WASMICC_CXEXPR_INIT_LIST) {
            flatten_init_list(arena, diags, src->value, off, out_items, out_cnt, out_cap);
        } else {
            if (*out_cnt == *out_cap) {
                size_t nc = *out_cap == 0u ? 16u : *out_cap * 2u;
                wasmicc_c_init_item *ni = (wasmicc_c_init_item *)wasmicc_arena_alloc(
                    arena, nc * sizeof(wasmicc_c_init_item));
                if (*out_cnt > 0u) memcpy(ni, *out_items, *out_cnt * sizeof(wasmicc_c_init_item));
                *out_items = ni;
                *out_cap = nc;
            }
            {
                wasmicc_c_init_item *dst = &(*out_items)[(*out_cnt)++];
                dst->offset = off;
                dst->field = src->field;
                dst->target_type = (src->target_type != NULL && src->target_type->c_type != NULL)
                    ? src->target_type->c_type : wasmicc_c_type_prim(WASMICC_CTYPE_INT);
                dst->value = elab_expr(arena, diags, src->value);
            }
        }
    }
}

static wasmicc_c_expr *elab_expr(wasmicc_arena *arena, wasmicc_diag_list *diags, const wasmicc_cx_expr *e)
{
    const char *err = NULL;
    const wasmicc_c_type *cty;
    wasmicc_c_expr *res = NULL;

    if (e == NULL) return NULL;
    cty = (e->type != NULL && e->type->c_type != NULL)
        ? e->type->c_type : wasmicc_c_type_prim(WASMICC_CTYPE_INT);

    switch (e->kind) {
    case WASMICC_CXEXPR_INT_LIT:
        return wasmicc_c_build_int(arena, e->as.int_lit.val, cty, e->span);
    case WASMICC_CXEXPR_FLOAT_LIT:
        return wasmicc_c_build_float(arena, e->as.float_lit.val, cty, e->span);
    case WASMICC_CXEXPR_STR_LIT:
        return wasmicc_c_build_string(arena, e->as.str_lit.bytes, e->as.str_lit.len, cty, e->span);
    case WASMICC_CXEXPR_IDENT:
        return wasmicc_c_build_ident(arena, elab_sym(arena, e->as.ident.sym), e->span);
    case WASMICC_CXEXPR_UNARY:
        res = wasmicc_c_build_unary(
            arena, e->as.unary.op, elab_expr(arena, diags, e->as.unary.operand), e->span, &err);
        if (err != NULL && diags != NULL) {
            wasmicc_diag_add(diags, WASMICC_DIAG_ERROR, e->span, err, NULL);
        }
        return res;
    case WASMICC_CXEXPR_BINARY:
        return wasmicc_c_build_binary(
            arena, e->as.binary.op,
            elab_expr(arena, diags, e->as.binary.lhs),
            elab_expr(arena, diags, e->as.binary.rhs),
            e->span);
    case WASMICC_CXEXPR_TERNARY:
        return wasmicc_c_build_ternary(
            arena,
            elab_expr(arena, diags, e->as.ternary.cond),
            elab_expr(arena, diags, e->as.ternary.then_expr),
            elab_expr(arena, diags, e->as.ternary.else_expr),
            e->span);
    case WASMICC_CXEXPR_CAST: {
        const wasmicc_c_type *tt = (e->as.cast.target_type != NULL && e->as.cast.target_type->c_type != NULL)
            ? e->as.cast.target_type->c_type : cty;
        wasmicc_c_expr *opnd = elab_expr(arena, diags, e->as.cast.expr);
        if (opnd != NULL && opnd->type != NULL && tt->kind == WASMICC_CTYPE_PTR &&
            ((opnd->type->kind == WASMICC_CTYPE_ARRAY && wasmicc_c_type_equal(opnd->type->elem, tt->pointee)) ||
             opnd->type->kind == WASMICC_CTYPE_FUNC)) {
            return wasmicc_c_decay(arena, opnd);
        }
        return wasmicc_c_build_cast(arena, tt, opnd, e->span);
    }
    case WASMICC_CXEXPR_SIZEOF_TYPE: {
        const wasmicc_c_type *tt = (e->as.sizeof_op.target_type != NULL && e->as.sizeof_op.target_type->c_type != NULL)
            ? e->as.sizeof_op.target_type->c_type : cty;
        return wasmicc_c_build_sizeof_type(arena, tt, e->span);
    }
    case WASMICC_CXEXPR_SIZEOF_EXPR:
        return wasmicc_c_build_sizeof_expr(arena, elab_expr(arena, diags, e->as.sizeof_op.expr), e->span);
    case WASMICC_CXEXPR_CALL: {
        wasmicc_c_expr *callee = elab_expr(arena, diags, e->as.call.callee);
        wasmicc_c_expr **args = NULL;
        size_t i;
        if (e->as.call.arg_count > 0u) {
            args = (wasmicc_c_expr **)wasmicc_arena_alloc(
                arena, e->as.call.arg_count * sizeof(wasmicc_c_expr *));
            for (i = 0u; i < e->as.call.arg_count; ++i) {
                args[i] = elab_expr(arena, diags, e->as.call.args[i]);
            }
        }
        return wasmicc_c_build_call(arena, callee, args, e->as.call.arg_count, e->span);
    }
    case WASMICC_CXEXPR_INDEX:
        res = wasmicc_c_build_index(
            arena,
            elab_expr(arena, diags, e->as.index_op.base),
            elab_expr(arena, diags, e->as.index_op.index),
            e->span, &err);
        if (err != NULL && diags != NULL) {
            wasmicc_diag_add(diags, WASMICC_DIAG_ERROR, e->span, err, NULL);
        }
        return res;
    case WASMICC_CXEXPR_MEMBER:
        res = wasmicc_c_build_member(
            arena,
            elab_expr(arena, diags, e->as.member.base),
            e->as.member.field_name,
            e->as.member.is_arrow,
            e->span, &err);
        if (err != NULL && diags != NULL) {
            wasmicc_diag_add(diags, WASMICC_DIAG_ERROR, e->span, err, NULL);
        }
        return res;
    case WASMICC_CXEXPR_VA_START:
        res = wasmicc_c_new_expr(arena, WASMICC_CEXPR_VA_START, e->span);
        res->type = cty;
        res->as.va_op.ap = elab_expr(arena, diags, e->as.va_op.ap);
        res->as.va_op.arg2 = elab_expr(arena, diags, e->as.va_op.arg2);
        return res;
    case WASMICC_CXEXPR_VA_ARG:
        res = wasmicc_c_new_expr(arena, WASMICC_CEXPR_VA_ARG, e->span);
        res->as.va_op.ap = elab_expr(arena, diags, e->as.va_op.ap);
        res->as.va_op.arg_type = (e->as.va_op.arg_type != NULL && e->as.va_op.arg_type->c_type != NULL)
            ? e->as.va_op.arg_type->c_type : cty;
        res->type = res->as.va_op.arg_type;
        return res;
    case WASMICC_CXEXPR_VA_END:
        res = wasmicc_c_new_expr(arena, WASMICC_CEXPR_VA_END, e->span);
        res->type = cty;
        res->as.va_op.ap = elab_expr(arena, diags, e->as.va_op.ap);
        return res;
    case WASMICC_CXEXPR_VA_COPY:
        res = wasmicc_c_new_expr(arena, WASMICC_CEXPR_VA_COPY, e->span);
        res->type = cty;
        res->as.va_op.ap = elab_expr(arena, diags, e->as.va_op.ap);
        res->as.va_op.arg2 = elab_expr(arena, diags, e->as.va_op.arg2);
        return res;
    case WASMICC_CXEXPR_INIT_LIST: {
        wasmicc_c_init_item *items = NULL;
        size_t cnt = 0u, cap = 0u;
        res = wasmicc_c_new_expr(arena, WASMICC_CEXPR_INIT_LIST, e->span);
        res->type = cty;
        flatten_init_list(arena, diags, e, 0u, &items, &cnt, &cap);
        res->as.init_list.items = items;
        res->as.init_list.item_count = cnt;
        return res;
    }
    case WASMICC_CXEXPR_BUILTIN_TRAP:
        res = wasmicc_c_new_expr(arena, WASMICC_CEXPR_BUILTIN_TRAP, e->span);
        res->type = cty;
        return res;
    case WASMICC_CXEXPR_MAT_TEMP: {
        const wasmicc_c_type *vty = (e->as.mat_temp.val_type != NULL && e->as.mat_temp.val_type->c_type != NULL)
            ? e->as.mat_temp.val_type->c_type : wasmicc_c_type_prim(WASMICC_CTYPE_INT);
        wasmicc_c_sym *tmp = wasmicc_c_new_sym(arena, "_tmp", vty, WASMICC_CSYM_LOCAL, e->span);
        wasmicc_c_stmt **stmts = (wasmicc_c_stmt **)wasmicc_arena_alloc(arena, sizeof(wasmicc_c_stmt *));
        wasmicc_c_expr *addr_e;
        stmts[0] = wasmicc_c_new_stmt(arena, WASMICC_CSTMT_VAR_DECL, e->span);
        stmts[0]->as.var_decl.sym = tmp;
        stmts[0]->as.var_decl.init = elab_expr(arena, diags, e->as.mat_temp.expr);
        addr_e = wasmicc_c_build_unary(
            arena, WASMICC_CUNOP_ADDR, wasmicc_c_build_ident(arena, tmp, e->span), e->span, &err);
        return wasmicc_c_build_stmt_expr(arena, stmts, 1u, addr_e, e->span);
    }
    case WASMICC_CXEXPR_STMT_EXPR: {
        wasmicc_c_stmt **stmts = NULL;
        size_t i;
        if (e->as.stmt_expr.count > 0u) {
            stmts = (wasmicc_c_stmt **)wasmicc_arena_alloc(
                arena, e->as.stmt_expr.count * sizeof(wasmicc_c_stmt *));
            for (i = 0u; i < e->as.stmt_expr.count; ++i) {
                stmts[i] = elab_stmt(arena, diags, e->as.stmt_expr.stmts[i]);
            }
        }
        return wasmicc_c_build_stmt_expr(
            arena, stmts, e->as.stmt_expr.count, elab_expr(arena, diags, e->as.stmt_expr.value), e->span);
    }
    default:
        return wasmicc_c_build_int(arena, 0, cty, e->span);
    }
}

static wasmicc_c_stmt *elab_stmt(wasmicc_arena *arena, wasmicc_diag_list *diags, const wasmicc_cx_stmt *s)
{
    wasmicc_c_stmt *cs;
    size_t i;
    if (s == NULL) return NULL;

    switch (s->kind) {
    case WASMICC_CXSTMT_EMPTY:
        return wasmicc_c_new_stmt(arena, WASMICC_CSTMT_EMPTY, s->span);
    case WASMICC_CXSTMT_EXPR:
        cs = wasmicc_c_new_stmt(arena, WASMICC_CSTMT_EXPR, s->span);
        cs->as.expr_stmt.expr = elab_expr(arena, diags, s->as.expr_stmt.expr);
        return cs;
    case WASMICC_CXSTMT_BLOCK:
        cs = wasmicc_c_new_stmt(arena, WASMICC_CSTMT_BLOCK, s->span);
        cs->as.block.count = s->as.block.count;
        if (s->as.block.count > 0u) {
            cs->as.block.stmts = (wasmicc_c_stmt **)wasmicc_arena_alloc(
                arena, s->as.block.count * sizeof(wasmicc_c_stmt *));
            for (i = 0u; i < s->as.block.count; ++i) {
                cs->as.block.stmts[i] = elab_stmt(arena, diags, s->as.block.stmts[i]);
            }
        }
        return cs;
    case WASMICC_CXSTMT_VAR_DECL:
        cs = wasmicc_c_new_stmt(arena, WASMICC_CSTMT_VAR_DECL, s->span);
        cs->as.var_decl.sym = elab_sym(arena, s->as.var_decl.sym);
        cs->as.var_decl.init = elab_expr(arena, diags, s->as.var_decl.init);
        return cs;
    case WASMICC_CXSTMT_IF: {
        wasmicc_c_stmt *if_s = wasmicc_c_new_stmt(arena, WASMICC_CSTMT_IF, s->span);
        if_s->as.if_stmt.cond = elab_expr(arena, diags, s->as.if_stmt.cond);
        if_s->as.if_stmt.then_branch = elab_stmt(arena, diags, s->as.if_stmt.then_branch);
        if_s->as.if_stmt.else_branch = elab_stmt(arena, diags, s->as.if_stmt.else_branch);
        if (s->as.if_stmt.cond_decl != NULL) {
            wasmicc_c_stmt *blk = wasmicc_c_new_stmt(arena, WASMICC_CSTMT_BLOCK, s->span);
            blk->as.block.stmts = (wasmicc_c_stmt **)wasmicc_arena_alloc(arena, 2u * sizeof(wasmicc_c_stmt *));
            blk->as.block.stmts[0] = elab_stmt(arena, diags, s->as.if_stmt.cond_decl);
            blk->as.block.stmts[1] = if_s;
            blk->as.block.count = 2u;
            return blk;
        }
        return if_s;
    }
    case WASMICC_CXSTMT_WHILE:
        cs = wasmicc_c_new_stmt(arena, WASMICC_CSTMT_WHILE, s->span);
        cs->as.while_stmt.cond = elab_expr(arena, diags, s->as.while_stmt.cond);
        cs->as.while_stmt.body = elab_stmt(arena, diags, s->as.while_stmt.body);
        return cs;
    case WASMICC_CXSTMT_DO_WHILE:
        cs = wasmicc_c_new_stmt(arena, WASMICC_CSTMT_DO_WHILE, s->span);
        cs->as.while_stmt.cond = elab_expr(arena, diags, s->as.while_stmt.cond);
        cs->as.while_stmt.body = elab_stmt(arena, diags, s->as.while_stmt.body);
        return cs;
    case WASMICC_CXSTMT_FOR:
        cs = wasmicc_c_new_stmt(arena, WASMICC_CSTMT_FOR, s->span);
        cs->as.for_stmt.init = elab_stmt(arena, diags, s->as.for_stmt.init);
        cs->as.for_stmt.cond = elab_expr(arena, diags, s->as.for_stmt.cond);
        cs->as.for_stmt.step = elab_expr(arena, diags, s->as.for_stmt.step);
        cs->as.for_stmt.body = elab_stmt(arena, diags, s->as.for_stmt.body);
        return cs;
    case WASMICC_CXSTMT_BREAK:
        return wasmicc_c_new_stmt(arena, WASMICC_CSTMT_BREAK, s->span);
    case WASMICC_CXSTMT_CONTINUE:
        return wasmicc_c_new_stmt(arena, WASMICC_CSTMT_CONTINUE, s->span);
    case WASMICC_CXSTMT_RETURN:
        cs = wasmicc_c_new_stmt(arena, WASMICC_CSTMT_RETURN, s->span);
        cs->as.ret_stmt.expr = elab_expr(arena, diags, s->as.ret_stmt.expr);
        return cs;
    case WASMICC_CXSTMT_SWITCH:
        cs = wasmicc_c_new_stmt(arena, WASMICC_CSTMT_SWITCH, s->span);
        cs->as.switch_stmt.expr = elab_expr(arena, diags, s->as.switch_stmt.expr);
        cs->as.switch_stmt.body = elab_stmt(arena, diags, s->as.switch_stmt.body);
        return cs;
    case WASMICC_CXSTMT_CASE:
        cs = wasmicc_c_new_stmt(arena, WASMICC_CSTMT_CASE, s->span);
        cs->as.case_stmt.val = s->as.case_stmt.val;
        cs->as.case_stmt.is_default = s->as.case_stmt.is_default;
        cs->as.case_stmt.stmt = elab_stmt(arena, diags, s->as.case_stmt.stmt);
        return cs;
    case WASMICC_CXSTMT_LABEL:
        cs = wasmicc_c_new_stmt(arena, WASMICC_CSTMT_LABEL, s->span);
        cs->as.label_stmt.name = s->as.label_stmt.name;
        cs->as.label_stmt.stmt = elab_stmt(arena, diags, s->as.label_stmt.stmt);
        return cs;
    case WASMICC_CXSTMT_GOTO:
        cs = wasmicc_c_new_stmt(arena, WASMICC_CSTMT_GOTO, s->span);
        cs->as.goto_stmt.label = s->as.goto_stmt.label;
        return cs;
    default:
        return wasmicc_c_new_stmt(arena, WASMICC_CSTMT_EMPTY, s->span);
    }
}

int wasmicc_cx_elaborate(
    wasmicc_arena *arena,
    wasmicc_diag_list *diags,
    const wasmicc_cx_tu *cx_tu,
    wasmicc_c_tu *out_c_tu
)
{
    size_t i;
    if (arena == NULL || cx_tu == NULL || out_c_tu == NULL) return 0;

    memset(out_c_tu, 0, sizeof(*out_c_tu));
    out_c_tu->arena = arena;
    out_c_tu->decl_count = cx_tu->decl_count;
    if (cx_tu->decl_count > 0u) {
        out_c_tu->decls = (wasmicc_c_decl **)wasmicc_arena_alloc(
            arena, cx_tu->decl_count * sizeof(wasmicc_c_decl *));
    }

    for (i = 0u; i < cx_tu->decl_count; ++i) {
        const wasmicc_cx_decl *sd = cx_tu->decls[i];
        wasmicc_c_decl *cd = (wasmicc_c_decl *)wasmicc_arena_calloc(arena, 1u, sizeof(wasmicc_c_decl));
        cd->kind = (sd->kind == WASMICC_CXDECL_FUNC) ? WASMICC_CDECL_FUNC : WASMICC_CDECL_GLOBAL_VAR;
        cd->sym = elab_sym(arena, sd->sym);
        cd->span = sd->span;
        cd->export_name = sd->export_name;
        cd->import_module = sd->import_module;
        cd->import_name = sd->import_name;
        cd->is_noreturn = sd->is_noreturn;
        cd->is_init = sd->is_init;
        if (sd->kind == WASMICC_CXDECL_FUNC) {
            size_t k;
            cd->param_count = sd->param_count;
            if (sd->param_count > 0u) {
                cd->params = (wasmicc_c_sym **)wasmicc_arena_alloc(
                    arena, sd->param_count * sizeof(wasmicc_c_sym *));
                for (k = 0u; k < sd->param_count; ++k) {
                    cd->params[k] = elab_sym(arena, sd->params[k]);
                }
            }
            cd->body = elab_stmt(arena, diags, sd->body);
        } else {
            cd->init = elab_expr(arena, diags, sd->init);
        }
        out_c_tu->decls[i] = cd;
    }

    return diags == NULL || wasmicc_diag_error_count(diags) == 0u;
}

/* ---------- Generated calls, destructors at scope exits, temporaries and object initialisation ---------- */

const char *cx_fmt_temp_name(cx_parser *p, const char *prefix, uint32_t id)
{
    size_t plen = strlen(prefix);
    char *buf = (char *)wasmicc_arena_alloc(p->arena, plen + 16u);
    char tmp[16];
    size_t i = 0u, j = 0u;
    if (buf == NULL) return prefix;
    memcpy(buf, prefix, plen);
    if (id == 0u) {
        buf[plen++] = '0';
        buf[plen] = '\0';
        return buf;
    }
    while (id > 0u && i < 15u) {
        tmp[i++] = (char)('0' + (id % 10u));
        id /= 10u;
    }
    for (j = 0u; j < i; ++j) buf[plen + j] = tmp[i - 1u - j];
    buf[plen + i] = '\0';
    return buf;
}

static wasmicc_cx_sym *ensure_rt_func(
    cx_parser *p, wasmicc_cx_sym **slot, const char *name,
    const wasmicc_cx_type *ret, const wasmicc_cx_type **params, size_t pcnt)
{
    wasmicc_cx_sym *sym;
    const wasmicc_cx_type *fty;
    wasmicc_cx_decl *d;
    wasmicc_span sp = {0u, 0u, 0u};
    if (*slot != NULL) return *slot;
    sym = cx_lookup_sym_in(p->global_scope, name);
    if (sym != NULL && sym->kind == WASMICC_CXSYM_FUNC) {
        *slot = sym;
        return sym;
    }
    fty = wasmicc_cx_type_func(p->arena, ret, params, pcnt, 0);
    sym = cx_insert_sym_in(p, p->global_scope, name, fty, WASMICC_CXSYM_FUNC, sp);
    if (sym != NULL) {
        sym->mangled_name = name;
        sym->is_extern = 1;
        sym->is_extern_c = 1;
    }
    if (p->cur_tu != NULL && p->cur_tu_cap != NULL) {
        d = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
        d->kind = WASMICC_CXDECL_FUNC;
        d->sym = sym;
        d->span = sp;
        cx_append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
    }
    *slot = sym;
    return sym;
}

wasmicc_cx_sym *cx_get_rt_alloc(cx_parser *p, int is_arr)
{
    const wasmicc_cx_type *pt = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
    const wasmicc_cx_type *vp = wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID));
    return ensure_rt_func(p, is_arr ? &p->sym_znam : &p->sym_znwm, is_arr ? "_Znam" : "_Znwm", vp, &pt, 1u);
}

wasmicc_cx_sym *cx_get_rt_free(cx_parser *p, int is_arr)
{
    const wasmicc_cx_type *vp = wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID));
    return ensure_rt_func(p, is_arr ? &p->sym_zda : &p->sym_zdl, is_arr ? "_ZdaPv" : "_ZdlPv",
                          wasmicc_cx_type_prim(WASMICC_CX_VOID), &vp, 1u);
}

wasmicc_cx_sym *cx_get_rt_atexit(cx_parser *p)
{
    const wasmicc_cx_type *cb = wasmicc_cx_type_ptr(
        p->arena, wasmicc_cx_type_func(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), NULL, 0u, 0));
    return ensure_rt_func(p, &p->sym_atexit, "atexit", wasmicc_cx_type_prim(WASMICC_CX_INT), &cb, 1u);
}

void cx_add_init_stmt(cx_parser *p, wasmicc_cx_stmt *s)
{
    if (s == NULL) return;
    cx_append_stmt(p, &p->init_stmts, &p->init_stmt_count, &p->init_stmt_cap, s);
}

wasmicc_cx_expr *cx_make_call_expr(
    cx_parser *p, wasmicc_cx_sym *fn, wasmicc_cx_expr **args, size_t acnt, wasmicc_span sp)
{
    wasmicc_cx_expr *callee = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    wasmicc_cx_expr *call = cx_alloc_expr(p, WASMICC_CXEXPR_CALL, sp);
    callee->as.ident.sym = fn;
    callee->type = fn != NULL ? fn->type : wasmicc_cx_type_prim(WASMICC_CX_VOID);
    call->as.call.callee = callee;
    call->as.call.args = args;
    call->as.call.arg_count = acnt;
    call->type = (fn != NULL && fn->type != NULL && fn->type->ret != NULL)
        ? fn->type->ret : wasmicc_cx_type_prim(WASMICC_CX_VOID);
    return call;
}

/* Says whether e changes an object and then stands for that object, as a = b and ++a do. */
static int modifies_and_yields(const wasmicc_cx_expr *e)
{
    return cx_is_lvalue_expr(e) &&
           (e->kind == WASMICC_CXEXPR_BINARY ||
            (e->kind == WASMICC_CXEXPR_UNARY && e->as.unary.op != WASMICC_CUNOP_DEREF));
}

wasmicc_cx_expr *cx_make_addr_of(cx_parser *p, wasmicc_cx_expr *lv, wasmicc_span sp)
{
    wasmicc_cx_expr *a, *id, *obj, *se;
    wasmicc_cx_sym *tmp;
    wasmicc_cx_stmt *vd, *es;
    size_t cap = 0u;
    if (!modifies_and_yields(lv)) {
        a = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
        a->as.unary.op = WASMICC_CUNOP_ADDR;
        a->as.unary.operand = lv;
        a->type = wasmicc_cx_type_ptr(p->arena, lv->type);
        return a;
    }
    /* Take the address first, then change the object through it. */
    obj = lv->kind == WASMICC_CXEXPR_BINARY ? lv->as.binary.lhs : lv->as.unary.operand;
    a = cx_make_addr_of(p, obj, sp);
    tmp = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    tmp->name = cx_fmt_temp_name(p, "_obj", p->temp_counter++);
    tmp->mangled_name = tmp->name;
    tmp->type = a->type;
    tmp->kind = WASMICC_CXSYM_LOCAL;
    vd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
    vd->as.var_decl.sym = tmp;
    vd->as.var_decl.init = a;
    id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    id->as.ident.sym = tmp;
    id->type = tmp->type;
    a = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
    a->as.unary.op = WASMICC_CUNOP_DEREF;
    a->as.unary.operand = id;
    a->type = obj->type;
    obj = cx_alloc_expr(p, lv->kind, sp);
    *obj = *lv;
    if (lv->kind == WASMICC_CXEXPR_BINARY) obj->as.binary.lhs = a;
    else obj->as.unary.operand = a;
    es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
    es->as.expr_stmt.expr = obj;
    se = cx_alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
    cx_append_stmt(p, &se->as.stmt_expr.stmts, &se->as.stmt_expr.count, &cap, vd);
    cx_append_stmt(p, &se->as.stmt_expr.stmts, &se->as.stmt_expr.count, &cap, es);
    se->as.stmt_expr.value = id;
    se->type = tmp->type;
    return se;
}

/* Rewrites a = b and ++a so that the result can be changed again or have members taken. */
wasmicc_cx_expr *cx_as_object(cx_parser *p, wasmicc_cx_expr *e)
{
    wasmicc_cx_expr *d;
    if (!modifies_and_yields(e)) return e;
    d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, e->span);
    d->as.unary.op = WASMICC_CUNOP_DEREF;
    d->as.unary.operand = cx_make_addr_of(p, e, e->span);
    d->type = e->type;
    return d;
}

wasmicc_cx_expr *cx_adjust_ptr_offset(
    cx_parser *p, wasmicc_cx_expr *ptr, const wasmicc_cx_type *target_ptr_ty, int32_t delta, wasmicc_span sp)
{
    if (delta == 0) return cx_make_cast(p, target_ptr_ty, ptr, sp);
    {
        const wasmicc_cx_type *char_pt = wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_CHAR));
        wasmicc_cx_expr *base_c = cx_make_cast(p, char_pt, ptr, sp);
        wasmicc_cx_expr *off_e = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        wasmicc_cx_expr *add_e = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
        off_e->as.int_lit.val = (int64_t)delta;
        off_e->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
        add_e->as.binary.op = WASMICC_CBIN_ADD;
        add_e->as.binary.lhs = base_c;
        add_e->as.binary.rhs = off_e;
        add_e->type = char_pt;
        return cx_make_cast(p, target_ptr_ty, add_e, sp);
    }
}

wasmicc_cx_expr *cx_step_to_owner_expr(
    cx_parser *p, wasmicc_cx_expr *base_expr, int is_arrow, const wasmicc_cx_type *derived_ty,
    const wasmicc_cx_type *target_owner, wasmicc_span sp)
{
    const wasmicc_cx_type *cur = derived_ty;
    wasmicc_cx_expr *res = base_expr;
    int first = 1;
    if (cur != NULL && cur->unqual_self != NULL) cur = cur->unqual_self;
    if (target_owner != NULL && target_owner->unqual_self != NULL) target_owner = target_owner->unqual_self;
    if (is_arrow && cur != NULL && cur->kind == WASMICC_CX_PTR) cur = cur->pointee;
    if (cur != NULL && cur->unqual_self != NULL) cur = cur->unqual_self;
    while (cur != NULL && cur != target_owner &&
           !(cur->c_type != NULL && target_owner != NULL && cur->c_type == target_owner->c_type)) {
        const wasmicc_c_field *bf = wasmicc_c_type_find_field(cur->c_type, "__base");
        const wasmicc_cx_type *bty = (cur->cls != NULL) ? cur->cls->base_class : NULL;
        wasmicc_cx_expr *m = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
        if (bf == NULL || bty == NULL) break;
        m->as.member.base = res;
        m->as.member.field_name = "__base";
        m->as.member.field = bf;
        m->as.member.is_arrow = first ? is_arrow : 0;
        m->type = bty;
        res = m;
        first = 0;
        cur = bty->unqual_self != NULL ? bty->unqual_self : bty;
    }
    return res;
}

wasmicc_cx_stmt *cx_emit_dtor_call_stmt(
    cx_parser *p, wasmicc_cx_expr *addr_expr, const wasmicc_cx_type *ty, wasmicc_span sp)
{
    if (ty == NULL || !wasmicc_cx_type_has_dtor(ty)) return NULL;
    if ((ty->kind == WASMICC_CX_STRUCT || ty->kind == WASMICC_CX_UNION) &&
        ty->cls != NULL && ty->cls->dtor_sym != NULL) {
        wasmicc_cx_expr **args = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_expr *));
        wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
        args[0] = addr_expr;
        es->as.expr_stmt.expr = cx_make_call_expr(p, ty->cls->dtor_sym, args, 1u, sp);
        return es;
    }
    if (ty->kind == WASMICC_CX_ARRAY && ty->array_len > 0u) {
        const wasmicc_cx_type *el = ty->elem;
        const wasmicc_cx_type *long_ty = wasmicc_cx_type_prim(WASMICC_CX_LONG);
        const wasmicc_cx_type *ep_ty = wasmicc_cx_type_ptr(p->arena, el);
        wasmicc_cx_sym *idx = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        wasmicc_cx_stmt *blk = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
        wasmicc_cx_stmt *for_s = cx_alloc_stmt(p, WASMICC_CXSTMT_FOR, sp);
        wasmicc_cx_stmt *init_vd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
        wasmicc_cx_expr *init_val = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        wasmicc_cx_expr *cond, *zero, *step, *id_e, *base_c, *elem_ptr, *elem_addr;
        idx->name = cx_fmt_temp_name(p, "_di", p->temp_counter++);
        idx->mangled_name = idx->name;
        idx->type = long_ty;
        idx->kind = WASMICC_CXSYM_LOCAL;
        init_val->as.int_lit.val = (int64_t)ty->array_len - 1;
        init_val->type = long_ty;
        init_vd->as.var_decl.sym = idx;
        init_vd->as.var_decl.init = init_val;
        id_e = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        id_e->as.ident.sym = idx;
        id_e->type = long_ty;
        zero = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        zero->as.int_lit.val = 0;
        zero->type = long_ty;
        cond = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
        cond->as.binary.op = WASMICC_CBIN_GE;
        cond->as.binary.lhs = id_e;
        cond->as.binary.rhs = zero;
        cond->type = wasmicc_cx_type_prim(WASMICC_CX_BOOL);
        step = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
        step->as.unary.op = WASMICC_CUNOP_POST_DEC;
        step->as.unary.operand = id_e;
        step->type = long_ty;
        base_c = cx_make_cast(p, ep_ty, addr_expr, sp);
        elem_ptr = cx_alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
        elem_ptr->as.index_op.base = base_c;
        elem_ptr->as.index_op.index = id_e;
        elem_ptr->type = el;
        elem_addr = cx_make_addr_of(p, elem_ptr, sp);
        for_s->as.for_stmt.init = init_vd;
        for_s->as.for_stmt.cond = cond;
        for_s->as.for_stmt.step = step;
        for_s->as.for_stmt.body = cx_emit_dtor_call_stmt(p, elem_addr, el, sp);
        blk->as.block.stmts = (wasmicc_cx_stmt **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_stmt *));
        blk->as.block.stmts[0] = for_s;
        blk->as.block.count = 1u;
        return blk;
    }
    return NULL;
}

void cx_register_scope_dtor(cx_parser *p, wasmicc_cx_sym *sym, const wasmicc_cx_type *ty)
{
    cx_scope *s = p->scope;
    if (s == NULL || sym == NULL || !wasmicc_cx_type_has_dtor(ty)) return;
    if (s->dtor_count == s->dtor_cap) {
        size_t nc = s->dtor_cap == 0u ? 8u : s->dtor_cap * 2u;
        cx_dtor_var *nd = (cx_dtor_var *)wasmicc_arena_alloc(p->arena, nc * sizeof(cx_dtor_var));
        if (nd == NULL) return;
        if (s->dtor_count > 0u) memcpy(nd, s->dtor_vars, s->dtor_count * sizeof(cx_dtor_var));
        s->dtor_vars = nd; s->dtor_cap = nc;
    }
    s->dtor_vars[s->dtor_count].sym = sym;
    s->dtor_vars[s->dtor_count].ty = ty;
    s->dtor_count++;
}

static void emit_dtor_var_list_skip(
    cx_parser *p, const cx_scope *s, const wasmicc_cx_sym *skip_sym,
    wasmicc_cx_stmt ***stmts, size_t *cnt, size_t *cap, wasmicc_span sp)
{
    size_t i;
    if (s == NULL) return;
    for (i = s->dtor_count; i > 0u; --i) {
        const cx_dtor_var *dv = &s->dtor_vars[i - 1u];
        wasmicc_cx_expr *id;
        wasmicc_cx_stmt *ds;
        if (skip_sym != NULL && dv->sym == skip_sym) continue;
        id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        id->as.ident.sym = dv->sym;
        id->type = dv->ty;
        ds = cx_emit_dtor_call_stmt(p, cx_make_addr_of(p, id, sp), dv->ty, sp);
        if (ds != NULL) cx_append_stmt(p, stmts, cnt, cap, ds);
    }
}

void cx_emit_dtor_var_list(
    cx_parser *p, const cx_scope *s, wasmicc_cx_stmt ***stmts, size_t *cnt, size_t *cap, wasmicc_span sp)
{
    emit_dtor_var_list_skip(p, s, NULL, stmts, cnt, cap, sp);
}

int cx_has_active_dtors_to_func(const cx_parser *p)
{
    const cx_scope *s;
    for (s = p->scope; s != NULL; s = s->parent) {
        if (s->dtor_count > 0u) return 1;
        if (s->kind == CXSCOPE_FUNC) break;
    }
    return 0;
}

void cx_emit_unwind_dtors_skip(
    cx_parser *p, int target_mask, const wasmicc_cx_sym *skip_sym,
    wasmicc_cx_stmt ***stmts, size_t *cnt, size_t *cap, wasmicc_span sp)
{
    const cx_scope *s;
    for (s = p->scope; s != NULL; s = s->parent) {
        emit_dtor_var_list_skip(p, s, skip_sym, stmts, cnt, cap, sp);
        if (((int)s->kind & target_mask) != 0 || s->kind == CXSCOPE_FUNC) break;
    }
}

void cx_emit_unwind_dtors(
    cx_parser *p, int target_mask, wasmicc_cx_stmt ***stmts, size_t *cnt, size_t *cap, wasmicc_span sp)
{
    cx_emit_unwind_dtors_skip(p, target_mask, NULL, stmts, cnt, cap, sp);
}

wasmicc_cx_expr *cx_make_ctor_call_with_this(
    cx_parser *p, wasmicc_cx_sym *ctor_sym, const wasmicc_cx_type *ctor_ty,
    wasmicc_cx_expr *this_ptr, wasmicc_cx_expr **args, size_t acnt, wasmicc_span sp)
{
    wasmicc_cx_expr **call_args = (wasmicc_cx_expr **)wasmicc_arena_alloc(
        p->arena, (acnt + 1u) * sizeof(wasmicc_cx_expr *));
    size_t k;
    call_args[0] = this_ptr;
    for (k = 0u; k < acnt; ++k) {
        const wasmicc_cx_type *pt = NULL;
        if (ctor_ty != NULL && k < ctor_ty->param_count) pt = ctor_ty->params[k];
        else if (ctor_ty == NULL && k + 1u < ctor_sym->type->param_count) pt = ctor_sym->type->params[k + 1u];
        call_args[k + 1u] = cx_convert_arg(p, pt, args[k]);
    }
    return cx_make_call_expr(p, ctor_sym, call_args, acnt + 1u, sp);
}

wasmicc_cx_sym *cx_synth_global_dtor_fn(
    cx_parser *p, wasmicc_cx_sym *var_sym, const wasmicc_cx_type *ty, wasmicc_span sp)
{
    const char *dname = cx_fmt_temp_name(p, "__wasmicc_gdtor_", p->temp_counter++);
    const wasmicc_cx_type *vty = wasmicc_cx_type_func(
        p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), NULL, 0u, 0);
    wasmicc_cx_sym *dsym = cx_insert_sym_in(p, p->global_scope, dname, vty, WASMICC_CXSYM_FUNC, sp);
    wasmicc_cx_decl *d = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
    wasmicc_cx_stmt *blk = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
    wasmicc_cx_expr *id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    wasmicc_cx_stmt *call_s;
    dsym->is_static = 1;
    dsym->mangled_name = dname;
    id->as.ident.sym = var_sym;
    id->type = ty;
    call_s = cx_emit_dtor_call_stmt(p, cx_make_addr_of(p, id, sp), ty, sp);
    if (call_s != NULL) {
        blk->as.block.stmts = (wasmicc_cx_stmt **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_stmt *));
        blk->as.block.stmts[0] = call_s;
        blk->as.block.count = 1u;
    }
    d->kind = WASMICC_CXDECL_FUNC;
    d->sym = dsym;
    d->span = sp;
    d->body = blk;
    if (p->cur_tu != NULL && p->cur_tu_cap != NULL) cx_append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
    return dsym;
}

int cx_is_init_list_type(const wasmicc_cx_type *ty, const wasmicc_cx_type **out_elem)
{
    if (ty == NULL) return 0;
    ty = wasmicc_cx_type_strip_ref(ty);
    if (ty != NULL && ty->unqual_self != NULL) ty = ty->unqual_self;
    if (ty != NULL && ty->kind == WASMICC_CX_STRUCT && ty->tmpl_def != NULL &&
        ty->tmpl_arg_count >= 1u && ty->tmpl_args[0].kind == 0) {
        const cx_template_def *td = (const cx_template_def *)ty->tmpl_def;
        if (td->name != NULL && strcmp(td->name, "initializer_list") == 0) {
            if (out_elem != NULL) *out_elem = ty->tmpl_args[0].type;
            return 1;
        }
    }
    return 0;
}

wasmicc_cx_expr *cx_build_initializer_list_expr(
    cx_parser *p, const wasmicc_cx_type *il_ty, const wasmicc_cx_type *elem_ty,
    wasmicc_cx_expr *const *elems, size_t ecnt, wasmicc_span sp)
{
    const wasmicc_cx_type *ut_il = il_ty != NULL && il_ty->unqual_self != NULL ? il_ty->unqual_self : il_ty;
    const wasmicc_cx_type *ce = elem_ty != NULL ? wasmicc_cx_type_qual(p->arena, elem_ty, 1, 0)
                                                 : wasmicc_cx_type_prim(WASMICC_CX_INT);
    uint32_t arr_n = (uint32_t)(ecnt > 0u ? ecnt : 1u);
    const wasmicc_cx_type *arr_ty = wasmicc_cx_type_array(p->arena, ce, arr_n);
    const wasmicc_cx_type *ul_ty = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
    wasmicc_cx_sym *asym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    wasmicc_cx_sym *osym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    wasmicc_cx_init_item *aitems = (wasmicc_cx_init_item *)wasmicc_arena_calloc(
        p->arena, ecnt > 0u ? ecnt : 1u, sizeof(wasmicc_cx_init_item));
    wasmicc_cx_expr *ail = cx_alloc_expr(p, WASMICC_CXEXPR_INIT_LIST, sp);
    wasmicc_cx_stmt *avd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
    wasmicc_cx_stmt *ovd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
    wasmicc_cx_expr *aid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    wasmicc_cx_expr *oid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    wasmicc_cx_expr *cnt_e = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
    wasmicc_cx_expr *ptr_e, *se;
    wasmicc_cx_stmt *cs;
    wasmicc_cx_stmt **stmts = NULL;
    size_t scnt = 0u, scap = 0u, k;
    uint32_t esz = (ce->c_type != NULL && ce->c_type->size > 0u) ? ce->c_type->size : 4u;

    asym->name = cx_fmt_temp_name(p, "_il_a", p->temp_counter++);
    asym->mangled_name = asym->name; asym->type = arr_ty; asym->kind = WASMICC_CXSYM_LOCAL;
    osym->name = cx_fmt_temp_name(p, "_il_o", p->temp_counter++);
    osym->mangled_name = osym->name; osym->type = ut_il; osym->kind = WASMICC_CXSYM_LOCAL;

    for (k = 0u; k < ecnt; ++k) {
        aitems[k].offset = (uint32_t)k * esz;
        aitems[k].target_type = ce;
        aitems[k].value = cx_coerce_for_target(p, elem_ty, cx_decay(p, elems[k]), sp);
    }
    if (ecnt == 0u) {
        wasmicc_cx_expr *z = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        aitems[0].offset = 0u;
        aitems[0].target_type = ce;
        aitems[0].value = cx_make_cast(p, ce, z, sp);
    }
    ail->as.init_list.items = aitems;
    ail->as.init_list.item_count = ecnt > 0u ? ecnt : 1u;
    ail->type = arr_ty;
    avd->as.var_decl.sym = asym;
    avd->as.var_decl.init = ail;
    cx_append_stmt(p, &stmts, &scnt, &scap, avd);

    ovd->as.var_decl.sym = osym;
    cx_append_stmt(p, &stmts, &scnt, &scap, ovd);

    aid->as.ident.sym = asym; aid->type = arr_ty;
    ptr_e = ecnt > 0u ? cx_make_cast(p, wasmicc_cx_type_ptr(p->arena, ce), cx_decay(p, aid), sp)
                      : cx_make_cast(p, wasmicc_cx_type_ptr(p->arena, ce), cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp), sp);
    cnt_e->as.int_lit.val = (int64_t)ecnt; cnt_e->type = ul_ty;
    oid->as.ident.sym = osym; oid->type = ut_il;
    {
        wasmicc_cx_expr *cargs[2] = { ptr_e, cnt_e };
        cs = cx_emit_object_init_stmts(p, cx_make_addr_of(p, oid, sp), ut_il, cargs, 2u, sp);
        if (cs != NULL) cx_append_stmt(p, &stmts, &scnt, &scap, cs);
    }
    se = cx_alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
    se->as.stmt_expr.stmts = stmts; se->as.stmt_expr.count = scnt;
    se->as.stmt_expr.value = oid; se->type = ut_il;
    return se;
}

wasmicc_cx_stmt *cx_emit_object_init_stmts_ex(
    cx_parser *p, wasmicc_cx_expr *obj_addr, const wasmicc_cx_type *ty,
    wasmicc_cx_expr **args, size_t acnt, int allow_explicit, wasmicc_span sp)
{
    if (ty == NULL || ty->cls == NULL) return NULL;
    if (ty->cls->has_user_ctor || acnt > 0u || ty->cls->def_ctor_sym != NULL ||
        ty->cls->copy_ctor_sym != NULL || ty->cls->move_ctor_sym != NULL) {
        wasmicc_cx_member *cm = cx_select_class_ctor_ex(p, ty, &args, &acnt, allow_explicit, sp);
        if (cm == NULL && ty->cls->has_user_ctor) {
            size_t mi;
            for (mi = 0u; mi < ty->cls->member_count; ++mi) {
                wasmicc_cx_member *cand = &ty->cls->members[mi];
                const wasmicc_cx_type *il_elem = NULL;
                if (cand->kind == WASMICC_CXMEM_CTOR && cand->sym != NULL && cand->type != NULL &&
                    cand->type->param_count == 1u && cx_is_init_list_type(cand->type->params[0], &il_elem) &&
                    (!cand->is_explicit || allow_explicit)) {
                    wasmicc_cx_expr *il_arg = cx_build_initializer_list_expr(
                        p, cand->type->params[0], il_elem, args, acnt, sp);
                    wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
                    es->as.expr_stmt.expr = cx_make_ctor_call_with_this(
                        p, cand->sym, cand->type, obj_addr, &il_arg, 1u, sp);
                    return es;
                }
            }
        }
        if (cm == NULL && acnt == 1u && args != NULL && args[0] != NULL && args[0]->type != NULL &&
            (wasmicc_cx_type_equal_unqual(args[0]->type, ty) ||
             wasmicc_cx_is_derived_from(args[0]->type, ty, NULL, NULL))) {
            wasmicc_cx_expr *lhs = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            wasmicc_cx_expr *asn = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
            lhs->as.unary.op = WASMICC_CUNOP_DEREF;
            lhs->as.unary.operand = cx_make_cast(p, wasmicc_cx_type_ptr(p->arena, ty), obj_addr, sp);
            lhs->type = ty;
            asn->as.binary.op = WASMICC_CBIN_ASSIGN;
            asn->as.binary.lhs = lhs;
            asn->as.binary.rhs = cx_coerce_for_target(p, ty, args[0], sp);
            asn->type = ty;
            es->as.expr_stmt.expr = asn;
            return es;
        }
        {
            wasmicc_cx_sym *csym = cm != NULL ? cm->sym : acnt == 0u ? ty->cls->def_ctor_sym : NULL;
            const wasmicc_cx_type *cty = cm != NULL ? cm->type : NULL;
            if (csym != NULL) {
                wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
                es->as.expr_stmt.expr = cx_make_ctor_call_with_this(p, csym, cty, obj_addr, args, acnt, sp);
                return es;
            }
        }
    }
    if (ty->cls->has_user_ctor) cx_error_always(p, sp, "no matching constructor", NULL);
    return NULL;
}

wasmicc_cx_stmt *cx_emit_object_init_stmts(
    cx_parser *p, wasmicc_cx_expr *obj_addr, const wasmicc_cx_type *ty,
    wasmicc_cx_expr **args, size_t acnt, wasmicc_span sp)
{
    return cx_emit_object_init_stmts_ex(p, obj_addr, ty, args, acnt, 1, sp);
}

wasmicc_cx_expr *cx_wrap_full_expr_temps(
    cx_parser *p, wasmicc_cx_expr *expr, size_t mark, wasmicc_span sp)
{
    size_t n = p->full_temp_count - mark;
    size_t i;
    wasmicc_cx_stmt **stmts = NULL;
    size_t cnt = 0u, cap = 0u;
    wasmicc_cx_sym *res_sym = NULL;
    if (n == 0u || expr == NULL) {
        p->full_temp_count = mark;
        return expr;
    }
    for (i = mark; i < p->full_temp_count; ++i) {
        const cx_temp_item *it = &p->full_temps[i];
        wasmicc_cx_stmt *vd_a = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
        wasmicc_cx_expr *z = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        wasmicc_cx_stmt *vd_t = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
        z->as.int_lit.val = 0;
        z->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
        vd_a->as.var_decl.sym = it->active_sym;
        vd_a->as.var_decl.init = z;
        vd_t->as.var_decl.sym = it->sym;
        vd_t->as.var_decl.init = NULL;
        cx_append_stmt(p, &stmts, &cnt, &cap, vd_a);
        cx_append_stmt(p, &stmts, &cnt, &cap, vd_t);
    }
    if (expr->type != NULL && expr->type->kind != WASMICC_CX_VOID) {
        wasmicc_cx_stmt *rv = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
        res_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        res_sym->name = cx_fmt_temp_name(p, "_fres", p->temp_counter++);
        res_sym->mangled_name = res_sym->name;
        res_sym->type = expr->type;
        res_sym->kind = WASMICC_CXSYM_LOCAL;
        rv->as.var_decl.sym = res_sym;
        rv->as.var_decl.init = expr;
        cx_append_stmt(p, &stmts, &cnt, &cap, rv);
    } else {
        wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
        es->as.expr_stmt.expr = expr;
        cx_append_stmt(p, &stmts, &cnt, &cap, es);
    }
    for (i = p->full_temp_count; i > mark; --i) {
        const cx_temp_item *it = &p->full_temps[i - 1u];
        wasmicc_cx_expr *a_id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        wasmicc_cx_expr *t_id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        wasmicc_cx_stmt *ds, *if_s;
        a_id->as.ident.sym = it->active_sym;
        a_id->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
        t_id->as.ident.sym = it->sym;
        t_id->type = it->ty;
        ds = cx_emit_dtor_call_stmt(p, cx_make_addr_of(p, t_id, sp), it->ty, sp);
        if (ds != NULL) {
            if_s = cx_alloc_stmt(p, WASMICC_CXSTMT_IF, sp);
            if_s->as.if_stmt.cond = a_id;
            if_s->as.if_stmt.then_branch = ds;
            cx_append_stmt(p, &stmts, &cnt, &cap, if_s);
        }
    }
    p->full_temp_count = mark;
    {
        wasmicc_cx_expr *se = cx_alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
        se->as.stmt_expr.stmts = stmts;
        se->as.stmt_expr.count = cnt;
        if (res_sym != NULL) {
            wasmicc_cx_expr *rid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
            rid->as.ident.sym = res_sym;
            rid->type = res_sym->type;
            se->as.stmt_expr.value = rid;
            se->type = res_sym->type;
        } else {
            se->type = wasmicc_cx_type_prim(WASMICC_CX_VOID);
        }
        return se;
    }
}

int cx_is_static_init_const(const wasmicc_cx_expr *e)
{
    int64_t dummy = 0;
    size_t i;
    if (e == NULL) return 1;
    if (cx_eval_int(e, &dummy)) return 1;
    switch (e->kind) {
    case WASMICC_CXEXPR_INT_LIT:
    case WASMICC_CXEXPR_FLOAT_LIT:
    case WASMICC_CXEXPR_STR_LIT:
    case WASMICC_CXEXPR_SIZEOF_TYPE:
    case WASMICC_CXEXPR_SIZEOF_EXPR:
        return 1;
    case WASMICC_CXEXPR_CAST:
        return cx_is_static_init_const(e->as.cast.expr);
    case WASMICC_CXEXPR_UNARY:
        return e->as.unary.op == WASMICC_CUNOP_ADDR && e->as.unary.operand != NULL &&
               e->as.unary.operand->kind == WASMICC_CXEXPR_IDENT;
    case WASMICC_CXEXPR_INIT_LIST:
        for (i = 0u; i < e->as.init_list.item_count; ++i) {
            if (!cx_is_static_init_const(e->as.init_list.items[i].value)) return 0;
        }
        return 1;
    default:
        return 0;
    }
}
