#include "c_check.h"
#include "c_build.h"

#include <string.h>

void wasmicc_c_append(char *dst, size_t cap, const char *src)
{
    size_t len = strlen(dst), n = strlen(src);
    if (len + 1u >= cap) return;
    if (n > cap - 1u - len) n = cap - 1u - len;
    memcpy(dst + len, src, n);
    dst[len + n] = '\0';
}

static void append_count(char *dst, size_t cap, size_t n)
{
    char digits[24];
    size_t i = sizeof digits - 1u;
    digits[i] = '\0';
    do {
        digits[--i] = (char)('0' + n % 10u);
        n /= 10u;
    } while (n > 0u);
    wasmicc_c_append(dst, cap, digits + i);
}

static void report(wasmicc_diag_list *diags, wasmicc_span span, const char *msg, const char *fix)
{
    if (diags != NULL) wasmicc_diag_add(diags, WASMICC_DIAG_ERROR, span, msg, fix);
}

static void warn(wasmicc_diag_list *diags, wasmicc_span span, const char *msg, const char *fix)
{
    if (diags != NULL) wasmicc_diag_add(diags, WASMICC_DIAG_WARNING, span, msg, fix);
}

/* Reports text about the variable, member or function that e names, or about unnamed when e has no name. */
static void report_name(wasmicc_diag_list *diags, wasmicc_diag_severity severity, wasmicc_span span, const wasmicc_c_expr *e,
    const char *unnamed, const char *text)
{
    const char *name = e->kind == WASMICC_CEXPR_IDENT ? e->as.ident.sym->name
        : e->kind == WASMICC_CEXPR_MEMBER ? e->as.member.field->name : NULL;
    char msg[200] = "'";
    if (name == NULL) msg[0] = '\0';
    wasmicc_c_append(msg, sizeof msg, name != NULL ? name : unnamed);
    wasmicc_c_append(msg, sizeof msg, name != NULL ? "' " : " ");
    wasmicc_c_append(msg, sizeof msg, text);
    if (diags != NULL) wasmicc_diag_add(diags, severity, span, msg, NULL);
}

static int is_number(const wasmicc_c_type *ty)
{
    return wasmicc_c_type_is_int(ty) || wasmicc_c_type_is_float(ty);
}

/* Says whether a value of this type is an address: a pointer, or an array or function that becomes one. */
static int is_address(const wasmicc_c_type *ty)
{
    return ty->kind == WASMICC_CTYPE_PTR || ty->kind == WASMICC_CTYPE_ARRAY || ty->kind == WASMICC_CTYPE_FUNC;
}

/* Says whether an operator works on operands of these types. */
static int operands_fit(wasmicc_c_binop op, const wasmicc_c_type *l, const wasmicc_c_type *r)
{
    const int lp = is_address(l), rp = is_address(r);
    const int numbers = is_number(l) && is_number(r);
    const int ints = wasmicc_c_type_is_int(l) && wasmicc_c_type_is_int(r);
    if (l->kind == WASMICC_CTYPE_V128 || r->kind == WASMICC_CTYPE_V128) return 1; /* the parser reports these */
    switch (op) {
    case WASMICC_CBIN_COMMA:
    case WASMICC_CBIN_ASSIGN: return 1;
    case WASMICC_CBIN_ADD_ASSIGN:
    case WASMICC_CBIN_SUB_ASSIGN: return numbers || (lp && wasmicc_c_type_is_int(r));
    case WASMICC_CBIN_ADD: return numbers || (lp && wasmicc_c_type_is_int(r)) || (rp && wasmicc_c_type_is_int(l));
    case WASMICC_CBIN_SUB: return numbers || (lp && (rp || wasmicc_c_type_is_int(r)));
    case WASMICC_CBIN_MUL:
    case WASMICC_CBIN_DIV:
    case WASMICC_CBIN_MUL_ASSIGN:
    case WASMICC_CBIN_DIV_ASSIGN: return numbers;
    case WASMICC_CBIN_LT:
    case WASMICC_CBIN_LE:
    case WASMICC_CBIN_GT:
    case WASMICC_CBIN_GE:
    case WASMICC_CBIN_EQ:
    case WASMICC_CBIN_NE:
        return numbers || (lp && (rp || wasmicc_c_type_is_int(r))) || (rp && wasmicc_c_type_is_int(l));
    case WASMICC_CBIN_LOGAND:
    case WASMICC_CBIN_LOGOR: return (lp || is_number(l)) && (rp || is_number(r));
    default: return ints;
    }
}

