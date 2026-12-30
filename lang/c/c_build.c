#include "c_build.h"
#include "c_type.h"

#include <string.h>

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
        wasmicc_c_type *pt = wasmicc_c_type_ptr(arena, e->type->elem);
        wasmicc_c_mark_addr_taken(e);
        pt->pointee_const = e->type->pointee_const;
        e->type = pt;
    }
    return e;
}

/* The bit-field whose value e is, or NULL. */
static const wasmicc_c_field *value_bitfield(const wasmicc_c_expr *e)
{
    if (e == NULL) return NULL;
    if (e->kind == WASMICC_CEXPR_MEMBER) {
        return e->as.member.field != NULL && e->as.member.field->is_bitfield ? e->as.member.field : NULL;
    }
    if (e->kind == WASMICC_CEXPR_UNARY && e->as.unary.op >= WASMICC_CUNOP_PRE_INC) return value_bitfield(e->as.unary.operand);
    if (e->kind == WASMICC_CEXPR_BINARY && e->as.binary.op == WASMICC_CBIN_COMMA) return value_bitfield(e->as.binary.rhs);
    if (e->kind == WASMICC_CEXPR_BINARY && e->as.binary.op >= WASMICC_CBIN_ASSIGN) return value_bitfield(e->as.binary.lhs);
    return NULL;
}

wasmicc_c_expr *wasmicc_c_promote_bitfield(wasmicc_arena *arena, wasmicc_c_expr *e)
{
    const wasmicc_c_field *f = value_bitfield(e);
    wasmicc_c_type_kind to;
    if (f == NULL || !wasmicc_c_type_is_int(e->type) || f->bit_width > 32u) return e;
    to = f->bit_width == 32u && !wasmicc_c_type_is_signed(f->type) ? WASMICC_CTYPE_UINT : WASMICC_CTYPE_INT;
    return e->type->kind == to ? e : wasmicc_c_build_cast(arena, wasmicc_c_type_prim(to), e, e->span);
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
    if (op <= WASMICC_CUNOP_BITNOT) operand = wasmicc_c_promote_bitfield(arena, operand);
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
        if (op != WASMICC_CBIN_ASSIGN) rhs = wasmicc_c_promote_bitfield(arena, rhs);
        e = wasmicc_c_new_expr(arena, WASMICC_CEXPR_BINARY, span);
        e->as.binary.op = op;
        e->as.binary.lhs = lhs;
        e->as.binary.rhs = rhs;
        e->type = lhs->type;
        return e;
    }
    lhs = wasmicc_c_promote_bitfield(arena, wasmicc_c_decay(arena, lhs));
    rhs = wasmicc_c_promote_bitfield(arena, wasmicc_c_decay(arena, rhs));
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
    then_expr = wasmicc_c_promote_bitfield(arena, wasmicc_c_decay(arena, then_expr));
    else_expr = wasmicc_c_promote_bitfield(arena, wasmicc_c_decay(arena, else_expr));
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
        args[i] = wasmicc_c_promote_bitfield(arena, wasmicc_c_decay(arena, args[i]));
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

/* v as a value of type ty: cut to its width and extended by its sign. */
static int64_t wrap_int(int64_t v, const wasmicc_c_type *ty)
{
    if (ty == NULL) return v;
    switch (ty->kind) {
    case WASMICC_CTYPE_BOOL:   return v != 0;
    case WASMICC_CTYPE_CHAR:   return (int8_t)(uint8_t)(uint64_t)v;
    case WASMICC_CTYPE_UCHAR:  return (uint8_t)(uint64_t)v;
    case WASMICC_CTYPE_SHORT:  return (int16_t)(uint16_t)(uint64_t)v;
    case WASMICC_CTYPE_USHORT: return (uint16_t)(uint64_t)v;
    case WASMICC_CTYPE_INT:
    case WASMICC_CTYPE_LONG:   return (int32_t)(uint32_t)(uint64_t)v;
    case WASMICC_CTYPE_UINT:
    case WASMICC_CTYPE_ULONG:
    case WASMICC_CTYPE_PTR:    return (uint32_t)(uint64_t)v;
    default:                   return v;
    }
}

