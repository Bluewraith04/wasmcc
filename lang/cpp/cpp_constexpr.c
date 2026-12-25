/* Constant evaluation of C++ expressions and constexpr functions. */
#include "cpp_internal.h"

#include <string.h>

typedef struct cx_ce_obj {
    int64_t fields[16];
    size_t field_count;
    const wasmicc_c_type *c_type;
} cx_ce_obj;

typedef struct cx_ce_val {
    int kind; /* 0 = scalar int64, 1 = struct obj, 2 = ptr to struct obj */
    int64_t iv;
    int obj_idx;
} cx_ce_val;

typedef struct cx_ce_slot {
    const wasmicc_cx_sym *sym;
    cx_ce_val val;
} cx_ce_slot;

typedef struct cx_ce_ctx {
    cx_ce_obj objs[32];
    size_t obj_count;
    cx_ce_slot slots[128];
    size_t slot_count;
    int depth;
    int steps;
    int flow; /* 0 = normal, 1 = return, 2 = break, 3 = continue */
    cx_ce_val ret_val;
} cx_ce_ctx;

static int ce_eval_expr(cx_ce_ctx *ctx, size_t fb, const wasmicc_cx_expr *e, cx_ce_val *out);
static int ce_eval_stmt(cx_ce_ctx *ctx, size_t fb, const wasmicc_cx_stmt *s);

static int ce_field_index(const wasmicc_c_type *ct, const wasmicc_c_field *fld, const char *fname)
{
    size_t k;
    if (ct == NULL) return -1;
    for (k = 0u; k < ct->field_count && k < 16u; ++k) {
        if (fld != NULL && &ct->fields[k] == fld) return (int)k;
        if (fname != NULL && ct->fields[k].name != NULL && strcmp(ct->fields[k].name, fname) == 0) {
            return (int)k;
        }
    }
    return -1;
}

static cx_ce_slot *ce_find_slot(cx_ce_ctx *ctx, size_t fb, const wasmicc_cx_sym *sym)
{
    size_t i;
    if (sym == NULL) return NULL;
    for (i = ctx->slot_count; i > fb; --i) {
        if (ctx->slots[i - 1u].sym == sym) return &ctx->slots[i - 1u];
    }
    return NULL;
}

static int ce_bind_slot(cx_ce_ctx *ctx, const wasmicc_cx_sym *sym, cx_ce_val val)
{
    if (ctx->slot_count >= 128u) return 0;
    ctx->slots[ctx->slot_count].sym = sym;
    ctx->slots[ctx->slot_count].val = val;
    ctx->slot_count++;
    return 1;
}

static int64_t *ce_lvalue_int(cx_ce_ctx *ctx, size_t fb, const wasmicc_cx_expr *e)
{
    if (e == NULL) return NULL;
    if (e->kind == WASMICC_CXEXPR_IDENT && e->as.ident.sym != NULL) {
        cx_ce_slot *sl = ce_find_slot(ctx, fb, e->as.ident.sym);
        if (sl != NULL && sl->val.kind == 0) return &sl->val.iv;
        return NULL;
    }
    if (e->kind == WASMICC_CXEXPR_MEMBER) {
        cx_ce_val bv;
        int fi;
        if (!ce_eval_expr(ctx, fb, e->as.member.base, &bv)) return NULL;
        if ((e->as.member.is_arrow && bv.kind != 2) || (!e->as.member.is_arrow && bv.kind != 1)) return NULL;
        if (bv.obj_idx < 0 || (size_t)bv.obj_idx >= ctx->obj_count) return NULL;
        fi = ce_field_index(ctx->objs[bv.obj_idx].c_type, e->as.member.field, e->as.member.field_name);
        if (fi < 0 || (size_t)fi >= 16u) return NULL;
        return &ctx->objs[bv.obj_idx].fields[fi];
    }
    return NULL;
}