/* Says whether an error inside e was reported already, so that its type means nothing. */
static int is_broken(const wasmicc_c_expr *e)
{
    if (e == NULL || e->type == NULL) return 1;
    switch (e->kind) {
    case WASMICC_CEXPR_IDENT: return e->as.ident.sym == NULL;
    case WASMICC_CEXPR_MEMBER: return e->as.member.field == NULL || is_broken(e->as.member.base);
    case WASMICC_CEXPR_UNARY: return is_broken(e->as.unary.operand);
    case WASMICC_CEXPR_INDEX: return is_broken(e->as.index_op.base);
    case WASMICC_CEXPR_CALL: return is_broken(e->as.call.callee);
    case WASMICC_CEXPR_BINARY:
        if (e->as.binary.lhs->type == NULL || e->as.binary.rhs->type == NULL) return 1;
        return !operands_fit(e->as.binary.op, e->as.binary.lhs->type, e->as.binary.rhs->type);
    case WASMICC_CEXPR_TERNARY: return is_broken(e->as.ternary.then_expr) || is_broken(e->as.ternary.else_expr);
    default: return 0;
    }
}

static int is_record(const wasmicc_c_type *ty)
{
    return ty->kind == WASMICC_CTYPE_STRUCT || ty->kind == WASMICC_CTYPE_UNION;
}

/* The type of the object e names, also after an array in it became a pointer; NULL when e names none. */
static const wasmicc_c_type *object_type(const wasmicc_c_expr *e)
{
    const wasmicc_c_expr *ptr;
    switch (e->kind) {
    case WASMICC_CEXPR_IDENT: return e->as.ident.sym != NULL ? e->as.ident.sym->type : NULL;
    case WASMICC_CEXPR_MEMBER: return e->as.member.field != NULL ? e->as.member.field->type : NULL;
    case WASMICC_CEXPR_INDEX: ptr = e->as.index_op.base; break;
    case WASMICC_CEXPR_UNARY:
        if (e->as.unary.op != WASMICC_CUNOP_DEREF) return NULL;
        ptr = e->as.unary.operand;
        break;
    default: return NULL;
    }
    return ptr->type != NULL && ptr->type->kind == WASMICC_CTYPE_PTR ? ptr->type->pointee : NULL;
}

/* Says whether the pointer e points into something const. */
static int points_to_const(const wasmicc_c_expr *e)
{
    const wasmicc_c_type *obj = object_type(e);
    if (e->type != NULL && e->type->kind == WASMICC_CTYPE_PTR && e->type->pointee_const) return 1;
    return obj != NULL && obj->kind == WASMICC_CTYPE_ARRAY && wasmicc_c_is_const(e);
}

int wasmicc_c_is_const(const wasmicc_c_expr *e)
{
    const wasmicc_c_type *obj = object_type(e);
    if (obj != NULL && obj->kind == WASMICC_CTYPE_ARRAY && obj->pointee_const) return 1;
    switch (e->kind) {
    case WASMICC_CEXPR_IDENT:
        return e->as.ident.sym != NULL && (e->as.ident.sym->is_const || e->as.ident.sym->is_constexpr);
    case WASMICC_CEXPR_MEMBER:
        if (e->as.member.field != NULL && e->as.member.field->is_const) return 1;
        return e->as.member.is_arrow ? points_to_const(e->as.member.base) : wasmicc_c_is_const(e->as.member.base);
    case WASMICC_CEXPR_INDEX: return points_to_const(e->as.index_op.base);
    case WASMICC_CEXPR_UNARY: return e->as.unary.op == WASMICC_CUNOP_DEREF && points_to_const(e->as.unary.operand);
    default: return 0;
    }
}

