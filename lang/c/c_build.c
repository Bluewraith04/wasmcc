#include "c_build.h"
#include "c_type.h"

wasmicc_c_expr *wasmicc_c_new_expr(wasmicc_arena *arena, wasmicc_c_expr_kind kind, wasmicc_span span)
{
    wasmicc_c_expr *e = (wasmicc_c_expr *)wasmicc_arena_calloc(arena, 1u, sizeof(wasmicc_c_expr));
    if (e != NULL) {
        e->kind = kind;
        e->span = span;
    }
    return e;
}

wasmicc_c_stmt *wasmicc_c_new_stmt(wasmicc_arena *arena, wasmicc_c_stmt_kind kind, wasmicc_span span)
{
    wasmicc_c_stmt *s = (wasmicc_c_stmt *)wasmicc_arena_calloc(arena, 1u, sizeof(wasmicc_c_stmt));
    if (s != NULL) {
        s->kind = kind;
        s->span = span;
    }
    return s;
}

wasmicc_c_sym *wasmicc_c_new_sym(
    wasmicc_arena *arena, const char *name, const wasmicc_c_type *type, wasmicc_c_sym_kind kind, wasmicc_span span)
{
    wasmicc_c_sym *sym = (wasmicc_c_sym *)wasmicc_arena_calloc(arena, 1u, sizeof(wasmicc_c_sym));
    if (sym != NULL) {
        sym->name = name;
        sym->type = type;
        sym->kind = kind;
        sym->span = span;
    }
    return sym;
}

void wasmicc_c_mark_addr_taken(wasmicc_c_expr *e)
{
    if (e == NULL) {
        return;
    }
    if (e->kind == WASMICC_CEXPR_IDENT && e->as.ident.sym != NULL) {
        if (e->as.ident.sym->kind == WASMICC_CSYM_LOCAL || e->as.ident.sym->kind == WASMICC_CSYM_PARAM) {
            e->as.ident.sym->addr_taken = 1;
        }
    } else if (e->kind == WASMICC_CEXPR_MEMBER && !e->as.member.is_arrow) {
        wasmicc_c_mark_addr_taken(e->as.member.base);
    }
}

wasmicc_c_expr *wasmicc_c_decay(wasmicc_arena *arena, wasmicc_c_expr *e)
{
    if (e != NULL && e->type != NULL && e->type->kind == WASMICC_CTYPE_ARRAY) {
        wasmicc_c_mark_addr_taken(e);
        e->type = wasmicc_c_type_ptr(arena, e->type->elem);
    }
    return e;
}

wasmicc_c_expr *wasmicc_c_build_int(wasmicc_arena *arena, int64_t val, const wasmicc_c_type *type, wasmicc_span span)
{
    wasmicc_c_expr *e = wasmicc_c_new_expr(arena, WASMICC_CEXPR_INT_LIT, span);
    if (e != NULL) {
        e->as.int_lit.val = val;
        e->type = type;
    }
    return e;
}

wasmicc_c_expr *wasmicc_c_build_float(wasmicc_arena *arena, double val, const wasmicc_c_type *type, wasmicc_span span)
{
    wasmicc_c_expr *e = wasmicc_c_new_expr(arena, WASMICC_CEXPR_FLOAT_LIT, span);
    if (e != NULL) {
        e->as.float_lit.val = val;
        e->type = type;
    }
    return e;
}

wasmicc_c_expr *wasmicc_c_build_string(
    wasmicc_arena *arena, const char *bytes, size_t len, const wasmicc_c_type *type, wasmicc_span span)
{
    wasmicc_c_expr *e = wasmicc_c_new_expr(arena, WASMICC_CEXPR_STR_LIT, span);
    if (e != NULL) {
        e->as.str_lit.bytes = bytes;
        e->as.str_lit.len = len;
        e->type = type;
    }
    return e;
}