/* The one NaN a constant can hold, so that every host writes the same bytes. */
static double const_nan(void)
{
    const uint64_t bits = 0x7ff8000000000000ULL;
    double d;
    memcpy(&d, &bits, sizeof(d));
    return d;
}

/* The integer nearest to f towards zero, held to the range of ty as the wasm conversions do. */
static int64_t const_trunc(double f, const wasmicc_c_type *ty)
{
    const int wide = ty->size == 8u;
    if (f != f) return 0;
    if (wasmicc_c_type_is_signed(ty)) {
        const double top = wide ? 9223372036854775808.0 : 2147483648.0;
        if (f >= top) return wide ? INT64_MAX : INT32_MAX;
        if (f <= -top) return wide ? INT64_MIN : INT32_MIN;
        return (int64_t)f;
    }
    if (f <= 0.0) return 0;
    if (f >= (wide ? 18446744073709551616.0 : 4294967296.0)) return wide ? -1 : (int64_t)UINT32_MAX;
    return (int64_t)(uint64_t)f;
}

int wasmicc_c_const_convert(wasmicc_c_const *c, const wasmicc_c_type *from, const wasmicc_c_type *to)
{
    if (wasmicc_c_type_is_float(to)) {
        const int narrow = to->kind == WASMICC_CTYPE_FLOAT;
        const int is_u64 = from != NULL && from->kind == WASMICC_CTYPE_ULLONG;
        if (c->is_float) {
            if (narrow) c->f = (double)(float)c->f;
        } else if (is_u64) {
            c->f = narrow ? (double)(float)(uint64_t)c->i : (double)(uint64_t)c->i;
        } else {
            c->f = narrow ? (double)(float)c->i : (double)c->i;
        }
        c->is_float = 1;
        return 1;
    }
    if (!wasmicc_c_type_is_int(to) && !wasmicc_c_type_is_ptr(to)) return 0;
    if (c->is_float) {
        c->i = to->kind == WASMICC_CTYPE_BOOL ? c->f != 0.0 : const_trunc(c->f, to);
        c->is_float = 0;
    }
    c->i = wrap_int(c->i, to);
    return 1;
}

/* Computes l op r, both floating. */
static int const_float_op(wasmicc_c_binop op, double l, double r, int narrow, wasmicc_c_const *out)
{
    double v;
    out->is_float = 0;
    switch (op) {
    case WASMICC_CBIN_LT: out->i = l < r; return 1;
    case WASMICC_CBIN_LE: out->i = l <= r; return 1;
    case WASMICC_CBIN_GT: out->i = l > r; return 1;
    case WASMICC_CBIN_GE: out->i = l >= r; return 1;
    case WASMICC_CBIN_EQ: out->i = l == r; return 1;
    case WASMICC_CBIN_NE: out->i = l != r; return 1;
    case WASMICC_CBIN_ADD: v = l + r; break;
    case WASMICC_CBIN_SUB: v = l - r; break;
    case WASMICC_CBIN_MUL: v = l * r; break;
    case WASMICC_CBIN_DIV: v = l / r; break;
    default: return 0;
    }
    out->is_float = 1;
    out->f = narrow ? (double)(float)v : v;
    if (v != v && l == l && r == r) out->f = const_nan();
    return 1;
}