static int ce_eval_expr(cx_ce_ctx *ctx, size_t fb, const wasmicc_cx_expr *e, cx_ce_val *out)
{
    cx_ce_val lv, rv;
    memset(out, 0, sizeof(*out));
    if (e == NULL || ++ctx->steps > 100000) return 0;
    switch (e->kind) {
    case WASMICC_CXEXPR_INT_LIT:
        out->kind = 0; out->iv = e->as.int_lit.val; return 1;
    case WASMICC_CXEXPR_IDENT: {
        const wasmicc_cx_sym *sym = e->as.ident.sym;
        cx_ce_slot *sl;
        if (sym == NULL) return 0;
        if (sym->kind == WASMICC_CXSYM_ENUM_CONST) { out->kind = 0; out->iv = sym->enum_val; return 1; }
        sl = ce_find_slot(ctx, fb, sym);
        if (sl != NULL) { *out = sl->val; return 1; }
        if (sym->has_const_int) { out->kind = 0; out->iv = sym->const_int_val; return 1; }
        if (sym->has_const_struct && ctx->obj_count < 32u) {
            size_t oi = ctx->obj_count++, k;
            cx_ce_obj *ob = &ctx->objs[oi];
            memset(ob, 0, sizeof(*ob));
            ob->c_type = (sym->type != NULL) ? sym->type->c_type : NULL;
            ob->field_count = sym->const_struct_field_count < 16u ? sym->const_struct_field_count : 16u;
            for (k = 0u; k < ob->field_count; ++k) ob->fields[k] = sym->const_struct_fields[k];
            out->kind = 1; out->obj_idx = (int)oi;
            return 1;
        }
        return 0;
    }
    case WASMICC_CXEXPR_SIZEOF_TYPE:
        out->kind = 0;
        out->iv = (e->as.sizeof_op.target_type != NULL && e->as.sizeof_op.target_type->c_type != NULL)
            ? (int64_t)e->as.sizeof_op.target_type->c_type->size : 0;
        return 1;
    case WASMICC_CXEXPR_SIZEOF_EXPR:
        out->kind = 0;
        out->iv = (e->as.sizeof_op.expr != NULL && e->as.sizeof_op.expr->type != NULL &&
                   e->as.sizeof_op.expr->type->c_type != NULL)
            ? (int64_t)e->as.sizeof_op.expr->type->c_type->size : 0;
        return 1;
    case WASMICC_CXEXPR_CAST:
        return ce_eval_expr(ctx, fb, e->as.cast.expr, out);
    case WASMICC_CXEXPR_UNARY:
        if (e->as.unary.op == WASMICC_CUNOP_ADDR) {
            const wasmicc_cx_expr *opnd = e->as.unary.operand;
            if (opnd != NULL && opnd->kind == WASMICC_CXEXPR_IDENT && opnd->as.ident.sym != NULL) {
                cx_ce_slot *sl = ce_find_slot(ctx, fb, opnd->as.ident.sym);
                if (sl != NULL && sl->val.kind == 1) {
                    out->kind = 2; out->obj_idx = sl->val.obj_idx; return 1;
                }
            }
            if (!ce_eval_expr(ctx, fb, opnd, &lv)) return 0;
            if (lv.kind == 1) { out->kind = 2; out->obj_idx = lv.obj_idx; return 1; }
            return 0;
        }
        if (e->as.unary.op == WASMICC_CUNOP_DEREF) {
            if (!ce_eval_expr(ctx, fb, e->as.unary.operand, &lv)) return 0;
            if (lv.kind == 2) { out->kind = 1; out->obj_idx = lv.obj_idx; return 1; }
            return 0;
        }
        if (e->as.unary.op == WASMICC_CUNOP_PRE_INC || e->as.unary.op == WASMICC_CUNOP_PRE_DEC ||
            e->as.unary.op == WASMICC_CUNOP_POST_INC || e->as.unary.op == WASMICC_CUNOP_POST_DEC) {
            int64_t *lp = ce_lvalue_int(ctx, fb, e->as.unary.operand);
            int64_t oldv;
            if (lp == NULL) return 0;
            oldv = *lp;
            if (e->as.unary.op == WASMICC_CUNOP_PRE_INC || e->as.unary.op == WASMICC_CUNOP_POST_INC) (*lp)++;
            else (*lp)--;
            out->kind = 0;
            out->iv = (e->as.unary.op == WASMICC_CUNOP_POST_INC || e->as.unary.op == WASMICC_CUNOP_POST_DEC)
                ? oldv : *lp;
            return 1;
        }
        if (!ce_eval_expr(ctx, fb, e->as.unary.operand, &lv) || lv.kind != 0) return 0;
        out->kind = 0;
        if (e->as.unary.op == WASMICC_CUNOP_POS) { out->iv = lv.iv; return 1; }
        if (e->as.unary.op == WASMICC_CUNOP_NEG) { out->iv = -lv.iv; return 1; }
        if (e->as.unary.op == WASMICC_CUNOP_NOT) { out->iv = !lv.iv; return 1; }
        if (e->as.unary.op == WASMICC_CUNOP_BITNOT) { out->iv = ~lv.iv; return 1; }
        return 0;
    case WASMICC_CXEXPR_TERNARY: {
        cx_ce_val cv;
        if (!ce_eval_expr(ctx, fb, e->as.ternary.cond, &cv) || cv.kind != 0) return 0;
        return ce_eval_expr(ctx, fb, cv.iv ? e->as.ternary.then_expr : e->as.ternary.else_expr, out);
    }
    case WASMICC_CXEXPR_BINARY:
        if (e->as.binary.op == WASMICC_CBIN_LOGAND) {
            if (!ce_eval_expr(ctx, fb, e->as.binary.lhs, &lv) || lv.kind != 0) return 0;
            if (!lv.iv) { out->kind = 0; out->iv = 0; return 1; }
            if (!ce_eval_expr(ctx, fb, e->as.binary.rhs, &rv) || rv.kind != 0) return 0;
            out->kind = 0; out->iv = (rv.iv != 0); return 1;
        }
        if (e->as.binary.op == WASMICC_CBIN_LOGOR) {
            if (!ce_eval_expr(ctx, fb, e->as.binary.lhs, &lv) || lv.kind != 0) return 0;
            if (lv.iv) { out->kind = 0; out->iv = 1; return 1; }
            if (!ce_eval_expr(ctx, fb, e->as.binary.rhs, &rv) || rv.kind != 0) return 0;
            out->kind = 0; out->iv = (rv.iv != 0); return 1;
        }
        if (e->as.binary.op == WASMICC_CBIN_COMMA) {
            if (!ce_eval_expr(ctx, fb, e->as.binary.lhs, &lv)) return 0;
            return ce_eval_expr(ctx, fb, e->as.binary.rhs, out);
        }
        if (e->as.binary.op == WASMICC_CBIN_ASSIGN ||
            e->as.binary.op == WASMICC_CBIN_ADD_ASSIGN || e->as.binary.op == WASMICC_CBIN_SUB_ASSIGN ||
            e->as.binary.op == WASMICC_CBIN_MUL_ASSIGN || e->as.binary.op == WASMICC_CBIN_DIV_ASSIGN ||
            e->as.binary.op == WASMICC_CBIN_MOD_ASSIGN || e->as.binary.op == WASMICC_CBIN_AND_ASSIGN ||
            e->as.binary.op == WASMICC_CBIN_OR_ASSIGN || e->as.binary.op == WASMICC_CBIN_XOR_ASSIGN ||
            e->as.binary.op == WASMICC_CBIN_SHL_ASSIGN || e->as.binary.op == WASMICC_CBIN_SHR_ASSIGN) {
            int64_t *lp = ce_lvalue_int(ctx, fb, e->as.binary.lhs);
            if (lp == NULL || !ce_eval_expr(ctx, fb, e->as.binary.rhs, &rv) || rv.kind != 0) return 0;
            switch (e->as.binary.op) {
            case WASMICC_CBIN_ASSIGN: *lp = rv.iv; break;
            case WASMICC_CBIN_ADD_ASSIGN: *lp += rv.iv; break;
            case WASMICC_CBIN_SUB_ASSIGN: *lp -= rv.iv; break;
            case WASMICC_CBIN_MUL_ASSIGN: *lp *= rv.iv; break;
            case WASMICC_CBIN_DIV_ASSIGN: if (rv.iv == 0) return 0; *lp /= rv.iv; break;
            case WASMICC_CBIN_MOD_ASSIGN: if (rv.iv == 0) return 0; *lp %= rv.iv; break;
            case WASMICC_CBIN_AND_ASSIGN: *lp &= rv.iv; break;
            case WASMICC_CBIN_OR_ASSIGN: *lp |= rv.iv; break;
            case WASMICC_CBIN_XOR_ASSIGN: *lp ^= rv.iv; break;
            case WASMICC_CBIN_SHL_ASSIGN: *lp = (rv.iv >= 0 && rv.iv < 64) ? (int64_t)((uint64_t)(*lp) << rv.iv) : 0; break;
            case WASMICC_CBIN_SHR_ASSIGN: *lp = (rv.iv >= 0 && rv.iv < 64) ? ((*lp) >> rv.iv) : 0; break;
            default: return 0;
            }
            out->kind = 0; out->iv = *lp; return 1;
        }
        if (!ce_eval_expr(ctx, fb, e->as.binary.lhs, &lv) || lv.kind != 0) return 0;
        if (!ce_eval_expr(ctx, fb, e->as.binary.rhs, &rv) || rv.kind != 0) return 0;
        out->kind = 0;
        switch (e->as.binary.op) {
        case WASMICC_CBIN_ADD: out->iv = lv.iv + rv.iv; return 1;
        case WASMICC_CBIN_SUB: out->iv = lv.iv - rv.iv; return 1;
        case WASMICC_CBIN_MUL: out->iv = lv.iv * rv.iv; return 1;
        case WASMICC_CBIN_DIV: if (rv.iv == 0) return 0; out->iv = lv.iv / rv.iv; return 1;
        case WASMICC_CBIN_MOD: if (rv.iv == 0) return 0; out->iv = lv.iv % rv.iv; return 1;
        case WASMICC_CBIN_SHL: out->iv = (rv.iv >= 0 && rv.iv < 64) ? (int64_t)((uint64_t)lv.iv << rv.iv) : 0; return 1;
        case WASMICC_CBIN_SHR: out->iv = (rv.iv >= 0 && rv.iv < 64) ? (lv.iv >> rv.iv) : 0; return 1;
        case WASMICC_CBIN_LT: out->iv = lv.iv < rv.iv; return 1;
        case WASMICC_CBIN_LE: out->iv = lv.iv <= rv.iv; return 1;
        case WASMICC_CBIN_GT: out->iv = lv.iv > rv.iv; return 1;
        case WASMICC_CBIN_GE: out->iv = lv.iv >= rv.iv; return 1;
        case WASMICC_CBIN_EQ: out->iv = lv.iv == rv.iv; return 1;
        case WASMICC_CBIN_NE: out->iv = lv.iv != rv.iv; return 1;
        case WASMICC_CBIN_BITAND: out->iv = lv.iv & rv.iv; return 1;
        case WASMICC_CBIN_BITXOR: out->iv = lv.iv ^ rv.iv; return 1;
        case WASMICC_CBIN_BITOR: out->iv = lv.iv | rv.iv; return 1;
        default: return 0;
        }
    case WASMICC_CXEXPR_MEMBER: {
        int fi;
        if (!ce_eval_expr(ctx, fb, e->as.member.base, &lv)) return 0;
        if ((e->as.member.is_arrow && lv.kind != 2) || (!e->as.member.is_arrow && lv.kind != 1)) return 0;
        if (lv.obj_idx < 0 || (size_t)lv.obj_idx >= ctx->obj_count) return 0;
        fi = ce_field_index(ctx->objs[lv.obj_idx].c_type, e->as.member.field, e->as.member.field_name);
        if (fi < 0 || (size_t)fi >= 16u) return 0;
        out->kind = 0; out->iv = ctx->objs[lv.obj_idx].fields[fi];
        return 1;
    }
    case WASMICC_CXEXPR_CALL: {
        const wasmicc_cx_expr *cal = e->as.call.callee;
        const wasmicc_cx_sym *fsym = (cal != NULL && cal->kind == WASMICC_CXEXPR_IDENT) ? cal->as.ident.sym : NULL;
        const wasmicc_cx_decl *fd = (fsym != NULL) ? fsym->constexpr_decl : NULL;
        cx_ce_val avals[16];
        size_t k, saved_sc, new_fb;
        int saved_flow, ok;
        cx_ce_val saved_ret;
        if (fd == NULL || fd->body == NULL || ctx->depth >= 64 || e->as.call.arg_count > 16u) return 0;
        for (k = 0u; k < e->as.call.arg_count; ++k) {
            if (!ce_eval_expr(ctx, fb, e->as.call.args[k], &avals[k])) return 0;
        }
        saved_sc = ctx->slot_count;
        saved_flow = ctx->flow;
        saved_ret = ctx->ret_val;
        new_fb = ctx->slot_count;
        for (k = 0u; k < fd->param_count && k < e->as.call.arg_count; ++k) {
            if (!ce_bind_slot(ctx, fd->params[k], avals[k])) {
                ctx->slot_count = saved_sc;
                return 0;
            }
        }
        ctx->depth++;
        ctx->flow = 0;
        memset(&ctx->ret_val, 0, sizeof(ctx->ret_val));
        ok = ce_eval_stmt(ctx, new_fb, fd->body);
        *out = ctx->ret_val;
        ctx->depth--;
        ctx->slot_count = saved_sc;
        ctx->flow = saved_flow;
        ctx->ret_val = saved_ret;
        return ok;
    }
    case WASMICC_CXEXPR_STMT_EXPR: {
        size_t k, saved_sc = ctx->slot_count;
        int ok = 1;
        for (k = 0u; k < e->as.stmt_expr.count && ok && ctx->flow == 0; ++k) {
            ok = ce_eval_stmt(ctx, fb, e->as.stmt_expr.stmts[k]);
        }
        if (ok && e->as.stmt_expr.value != NULL) {
            ok = ce_eval_expr(ctx, fb, e->as.stmt_expr.value, out);
        }
        ctx->slot_count = saved_sc;
        return ok;
    }
    default:
        return 0;
    }
}