wasmicc_c_expr *wasmicc_c_build_ident(wasmicc_arena *arena, wasmicc_c_sym *sym, wasmicc_span span)
{
    wasmicc_c_expr *e = wasmicc_c_new_expr(arena, WASMICC_CEXPR_IDENT, span);
    if (e == NULL) {
        return NULL;
    }
    if (sym == NULL) {
        e->type = wasmicc_c_type_prim(WASMICC_CTYPE_INT);
    } else if (sym->kind == WASMICC_CSYM_ENUM_CONST) {
        e->kind = WASMICC_CEXPR_INT_LIT;
        e->as.int_lit.val = sym->enum_val;
        e->type = wasmicc_c_type_prim(WASMICC_CTYPE_INT);
    } else {
        e->as.ident.sym = sym;
        e->type = sym->type;
    }
    return e;
}

wasmicc_c_expr *wasmicc_c_build_unary(
    wasmicc_arena *arena, wasmicc_c_unop op, wasmicc_c_expr *operand, wasmicc_span span, const char **err)
{
    wasmicc_c_expr *e;
    if (op == WASMICC_CUNOP_ADDR) {
        e = wasmicc_c_new_expr(arena, WASMICC_CEXPR_UNARY, span);
        wasmicc_c_mark_addr_taken(operand);
        e->as.unary.op = op;
        e->as.unary.operand = operand;
        e->type = wasmicc_c_type_ptr(arena, operand->type);
        return e;
    }
    if (op == WASMICC_CUNOP_POST_INC || op == WASMICC_CUNOP_POST_DEC) {
        e = wasmicc_c_new_expr(arena, WASMICC_CEXPR_UNARY, span);
        e->as.unary.op = op;
        e->as.unary.operand = operand;
        e->type = operand->type;
        return e;
    }
    operand = wasmicc_c_decay(arena, operand);
    e = wasmicc_c_new_expr(arena, WASMICC_CEXPR_UNARY, span);
    e->as.unary.op = op;
    e->as.unary.operand = operand;
    switch (op) {
    case WASMICC_CUNOP_DEREF:
        if (operand->type != NULL && operand->type->kind == WASMICC_CTYPE_PTR) {
            e->type = operand->type->pointee;
        } else {
            if (err != NULL) *err = "indirection requires pointer operand";
            e->type = wasmicc_c_type_prim(WASMICC_CTYPE_INT);
        }
        break;
    case WASMICC_CUNOP_NOT:
        e->type = wasmicc_c_type_prim(WASMICC_CTYPE_INT);
        break;
    case WASMICC_CUNOP_PRE_INC:
    case WASMICC_CUNOP_PRE_DEC:
        e->type = operand->type;
        break;
    default:
        e->type = wasmicc_c_type_promote(operand->type);
        break;
    }
    return e;
}