/* Says whether a struct or union has a const member, so that it cannot be assigned as a whole. */
static int has_const_member(const wasmicc_c_type *ty)
{
    size_t i;
    if (ty->kind == WASMICC_CTYPE_ARRAY) return ty->pointee_const || has_const_member(ty->elem);
    if (!is_record(ty)) return 0;
    for (i = 0u; i < ty->field_count; ++i) {
        if (ty->fields[i].is_const || has_const_member(ty->fields[i].type)) return 1;
    }
    return 0;
}

/* Says whether e names an object, which an assignment needs on its left. */
static int is_lvalue(const wasmicc_c_expr *e)
{
    switch (e->kind) {
    case WASMICC_CEXPR_IDENT:
    case WASMICC_CEXPR_INDEX:
    case WASMICC_CEXPR_COMPOUND_LIT: return 1;
    case WASMICC_CEXPR_UNARY: return e->as.unary.op == WASMICC_CUNOP_DEREF;
    case WASMICC_CEXPR_MEMBER: return e->as.member.is_arrow || is_lvalue(e->as.member.base);
    default: return 0;
    }
}

/* Checks that the object e names can be changed. Returns 0 after an error. */
static int check_changeable(wasmicc_diag_list *diags, const wasmicc_c_expr *e, wasmicc_span span)
{
    const wasmicc_c_type *obj = object_type(e);
    if (!is_lvalue(e)) {
        report(diags, span, "only a variable or another object in memory can be changed, not a value", NULL);
        return 0;
    }
    if (obj != NULL && (obj->kind == WASMICC_CTYPE_ARRAY || obj->kind == WASMICC_CTYPE_FUNC)) {
        report(diags, span, obj->kind == WASMICC_CTYPE_ARRAY ? "an array cannot be assigned to as a whole" : "a function cannot be assigned to",
            obj->kind == WASMICC_CTYPE_ARRAY ? "copy it with memcpy or strcpy" : NULL);
        return 0;
    }
    if (!wasmicc_c_is_const(e) && !has_const_member(e->type)) return 1;
    report_name(diags, WASMICC_DIAG_ERROR, span, e, "this", wasmicc_c_is_const(e) ? "is const, so it cannot be changed"
                                                          : "has a const member, so it cannot be changed as a whole");
    return 0;
}

/* Says whether a pointer to a may be used as a pointer to b. Types that differ only in sign may. */
static int is_same_target(const wasmicc_c_type *a, const wasmicc_c_type *b)
{
    size_t i;
    if (a == NULL || b == NULL || a == b) return 1;
    if (wasmicc_c_type_is_int(a) && wasmicc_c_type_is_int(b)) return a->kind / 2 == b->kind / 2; /* each signed kind is even, and its unsigned one follows */
    if (a->kind != b->kind) return 0;
    switch (a->kind) {
    case WASMICC_CTYPE_PTR: return is_same_target(a->pointee, b->pointee);
    case WASMICC_CTYPE_ARRAY:
        return (a->array_len == b->array_len || a->array_len == 0u || b->array_len == 0u) && is_same_target(a->elem, b->elem);
    case WASMICC_CTYPE_FUNC:
        if (!is_same_target(a->ret, b->ret)) return 0;
        if (a->is_unproto || b->is_unproto || a->is_loose || b->is_loose) return 1;
        if (a->param_count != b->param_count || a->is_variadic != b->is_variadic) return 0;
        for (i = 0u; i < a->param_count; ++i) {
            if (!is_same_target(a->params[i], b->params[i])) return 0;
        }
        return 1;
    case WASMICC_CTYPE_STRUCT:
    case WASMICC_CTYPE_UNION:
        return wasmicc_c_type_equal(a, b) || (a->tag != NULL && b->tag != NULL && a->fields == b->fields && strcmp(a->tag, b->tag) == 0);
    default: return 1;
    }
}