static int ce_eval_stmt(cx_ce_ctx *ctx, size_t fb, const wasmicc_cx_stmt *s)
{
    cx_ce_val v;
    if (s == NULL || ctx->flow != 0) return 1;
    if (++ctx->steps > 100000) return 0;
    switch (s->kind) {
    case WASMICC_CXSTMT_EMPTY:
        return 1;
    case WASMICC_CXSTMT_EXPR:
        if (s->as.expr_stmt.expr != NULL) return ce_eval_expr(ctx, fb, s->as.expr_stmt.expr, &v);
        return 1;
    case WASMICC_CXSTMT_BLOCK: {
        size_t i, saved_sc = ctx->slot_count;
        for (i = 0u; i < s->as.block.count && ctx->flow == 0; ++i) {
            if (!ce_eval_stmt(ctx, fb, s->as.block.stmts[i])) {
                ctx->slot_count = saved_sc;
                return 0;
            }
        }
        ctx->slot_count = saved_sc;
        return 1;
    }
    case WASMICC_CXSTMT_VAR_DECL: {
        const wasmicc_cx_sym *sym = s->as.var_decl.sym;
        memset(&v, 0, sizeof(v));
        if (sym != NULL && sym->type != NULL &&
            (sym->type->kind == WASMICC_CX_STRUCT || sym->type->kind == WASMICC_CX_UNION)) {
            if (ctx->obj_count >= 32u) return 0;
            size_t oi = ctx->obj_count++;
            memset(&ctx->objs[oi], 0, sizeof(ctx->objs[oi]));
            ctx->objs[oi].c_type = sym->type->c_type;
            ctx->objs[oi].field_count = (sym->type->c_type != NULL && sym->type->c_type->field_count < 16u)
                ? sym->type->c_type->field_count : 16u;
            v.kind = 1; v.obj_idx = (int)oi;
            if (s->as.var_decl.init != NULL && s->as.var_decl.init->kind == WASMICC_CXEXPR_INIT_LIST) {
                size_t k;
                for (k = 0u; k < s->as.var_decl.init->as.init_list.item_count; ++k) {
                    const wasmicc_cx_init_item *it = &s->as.var_decl.init->as.init_list.items[k];
                    cx_ce_val iv;
                    int fi = ce_field_index(ctx->objs[oi].c_type, it->field, it->field != NULL ? it->field->name : NULL);
                    if (fi >= 0 && it->value != NULL && ce_eval_expr(ctx, fb, it->value, &iv) && iv.kind == 0) {
                        ctx->objs[oi].fields[fi] = iv.iv;
                    }
                }
            }
        } else if (s->as.var_decl.init != NULL) {
            if (!ce_eval_expr(ctx, fb, s->as.var_decl.init, &v)) return 0;
        }
        return ce_bind_slot(ctx, sym, v);
    }
    case WASMICC_CXSTMT_IF: {
        size_t saved_sc = ctx->slot_count;
        int ok = 1;
        if (s->as.if_stmt.cond_decl != NULL) ok = ce_eval_stmt(ctx, fb, s->as.if_stmt.cond_decl);
        if (ok && ce_eval_expr(ctx, fb, s->as.if_stmt.cond, &v) && v.kind == 0) {
            if (v.iv) ok = ce_eval_stmt(ctx, fb, s->as.if_stmt.then_branch);
            else if (s->as.if_stmt.else_branch != NULL) ok = ce_eval_stmt(ctx, fb, s->as.if_stmt.else_branch);
        } else {
            ok = 0;
        }
        ctx->slot_count = saved_sc;
        return ok;
    }
    case WASMICC_CXSTMT_WHILE:
        for (;;) {
            if (++ctx->steps > 100000) return 0;
            if (!ce_eval_expr(ctx, fb, s->as.while_stmt.cond, &v) || v.kind != 0) return 0;
            if (!v.iv) break;
            if (!ce_eval_stmt(ctx, fb, s->as.while_stmt.body)) return 0;
            if (ctx->flow == 2) { ctx->flow = 0; break; }
            if (ctx->flow == 3) { ctx->flow = 0; continue; }
            if (ctx->flow == 1) break;
        }
        return 1;
    case WASMICC_CXSTMT_DO_WHILE:
        for (;;) {
            if (++ctx->steps > 100000) return 0;
            if (!ce_eval_stmt(ctx, fb, s->as.while_stmt.body)) return 0;
            if (ctx->flow == 2) { ctx->flow = 0; break; }
            if (ctx->flow == 3) { ctx->flow = 0; }
            if (ctx->flow == 1) break;
            if (!ce_eval_expr(ctx, fb, s->as.while_stmt.cond, &v) || v.kind != 0) return 0;
            if (!v.iv) break;
        }
        return 1;
    case WASMICC_CXSTMT_FOR: {
        size_t saved_sc = ctx->slot_count;
        int ok = 1;
        if (s->as.for_stmt.init != NULL) ok = ce_eval_stmt(ctx, fb, s->as.for_stmt.init);
        while (ok) {
            if (++ctx->steps > 100000) { ok = 0; break; }
            if (s->as.for_stmt.cond != NULL) {
                if (!ce_eval_expr(ctx, fb, s->as.for_stmt.cond, &v) || v.kind != 0) { ok = 0; break; }
                if (!v.iv) break;
            }
            if (!ce_eval_stmt(ctx, fb, s->as.for_stmt.body)) { ok = 0; break; }
            if (ctx->flow == 2) { ctx->flow = 0; break; }
            if (ctx->flow == 3) { ctx->flow = 0; }
            if (ctx->flow == 1) break;
            if (s->as.for_stmt.step != NULL) {
                if (!ce_eval_expr(ctx, fb, s->as.for_stmt.step, &v)) { ok = 0; break; }
            }
        }
        ctx->slot_count = saved_sc;
        return ok;
    }
    case WASMICC_CXSTMT_RETURN:
        if (s->as.ret_stmt.expr != NULL) {
            if (!ce_eval_expr(ctx, fb, s->as.ret_stmt.expr, &ctx->ret_val)) return 0;
        }
        ctx->flow = 1;
        return 1;
    case WASMICC_CXSTMT_BREAK:
        ctx->flow = 2;
        return 1;
    case WASMICC_CXSTMT_CONTINUE:
        ctx->flow = 3;
        return 1;
    default:
        return 0;
    }
}