wasmicc_c_expr *wasmicc_c_build_binary(
    wasmicc_arena *arena, wasmicc_c_binop op, wasmicc_c_expr *lhs, wasmicc_c_expr *rhs, wasmicc_span span)
{
    wasmicc_c_expr *e;
    if (op == WASMICC_CBIN_COMMA) {
        e = wasmicc_c_new_expr(arena, WASMICC_CEXPR_BINARY, span);
        e->as.binary.op = op;
        e->as.binary.lhs = lhs;
        e->as.binary.rhs = rhs;
        e->type = rhs->type;
        return e;
    }
    if (op >= WASMICC_CBIN_ASSIGN && op <= WASMICC_CBIN_OR_ASSIGN) {
        rhs = wasmicc_c_decay(arena, rhs);
        e = wasmicc_c_new_expr(arena, WASMICC_CEXPR_BINARY, span);
        e->as.binary.op = op;
        e->as.binary.lhs = lhs;
        e->as.binary.rhs = rhs;
        e->type = lhs->type;
        return e;
    }
    lhs = wasmicc_c_decay(arena, lhs);
    rhs = wasmicc_c_decay(arena, rhs);
    e = wasmicc_c_new_expr(arena, WASMICC_CEXPR_BINARY, span);
    e->as.binary.op = op;
    e->as.binary.lhs = lhs;
    e->as.binary.rhs = rhs;
    if ((op >= WASMICC_CBIN_LT && op <= WASMICC_CBIN_NE) || op == WASMICC_CBIN_LOGAND || op == WASMICC_CBIN_LOGOR) {
        e->type = wasmicc_c_type_prim(WASMICC_CTYPE_INT);
    } else if (op == WASMICC_CBIN_SHL || op == WASMICC_CBIN_SHR) {
        e->type = lhs->type != NULL ? wasmicc_c_type_promote(lhs->type) : wasmicc_c_type_prim(WASMICC_CTYPE_INT);
    } else if (lhs->type != NULL && lhs->type->kind == WASMICC_CTYPE_PTR &&
               (op == WASMICC_CBIN_ADD || op == WASMICC_CBIN_SUB)) {
        e->type = (rhs->type != NULL && rhs->type->kind == WASMICC_CTYPE_PTR)
            ? wasmicc_c_type_prim(WASMICC_CTYPE_LONG) : lhs->type;
    } else if (rhs->type != NULL && rhs->type->kind == WASMICC_CTYPE_PTR && op == WASMICC_CBIN_ADD) {
        e->type = rhs->type;
    } else {
        e->type = lhs->type != NULL ? wasmicc_c_type_usual_arith(lhs->type, rhs->type) : wasmicc_c_type_prim(WASMICC_CTYPE_INT);
    }
    return e;
}

wasmicc_c_expr *wasmicc_c_build_ternary(
    wasmicc_arena *arena, wasmicc_c_expr *cond, wasmicc_c_expr *then_expr, wasmicc_c_expr *else_expr, wasmicc_span span)
{
    wasmicc_c_expr *e;
    const wasmicc_c_type *te, *fe;
    then_expr = wasmicc_c_decay(arena, then_expr);
    else_expr = wasmicc_c_decay(arena, else_expr);
    e = wasmicc_c_new_expr(arena, WASMICC_CEXPR_TERNARY, span);
    e->as.ternary.cond = wasmicc_c_decay(arena, cond);
    e->as.ternary.then_expr = then_expr;
    e->as.ternary.else_expr = else_expr;
    te = then_expr->type;
    fe = else_expr->type;
    if (te != NULL && fe != NULL &&
        (wasmicc_c_type_is_int(te) || wasmicc_c_type_is_float(te)) &&
        (wasmicc_c_type_is_int(fe) || wasmicc_c_type_is_float(fe))) {
        e->type = wasmicc_c_type_usual_arith(te, fe);
    } else if (te != NULL && fe != NULL && wasmicc_c_type_is_int(te) && fe->kind == WASMICC_CTYPE_PTR) {
        e->type = fe; /* null pointer constant : pointer */
    } else {
        e->type = te;
    }
    return e;
}

wasmicc_c_expr *wasmicc_c_build_cast(
    wasmicc_arena *arena, const wasmicc_c_type *type, wasmicc_c_expr *operand, wasmicc_span span)
{
    wasmicc_c_expr *e;
    operand = wasmicc_c_decay(arena, operand);
    e = wasmicc_c_new_expr(arena, WASMICC_CEXPR_CAST, span);
    e->as.cast.target_type = type;
    e->as.cast.expr = operand;
    e->type = type;
    return e;
}

wasmicc_c_expr *wasmicc_c_build_sizeof_type(wasmicc_arena *arena, const wasmicc_c_type *type, wasmicc_span span)
{
    wasmicc_c_expr *e = wasmicc_c_new_expr(arena, WASMICC_CEXPR_SIZEOF_TYPE, span);
    e->as.sizeof_op.target_type = type;
    e->type = wasmicc_c_type_prim(WASMICC_CTYPE_ULONG);
    return e;
}

wasmicc_c_expr *wasmicc_c_build_sizeof_expr(wasmicc_arena *arena, wasmicc_c_expr *operand, wasmicc_span span)
{
    wasmicc_c_expr *e = wasmicc_c_new_expr(arena, WASMICC_CEXPR_SIZEOF_EXPR, span);
    e->as.sizeof_op.expr = operand;
    e->type = wasmicc_c_type_prim(WASMICC_CTYPE_ULONG);
    return e;
}

