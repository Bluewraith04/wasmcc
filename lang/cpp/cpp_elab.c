#include "cpp_elab.h"
#include "c_build.h"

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