void cx_ce_eval_const_struct(
    wasmicc_arena *arena, wasmicc_cx_sym *sym, const wasmicc_cx_type *ty,
    const wasmicc_cx_stmt *ctor_stmt, const wasmicc_cx_expr *init_expr)
{
    cx_ce_ctx ctx;
    cx_ce_val sv;
    size_t fc, k;
    int ok = 0;
    if (sym == NULL || ty == NULL || ty->c_type == NULL) return;
    fc = ty->c_type->field_count;
    if (fc == 0u || fc > 16u) return;
    memset(&ctx, 0, sizeof(ctx));
    ctx.obj_count = 1u;
    ctx.objs[0].c_type = ty->c_type;
    ctx.objs[0].field_count = fc;
    sv.kind = 1; sv.iv = 0; sv.obj_idx = 0;
    (void)ce_bind_slot(&ctx, sym, sv);
    if (ctor_stmt != NULL) {
        ok = ce_eval_stmt(&ctx, 0u, ctor_stmt);
    } else if (init_expr != NULL && init_expr->kind == WASMICC_CXEXPR_INIT_LIST) {
        ok = 1;
        for (k = 0u; k < init_expr->as.init_list.item_count; ++k) {
            const wasmicc_cx_init_item *it = &init_expr->as.init_list.items[k];
            cx_ce_val iv;
            int fi = ce_field_index(ty->c_type, it->field, it->field != NULL ? it->field->name : NULL);
            if (fi >= 0 && it->value != NULL) {
                if (!ce_eval_expr(&ctx, 0u, it->value, &iv) || iv.kind != 0) { ok = 0; break; }
                ctx.objs[0].fields[fi] = iv.iv;
            }
        }
    }
    if (ok) {
        int64_t *vals = (int64_t *)wasmicc_arena_alloc(arena, fc * sizeof(int64_t));
        for (k = 0u; k < fc; ++k) vals[k] = ctx.objs[0].fields[k];
        sym->const_struct_fields = vals;
        sym->const_struct_field_count = fc;
        sym->has_const_struct = 1;
    }
}