/* Checks a pointer that becomes another pointer. */
static void check_pointers(wasmicc_diag_list *diags, const wasmicc_c_type *to, const wasmicc_c_expr *from)
{
    const wasmicc_c_type *want = to->pointee;
    const wasmicc_c_type *have = from->type->kind == WASMICC_CTYPE_FUNC ? from->type : from->type->pointee;
    int64_t value;
    if (want == NULL || have == NULL) return;
    if (from->type->kind == WASMICC_CTYPE_PTR && from->type->pointee_const && !to->pointee_const &&
        want->kind != WASMICC_CTYPE_ARRAY && want->kind != WASMICC_CTYPE_FUNC) {
        warn(diags, from->span, "this pointer is to something const, but the new one may change it", "make the new pointer point to const");
        return;
    }
    if (want->kind == WASMICC_CTYPE_VOID || have->kind == WASMICC_CTYPE_VOID || is_same_target(want, have)) return;
    if (from->kind == WASMICC_CEXPR_INT_LIT && wasmicc_c_eval_int(from, &value) && value == 0) return;
    warn(diags, from->span, "these pointers point to different types", "write a cast if this is meant");
}

void wasmicc_c_check_convert(wasmicc_diag_list *diags, const wasmicc_c_type *to, const wasmicc_c_expr *from)
{
    const wasmicc_c_type *ty = from != NULL ? from->type : NULL;
    int64_t value = 1;
    if (to == NULL || is_broken(from)) return;
    if (ty->kind == WASMICC_CTYPE_VOID) {
        report(diags, from->span, "this gives no value, because its type is void", NULL);
    } else if (is_record(to) || is_record(ty)) {
        if (wasmicc_c_type_equal(to, ty) || (to->kind == ty->kind && to->fields == NULL && ty->fields == NULL)) return;
        report(diags, from->span, is_record(to) && is_record(ty) ? "these are two different struct or union types"
            : is_record(ty) ? "a struct or union does not convert to a number or a pointer"
            : "a number or a pointer does not convert to a struct or union", NULL);
    } else if (to->kind == WASMICC_CTYPE_V128 || ty->kind == WASMICC_CTYPE_V128) {
        if (to->kind != ty->kind) report(diags, from->span, "a v128 converts only to a v128", "use a function of wasm_simd128.h, such as wasm_i32x4_splat");
    } else if (to->kind == WASMICC_CTYPE_PTR) {
        if (is_address(ty)) check_pointers(diags, to, from);
        else if (!wasmicc_c_type_is_int(ty) || !wasmicc_c_eval_int(from, &value) || value != 0) {
            report(diags, from->span, "a number does not convert to a pointer", "write a cast if this is meant");
        }
    } else if (is_number(to) && to->kind != WASMICC_CTYPE_BOOL && is_address(ty)) {
        report(diags, from->span, "a pointer does not convert to a number",
            ty->kind == WASMICC_CTYPE_PTR && ty->pointee != NULL && is_number(ty->pointee)
                ? "write '*' in front to use the value it points to" : "write a cast if this is meant");
    }
}

void wasmicc_c_check_condition(wasmicc_diag_list *diags, const wasmicc_c_expr *cond)
{
    if (is_broken(cond) || is_number(cond->type) || is_address(cond->type) || cond->type->kind == WASMICC_CTYPE_V128) return;
    report(diags, cond->span, "a condition must be a number or a pointer", NULL);
}

static void check_binary(wasmicc_diag_list *diags, const wasmicc_c_expr *e)
{
    const wasmicc_c_expr *l = e->as.binary.lhs, *r = e->as.binary.rhs;
    const wasmicc_c_binop op = e->as.binary.op;
    const int is_assign = op >= WASMICC_CBIN_ASSIGN && op <= WASMICC_CBIN_OR_ASSIGN;
    int64_t value = 0;
    if (op == WASMICC_CBIN_COMMA || is_broken(l) || is_broken(r)) return;
    if (is_assign && !check_changeable(diags, l, e->span)) return;
    if (op == WASMICC_CBIN_ASSIGN) {
        wasmicc_c_check_convert(diags, l->type, r);
        return;
    }
    if (!operands_fit(op, l->type, r->type)) {
        report(diags, e->span, "this operator does not work on values of these types", NULL);
    } else if (op >= WASMICC_CBIN_LT && op <= WASMICC_CBIN_NE && is_address(l->type) != is_address(r->type)) {
        const wasmicc_c_expr *number = is_address(l->type) ? r : l;
        if (!wasmicc_c_eval_int(number, &value) || value != 0) {
            warn(diags, e->span, "this compares a pointer with a number", "write a cast if this is meant");
        }
    }
}