wasmicc_c_expr *wasmicc_c_build_call(
    wasmicc_arena *arena, wasmicc_c_expr *callee, wasmicc_c_expr **args, size_t arg_count, wasmicc_span span)
{
    wasmicc_c_expr *e = wasmicc_c_new_expr(arena, WASMICC_CEXPR_CALL, span);
    const wasmicc_c_type *ct = callee->type;
    size_t i;
    for (i = 0u; i < arg_count; ++i) {
        args[i] = wasmicc_c_decay(arena, args[i]);
    }
    e->as.call.callee = callee;
    e->as.call.args = args;
    e->as.call.arg_count = arg_count;
    if (ct != NULL && ct->kind == WASMICC_CTYPE_FUNC) {
        e->type = ct->ret;
    } else if (ct != NULL && ct->kind == WASMICC_CTYPE_PTR && ct->pointee != NULL && ct->pointee->kind == WASMICC_CTYPE_FUNC) {
        e->type = ct->pointee->ret;
    } else {
        e->type = wasmicc_c_type_prim(WASMICC_CTYPE_INT);
    }
    return e;
}

wasmicc_c_expr *wasmicc_c_build_index(
    wasmicc_arena *arena, wasmicc_c_expr *base, wasmicc_c_expr *index, wasmicc_span span, const char **err)
{
    wasmicc_c_expr *e;
    index = wasmicc_c_decay(arena, index);
    e = wasmicc_c_new_expr(arena, WASMICC_CEXPR_INDEX, span);
    base = wasmicc_c_decay(arena, base);
    e->as.index_op.base = base;
    e->as.index_op.index = index;
    if (base->type != NULL && base->type->kind == WASMICC_CTYPE_PTR) {
        e->type = base->type->pointee;
    } else {
        if (err != NULL) {
            *err = (base->type != NULL && base->type->kind == WASMICC_CTYPE_V128)
                ? "cannot subscript v128 value; use wasm_i32x4_extract_lane"
                : "subscripted value is not an array or pointer";
        }
        e->type = wasmicc_c_type_prim(WASMICC_CTYPE_INT);
    }
    return e;
}

wasmicc_c_expr *wasmicc_c_build_member(
    wasmicc_arena *arena, wasmicc_c_expr *base, const char *name, int is_arrow, wasmicc_span span, const char **err)
{
    wasmicc_c_expr *e = wasmicc_c_new_expr(arena, WASMICC_CEXPR_MEMBER, span);
    const wasmicc_c_type *rec = base->type;
    const wasmicc_c_field *fld = NULL;
    if (is_arrow && rec != NULL) {
        if (rec->kind == WASMICC_CTYPE_ARRAY) {
            base = wasmicc_c_decay(arena, base);
            rec = base->type->pointee;
        } else if (rec->kind == WASMICC_CTYPE_PTR) {
            rec = rec->pointee;
        }
    }
    if (name != NULL) {
        fld = wasmicc_c_type_find_field(rec, name);
        if (fld == NULL && err != NULL) {
            *err = "no member with that name in struct or union";
        }
    }
    e->as.member.base = base;
    e->as.member.field = fld;
    e->as.member.is_arrow = is_arrow;
    e->type = fld != NULL ? fld->type : wasmicc_c_type_prim(WASMICC_CTYPE_INT);
    return e;
}

wasmicc_c_expr *wasmicc_c_build_stmt_expr(
    wasmicc_arena *arena, wasmicc_c_stmt **stmts, size_t stmt_count, wasmicc_c_expr *result, wasmicc_span span)
{
    wasmicc_c_expr *e = wasmicc_c_new_expr(arena, WASMICC_CEXPR_STMT_EXPR, span);
    e->as.stmt_expr.stmts = stmts;
    e->as.stmt_expr.stmt_count = stmt_count;
    e->as.stmt_expr.result = result;
    e->type = (result != NULL && result->type != NULL) ? result->type : wasmicc_c_type_prim(WASMICC_CTYPE_VOID);
    return e;
}