int cx_eval_int(const wasmicc_cx_expr *e, int64_t *out)
{
    int64_t l, r;
    if (e == NULL) return 0;
    switch (e->kind) {
    case WASMICC_CXEXPR_INT_LIT:
        *out = e->as.int_lit.val;
        return 1;
    case WASMICC_CXEXPR_IDENT:
        if (e->as.ident.sym != NULL && e->as.ident.sym->kind == WASMICC_CXSYM_ENUM_CONST) {
            *out = e->as.ident.sym->enum_val;
            return 1;
        }
        if (e->as.ident.sym != NULL && e->as.ident.sym->has_const_int) {
            *out = e->as.ident.sym->const_int_val;
            return 1;
        }
        return 0;
    case WASMICC_CXEXPR_SIZEOF_TYPE:
        *out = (e->as.sizeof_op.target_type != NULL && e->as.sizeof_op.target_type->c_type != NULL)
            ? (int64_t)e->as.sizeof_op.target_type->c_type->size : 0;
        return 1;
    case WASMICC_CXEXPR_SIZEOF_EXPR:
        *out = (e->as.sizeof_op.expr != NULL && e->as.sizeof_op.expr->type != NULL &&
                e->as.sizeof_op.expr->type->c_type != NULL)
            ? (int64_t)e->as.sizeof_op.expr->type->c_type->size : 0;
        return 1;
    case WASMICC_CXEXPR_UNARY:
        if (!cx_eval_int(e->as.unary.operand, &l)) return 0;
        if (e->as.unary.op == WASMICC_CUNOP_POS) { *out = l; return 1; }
        if (e->as.unary.op == WASMICC_CUNOP_NEG) { *out = -l; return 1; }
        if (e->as.unary.op == WASMICC_CUNOP_NOT) { *out = !l; return 1; }
        if (e->as.unary.op == WASMICC_CUNOP_BITNOT) { *out = ~l; return 1; }
        return 0;
    case WASMICC_CXEXPR_CAST:
        return cx_eval_int(e->as.cast.expr, out);
    case WASMICC_CXEXPR_TERNARY: {
        int64_t c = 0;
        if (!cx_eval_int(e->as.ternary.cond, &c)) return 0;
        return cx_eval_int(c ? e->as.ternary.then_expr : e->as.ternary.else_expr, out);
    }
    case WASMICC_CXEXPR_BINARY:
        if (!cx_eval_int(e->as.binary.lhs, &l) || !cx_eval_int(e->as.binary.rhs, &r)) return 0;
        switch (e->as.binary.op) {
        case WASMICC_CBIN_ADD: *out = l + r; return 1;
        case WASMICC_CBIN_SUB: *out = l - r; return 1;
        case WASMICC_CBIN_MUL: *out = l * r; return 1;
        case WASMICC_CBIN_DIV: if (r == 0) return 0; *out = l / r; return 1;
        case WASMICC_CBIN_MOD: if (r == 0) return 0; *out = l % r; return 1;
        case WASMICC_CBIN_SHL: *out = (r >= 0 && r < 64) ? (int64_t)((uint64_t)l << r) : 0; return 1;
        case WASMICC_CBIN_SHR: *out = (r >= 0 && r < 64) ? (l >> r) : 0; return 1;
        case WASMICC_CBIN_LT:  *out = l < r; return 1;
        case WASMICC_CBIN_LE:  *out = l <= r; return 1;
        case WASMICC_CBIN_GT:  *out = l > r; return 1;
        case WASMICC_CBIN_GE:  *out = l >= r; return 1;
        case WASMICC_CBIN_EQ:  *out = l == r; return 1;
        case WASMICC_CBIN_NE:  *out = l != r; return 1;
        case WASMICC_CBIN_BITAND: *out = l & r; return 1;
        case WASMICC_CBIN_BITXOR: *out = l ^ r; return 1;
        case WASMICC_CBIN_BITOR:  *out = l | r; return 1;
        case WASMICC_CBIN_LOGAND: *out = (l && r); return 1;
        case WASMICC_CBIN_LOGOR:  *out = (l || r); return 1;
        default: return 0;
        }
    case WASMICC_CXEXPR_CALL:
    case WASMICC_CXEXPR_MEMBER:
    case WASMICC_CXEXPR_STMT_EXPR: {
        cx_ce_ctx ctx;
        cx_ce_val v;
        memset(&ctx, 0, sizeof(ctx));
        if (ce_eval_expr(&ctx, 0u, e, &v) && v.kind == 0) {
            *out = v.iv;
            return 1;
        }
        return 0;
    }
    default:
        return 0;
    }
}