static void check_unary(wasmicc_diag_list *diags, const wasmicc_c_expr *e)
{
    const wasmicc_c_expr *v = e->as.unary.operand;
    int fits = 1;
    if (is_broken(v) || v->type->kind == WASMICC_CTYPE_V128) return;
    switch (e->as.unary.op) {
    case WASMICC_CUNOP_POS:
    case WASMICC_CUNOP_NEG: fits = is_number(v->type); break;
    case WASMICC_CUNOP_BITNOT: fits = wasmicc_c_type_is_int(v->type); break;
    case WASMICC_CUNOP_NOT: fits = is_number(v->type) || is_address(v->type); break;
    case WASMICC_CUNOP_PRE_INC:
    case WASMICC_CUNOP_PRE_DEC:
    case WASMICC_CUNOP_POST_INC:
    case WASMICC_CUNOP_POST_DEC:
        if (!check_changeable(diags, v, e->span)) return;
        fits = is_number(v->type) || is_address(v->type);
        break;
    default: break;
    }
    if (!fits) report(diags, e->span, "this operator does not work on a value of this type", NULL);
}

void wasmicc_c_check_operator(wasmicc_diag_list *diags, const wasmicc_c_expr *e)
{
    if (e->kind == WASMICC_CEXPR_UNARY) check_unary(diags, e);
    else if (e->kind == WASMICC_CEXPR_BINARY) check_binary(diags, e);
}

/* Reports a call with too many or too few arguments; only a warning when the function has no prototype. */
static void report_count(wasmicc_diag_list *diags, const wasmicc_c_expr *call, const wasmicc_c_type *fty)
{
    const size_t want = fty->param_count;
    char msg[100] = "takes no arguments";
    if (want > 0u) {
        msg[0] = '\0';
        wasmicc_c_append(msg, sizeof msg, fty->is_variadic ? "needs at least " : "needs ");
        append_count(msg, sizeof msg, want);
        wasmicc_c_append(msg, sizeof msg, want == 1u ? " argument, not " : " arguments, not ");
        append_count(msg, sizeof msg, call->as.call.arg_count);
    }
    report_name(diags, fty->is_loose ? WASMICC_DIAG_WARNING : WASMICC_DIAG_ERROR, call->span, call->as.call.callee, "this function", msg);
}

void wasmicc_c_check_call(wasmicc_diag_list *diags, const wasmicc_c_expr *call)
{
    const wasmicc_c_expr *callee = call->as.call.callee;
    const size_t given = call->as.call.arg_count;
    const wasmicc_c_type *fty;
    size_t i;
    if (is_broken(callee)) return;
    fty = callee->type->kind == WASMICC_CTYPE_PTR ? callee->type->pointee : callee->type;
    if (fty == NULL || fty->kind != WASMICC_CTYPE_FUNC) {
        report_name(diags, WASMICC_DIAG_ERROR, call->span, callee, "this", "is not a function, so it cannot be called");
        return;
    }
    if (!fty->is_unproto && (given < fty->param_count || (given > fty->param_count && !fty->is_variadic))) {
        report_count(diags, call, fty);
        return;
    }
    for (i = 0u; i < given; ++i) {
        const wasmicc_c_expr *arg = call->as.call.args[i];
        const int is_checked = !fty->is_unproto && !fty->is_loose && i < fty->param_count;
        if (arg != NULL) wasmicc_c_check_convert(diags, is_checked ? fty->params[i] : arg->type, arg);
    }
}