/* Computes l op r, both of integer or pointer type ty. */
static int const_int_op(wasmicc_c_binop op, int64_t l, int64_t r, const wasmicc_c_type *ty, wasmicc_c_const *out)
{
    const uint64_t ul = (uint64_t)l, ur = (uint64_t)r;
    const int sg = wasmicc_c_type_is_signed(ty);
    const uint32_t bits = ty->size == 8u ? 64u : 32u;
    int64_t v;
    out->is_float = 0;
    switch (op) {
    case WASMICC_CBIN_LT: out->i = sg ? l < r : ul < ur; return 1;
    case WASMICC_CBIN_LE: out->i = sg ? l <= r : ul <= ur; return 1;
    case WASMICC_CBIN_GT: out->i = sg ? l > r : ul > ur; return 1;
    case WASMICC_CBIN_GE: out->i = sg ? l >= r : ul >= ur; return 1;
    case WASMICC_CBIN_EQ: out->i = l == r; return 1;
    case WASMICC_CBIN_NE: out->i = l != r; return 1;
    case WASMICC_CBIN_ADD: v = (int64_t)(ul + ur); break;
    case WASMICC_CBIN_SUB: v = (int64_t)(ul - ur); break;
    case WASMICC_CBIN_MUL: v = (int64_t)(ul * ur); break;
    case WASMICC_CBIN_DIV:
    case WASMICC_CBIN_MOD:
        if (r == 0) return 0;
        if (sg && r == -1) v = op == WASMICC_CBIN_DIV ? (int64_t)(0u - ul) : 0;
        else if (op == WASMICC_CBIN_DIV) v = sg ? l / r : (int64_t)(ul / ur);
        else v = sg ? l % r : (int64_t)(ul % ur);
        break;
    case WASMICC_CBIN_SHL: v = (int64_t)(ul << (ur & (bits - 1u))); break;
    case WASMICC_CBIN_SHR: v = sg ? l >> (ur & (bits - 1u)) : (int64_t)(ul >> (ur & (bits - 1u))); break;
    case WASMICC_CBIN_BITAND: v = l & r; break;
    case WASMICC_CBIN_BITXOR: v = l ^ r; break;
    case WASMICC_CBIN_BITOR:  v = l | r; break;
    default: return 0;
    }
    out->i = wrap_int(v, ty);
    return 1;
}

static int const_is_true(const wasmicc_c_const *c)
{
    return c->is_float ? c->f != 0.0 : c->i != 0;
}

static int eval_const_binary(const wasmicc_c_expr *e, wasmicc_c_const *out)
{
    const wasmicc_c_binop op = e->as.binary.op;
    const wasmicc_c_type *lt = e->as.binary.lhs->type, *rt = e->as.binary.rhs->type;
    const wasmicc_c_type *ct;
    wasmicc_c_const l, r;
    if (op == WASMICC_CBIN_COMMA || (op >= WASMICC_CBIN_ASSIGN && op <= WASMICC_CBIN_OR_ASSIGN)) return 0;
    if (!wasmicc_c_eval_const(e->as.binary.lhs, &l)) return 0;
    if (op == WASMICC_CBIN_LOGAND || op == WASMICC_CBIN_LOGOR) {
        out->is_float = 0;
        out->i = op == WASMICC_CBIN_LOGOR;
        if (const_is_true(&l) == (op == WASMICC_CBIN_LOGOR)) return 1;
        if (!wasmicc_c_eval_const(e->as.binary.rhs, &r)) return 0;
        out->i = const_is_true(&r);
        return 1;
    }
    if (!wasmicc_c_eval_const(e->as.binary.rhs, &r)) return 0;
    if (op == WASMICC_CBIN_SHL || op == WASMICC_CBIN_SHR) {
        ct = wasmicc_c_type_promote(lt);
        if (!wasmicc_c_type_is_int(ct) || r.is_float) return 0;
        return const_int_op(op, l.i, r.i, ct, out);
    }
    if (wasmicc_c_type_is_ptr(lt) || wasmicc_c_type_is_ptr(rt)) {
        const int is_cmp = op >= WASMICC_CBIN_LT && op <= WASMICC_CBIN_NE;
        const wasmicc_c_type *pt = wasmicc_c_type_is_ptr(lt) ? lt : rt;
        const int64_t step = pt->pointee != NULL && pt->pointee->size > 0u ? (int64_t)pt->pointee->size : 1;
        if (l.is_float || r.is_float) return 0;
        if (is_cmp) return const_int_op(op, wrap_int(l.i, pt), wrap_int(r.i, pt), pt, out);
        if (op != WASMICC_CBIN_ADD && op != WASMICC_CBIN_SUB) return 0;
        if (wasmicc_c_type_is_ptr(lt) && wasmicc_c_type_is_ptr(rt)) {
            if (op == WASMICC_CBIN_ADD) return 0;
            out->is_float = 0;
            out->i = (int64_t)wrap_int(l.i - r.i, wasmicc_c_type_prim(WASMICC_CTYPE_INT)) / step;
            return 1;
        }
        if (wasmicc_c_type_is_ptr(lt)) r.i *= step;
        else l.i *= step;
        return const_int_op(op, l.i, r.i, pt, out);
    }
    if (!(wasmicc_c_type_is_int(lt) || wasmicc_c_type_is_float(lt)) ||
        !(wasmicc_c_type_is_int(rt) || wasmicc_c_type_is_float(rt))) {
        return 0;
    }
    ct = wasmicc_c_type_usual_arith(lt, rt);
    if (!wasmicc_c_const_convert(&l, lt, ct) || !wasmicc_c_const_convert(&r, rt, ct)) return 0;
    if (wasmicc_c_type_is_float(ct)) return const_float_op(op, l.f, r.f, ct->kind == WASMICC_CTYPE_FLOAT, out);
    return const_int_op(op, l.i, r.i, ct, out);
}