int wasmicc_c_eval_int(const wasmicc_c_expr *e, int64_t *out)
{
    int64_t l, r;
    if (e == NULL) {
        return 0;
    }
    switch (e->kind) {
    case WASMICC_CEXPR_INT_LIT:
        *out = e->as.int_lit.val;
        return 1;
    case WASMICC_CEXPR_SIZEOF_TYPE:
        *out = e->as.sizeof_op.target_type != NULL ? (int64_t)e->as.sizeof_op.target_type->size : 0;
        return 1;
    case WASMICC_CEXPR_SIZEOF_EXPR:
        *out = (e->as.sizeof_op.expr != NULL && e->as.sizeof_op.expr->type != NULL)
            ? (int64_t)e->as.sizeof_op.expr->type->size : 0;
        return 1;
    case WASMICC_CEXPR_UNARY:
        if (!wasmicc_c_eval_int(e->as.unary.operand, &l)) {
            return 0;
        }
        if (e->as.unary.op == WASMICC_CUNOP_POS) { *out = l; return 1; }
        if (e->as.unary.op == WASMICC_CUNOP_NEG) { *out = -l; return 1; }
        if (e->as.unary.op == WASMICC_CUNOP_NOT) { *out = !l; return 1; }
        if (e->as.unary.op == WASMICC_CUNOP_BITNOT) { *out = ~l; return 1; }
        return 0;
    case WASMICC_CEXPR_CAST:
        return wasmicc_c_eval_int(e->as.cast.expr, out);
    case WASMICC_CEXPR_TERNARY: {
        int64_t cond = 0;
        if (!wasmicc_c_eval_int(e->as.ternary.cond, &cond)) {
            return 0;
        }
        return wasmicc_c_eval_int(cond ? e->as.ternary.then_expr : e->as.ternary.else_expr, out);
    }
    case WASMICC_CEXPR_BINARY:
        if (!wasmicc_c_eval_int(e->as.binary.lhs, &l) || !wasmicc_c_eval_int(e->as.binary.rhs, &r)) {
            return 0;
        }
        switch (e->as.binary.op) {
        case WASMICC_CBIN_ADD: *out = l + r; return 1;
        case WASMICC_CBIN_SUB: *out = l - r; return 1;
        case WASMICC_CBIN_MUL: *out = l * r; return 1;
        case WASMICC_CBIN_DIV: *out = r != 0 ? l / r : 0; return 1;
        case WASMICC_CBIN_MOD: *out = r != 0 ? l % r : 0; return 1;
        case WASMICC_CBIN_SHL: *out = l << r; return 1;
        case WASMICC_CBIN_SHR: *out = l >> r; return 1;
        case WASMICC_CBIN_LT:  *out = l < r; return 1;
        case WASMICC_CBIN_LE:  *out = l <= r; return 1;
        case WASMICC_CBIN_GT:  *out = l > r; return 1;
        case WASMICC_CBIN_GE:  *out = l >= r; return 1;
        case WASMICC_CBIN_EQ:  *out = l == r; return 1;
        case WASMICC_CBIN_NE:  *out = l != r; return 1;
        case WASMICC_CBIN_BITAND: *out = l & r; return 1;
        case WASMICC_CBIN_BITXOR: *out = l ^ r; return 1;
        case WASMICC_CBIN_BITOR:  *out = l | r; return 1;
        case WASMICC_CBIN_LOGAND: *out = (l != 0 && r != 0); return 1;
        case WASMICC_CBIN_LOGOR:  *out = (l != 0 || r != 0); return 1;
        default: return 0;
        }
    case WASMICC_CEXPR_IDENT:
        if (e->as.ident.sym != NULL && e->as.ident.sym->has_const_int) {
            *out = e->as.ident.sym->const_int_val;
            return 1;
        }
        return 0;
    default:
        return 0;
    }
}