int wasmicc_c_eval_const(const wasmicc_c_expr *e, wasmicc_c_const *out)
{
    const wasmicc_c_expr *in;
    if (e == NULL) return 0;
    out->is_float = 0;
    out->i = 0;
    out->f = 0.0;
    switch (e->kind) {
    case WASMICC_CEXPR_INT_LIT:
        out->i = wrap_int(e->as.int_lit.val, e->type);
        return 1;
    case WASMICC_CEXPR_FLOAT_LIT:
        out->is_float = 1;
        out->f = e->type != NULL && e->type->kind == WASMICC_CTYPE_FLOAT
            ? (double)(float)e->as.float_lit.val : e->as.float_lit.val;
        return 1;
    case WASMICC_CEXPR_SIZEOF_TYPE:
        out->i = e->as.sizeof_op.target_type != NULL ? (int64_t)e->as.sizeof_op.target_type->size : 0;
        return 1;
    case WASMICC_CEXPR_SIZEOF_EXPR:
        in = e->as.sizeof_op.expr;
        if (in != NULL && in->kind == WASMICC_CEXPR_IDENT && in->as.ident.sym != NULL &&
            in->as.ident.sym->kind == WASMICC_CSYM_LOCAL && in->as.ident.sym->vla_len_expr != NULL) {
            return 0;
        }
        out->i = in != NULL && in->type != NULL ? (int64_t)in->type->size : 0;
        return 1;
    case WASMICC_CEXPR_IDENT:
        if (e->as.ident.sym == NULL || !e->as.ident.sym->has_const_int) return 0;
        out->i = wrap_int(e->as.ident.sym->const_int_val, e->type);
        return 1;
    case WASMICC_CEXPR_CAST:
        in = e->as.cast.expr;
        return wasmicc_c_eval_const(in, out) && wasmicc_c_const_convert(out, in->type, e->as.cast.target_type);
    case WASMICC_CEXPR_TERNARY:
        if (!wasmicc_c_eval_const(e->as.ternary.cond, out)) return 0;
        in = const_is_true(out) ? e->as.ternary.then_expr : e->as.ternary.else_expr;
        return wasmicc_c_eval_const(in, out) && wasmicc_c_const_convert(out, in->type, e->type);
    case WASMICC_CEXPR_UNARY:
        in = e->as.unary.operand;
        if (e->as.unary.op > WASMICC_CUNOP_BITNOT || !wasmicc_c_eval_const(in, out)) return 0;
        if (e->as.unary.op == WASMICC_CUNOP_NOT) {
            out->i = !const_is_true(out);
            out->is_float = 0;
            return 1;
        }
        if (!wasmicc_c_const_convert(out, in->type, e->type)) return 0;
        if (e->as.unary.op == WASMICC_CUNOP_NEG) {
            if (out->is_float) out->f = -out->f;
            else out->i = wrap_int((int64_t)(0u - (uint64_t)out->i), e->type);
        } else if (e->as.unary.op == WASMICC_CUNOP_BITNOT) {
            if (out->is_float) return 0;
            out->i = wrap_int(~out->i, e->type);
        }
        return 1;
    case WASMICC_CEXPR_BINARY:
        return eval_const_binary(e, out);
    default:
        return 0;
    }
}

int wasmicc_c_eval_int(const wasmicc_c_expr *e, int64_t *out)
{
    wasmicc_c_const c;
    if (!wasmicc_c_eval_const(e, &c) || c.is_float) return 0;
    *out = c.i;
    return 1;
}
