#include "cpp_elab.h"
#include "c_build.h"
#include "c_parser.h"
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

/* What the conversion of one function needs. */
typedef struct elab_ctx {
    wasmicc_arena *arena;
    wasmicc_diag_list *diags;
    wasmicc_c_sym *ret_sym; /* points to the object a function returns, else NULL */
    const wasmicc_source_mgr *src;
    wasmicc_c_sym *call_place; /* the library's variable for the place of a call of operator[], else NULL */
} elab_ctx;

/* Says whether a parameter is the caller's own temporary, which must not be copied bit by bit. */
static int is_param_by_address(const wasmicc_cx_sym *sym)
{
    return sym->kind == WASMICC_CXSYM_PARAM && cx_type_is_nontrivial(sym->type);
}

static const char *cx_join_in(wasmicc_arena *arena, const char *a, const char *b)
{
    const size_t an = strlen(a), bn = strlen(b);
    char *s = (char *)wasmicc_arena_alloc(arena, an + bn + 1u);
    memcpy(s, a, an);
    memcpy(s + an, b, bn + 1u);
    return s;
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
    if (is_param_by_address(sym)) cty = wasmicc_c_type_ptr(arena, cty);

    cs =wasmicc_c_new_sym(arena, cname, cty, cx_sym_kind_to_c(sym->kind), sym->span);
    if (cs == NULL) return NULL;
    cs->is_static = sym->is_static;
    cs->is_extern = sym->is_extern;
    cs->is_weak = (!sym->is_static && sym->is_inline) ? 1 : 0;
    cs->is_noreturn = sym->is_noreturn;
    cs->is_internal = cname != NULL && cname[0] == '_';
    cs->is_constexpr = sym->is_constexpr;
    cs->has_const_int = sym->has_const_int;
    cs->const_int_val = sym->const_int_val;
    cs->enum_val = sym->enum_val;
    cs->explicit_align = sym->explicit_align;
    sym->c_sym = cs;
    if (sym->debug_type != NULL) {
        const int by_address = is_param_by_address(sym);
        cs->type_text = by_address ? cx_join_in(arena, sym->debug_type, " &") : sym->debug_type;
        if (by_address || strcmp(sym->name, "this") == 0) cs->addr_taken = 1; /* keeps it in memory, where tools can see it */
    }
    return cs;
}

static wasmicc_c_expr *build_expr(elab_ctx *ec, const wasmicc_cx_expr *e);
static wasmicc_c_expr *elab_expr(elab_ctx *ec, const wasmicc_cx_expr *e);
static wasmicc_c_stmt *expr_stmt(elab_ctx *ec, wasmicc_c_expr *e, wasmicc_span sp);
static int is_record(const wasmicc_cx_type *t);
static wasmicc_c_stmt *elab_stmt(elab_ctx *ec, const wasmicc_cx_stmt *s);

static wasmicc_cx_expr *ret_slot(elab_ctx *ec, const wasmicc_cx_type *type, wasmicc_span sp)
{
    wasmicc_cx_expr *e = (wasmicc_cx_expr *)wasmicc_arena_calloc(ec->arena, 1u, sizeof(wasmicc_cx_expr));
    e->kind = WASMICC_CXEXPR_RET_SLOT;
    e->type = type;
    e->span = sp;
    return e;
}

static wasmicc_cx_expr *sym_ref(elab_ctx *ec, wasmicc_cx_sym *sym, wasmicc_span sp)
{
    wasmicc_cx_expr *e = (wasmicc_cx_expr *)wasmicc_arena_calloc(ec->arena, 1u, sizeof(wasmicc_cx_expr));
    e->kind = WASMICC_CXEXPR_IDENT;
    e->as.ident.sym = sym;
    e->type = sym->type;
    e->span = sp;
    return e;
}

/* Follows temporaries and results to the object they are built in. */
static const wasmicc_cx_expr *final_home(elab_ctx *ec, const wasmicc_cx_expr *e)
{
    while (e != NULL && e->kind == WASMICC_CXEXPR_IDENT) {
        const wasmicc_cx_sym *sym = e->as.ident.sym;
        if (sym == NULL) break;
        if (sym->nrvo > 0) return ret_slot(ec, sym->type, e->span);
        if (sym->home == NULL) break;
        e = sym->home;
    }
    return e;
}

static int same_object(const wasmicc_cx_expr *a, const wasmicc_cx_expr *b)
{
    if (a == b) return 1;
    if (a == NULL || b == NULL || a->kind != b->kind) return 0;
    if (a->kind == WASMICC_CXEXPR_RET_SLOT) return 1;
    return a->kind == WASMICC_CXEXPR_IDENT && a->as.ident.sym == b->as.ident.sym;
}

static wasmicc_c_expr *address_of(elab_ctx *ec, wasmicc_c_expr *obj, wasmicc_span sp)
{
    const char *err = NULL;
    return wasmicc_c_build_unary(ec->arena, WASMICC_CUNOP_ADDR, obj, sp, &err);
}

/* Says whether evaluating e earlier or later than other code makes no difference. */
static int is_steady(const wasmicc_cx_expr *e, int as_place)
{
    switch (e->kind) {
    case WASMICC_CXEXPR_INT_LIT:
    case WASMICC_CXEXPR_FLOAT_LIT:
    case WASMICC_CXEXPR_STR_LIT:
    case WASMICC_CXEXPR_SIZEOF_TYPE:
    case WASMICC_CXEXPR_SIZEOF_EXPR:
        return 1;
    case WASMICC_CXEXPR_IDENT:
        return as_place && !wasmicc_cx_type_is_ref(e->type);
    case WASMICC_CXEXPR_MEMBER:
        return as_place && !e->as.member.is_arrow && is_steady(e->as.member.base, 1);
    case WASMICC_CXEXPR_UNARY:
        return e->as.unary.op == WASMICC_CUNOP_ADDR && is_steady(e->as.unary.operand, 1);
    case WASMICC_CXEXPR_CAST:
        return !as_place && is_steady(e->as.cast.expr, 0);
    default:
        return 0;
    }
}

/* Says whether evaluating e only reads values. */
static int only_reads(const wasmicc_cx_expr *e)
{
    switch (e->kind) {
    case WASMICC_CXEXPR_INT_LIT:
    case WASMICC_CXEXPR_FLOAT_LIT:
    case WASMICC_CXEXPR_STR_LIT:
    case WASMICC_CXEXPR_SIZEOF_TYPE:
    case WASMICC_CXEXPR_SIZEOF_EXPR:
    case WASMICC_CXEXPR_IDENT:
        return 1;
    case WASMICC_CXEXPR_MEMBER:
        return only_reads(e->as.member.base);
    case WASMICC_CXEXPR_INDEX:
        return only_reads(e->as.index_op.base) && only_reads(e->as.index_op.index);
    case WASMICC_CXEXPR_CAST:
        return only_reads(e->as.cast.expr);
    case WASMICC_CXEXPR_TERNARY:
        return only_reads(e->as.ternary.cond) && only_reads(e->as.ternary.then_expr) && only_reads(e->as.ternary.else_expr);
    case WASMICC_CXEXPR_UNARY:
        return e->as.unary.op != WASMICC_CUNOP_PRE_INC && e->as.unary.op != WASMICC_CUNOP_PRE_DEC &&
               e->as.unary.op != WASMICC_CUNOP_POST_INC && e->as.unary.op != WASMICC_CUNOP_POST_DEC &&
               only_reads(e->as.unary.operand);
    case WASMICC_CXEXPR_BINARY:
        return !cx_is_assign(e->as.binary.op) && only_reads(e->as.binary.lhs) && only_reads(e->as.binary.rhs);
    default:
        return 0;
    }
}

/* Says whether the right side of an assignment has to be kept while the left side is evaluated. */
static int needs_right_first(const wasmicc_cx_expr *e, const wasmicc_cx_expr *l, const wasmicc_cx_expr *r, int as_place)
{
    int reads_left = e->kind == WASMICC_CXEXPR_BINARY && e->as.binary.op != WASMICC_CBIN_ASSIGN;
    if (!e->right_first || is_steady(r, 0) || (!reads_left && is_steady(l, as_place))) return 0;
    return !only_reads(l) || !only_reads(r);
}

/* Moves *io_right into a variable that stmts declares; a class value is kept by its address. */
static wasmicc_c_stmt **keep_right(elab_ctx *ec, wasmicc_c_expr **io_right, wasmicc_span sp)
{
    wasmicc_c_stmt **stmts = (wasmicc_c_stmt **)wasmicc_arena_alloc(ec->arena, sizeof(wasmicc_c_stmt *));
    wasmicc_c_expr *right = wasmicc_c_decay(ec->arena, *io_right);
    int by_address = right->type->kind == WASMICC_CTYPE_STRUCT || right->type->kind == WASMICC_CTYPE_UNION;
    const char *err = NULL;
    wasmicc_c_sym *kept;
    if (by_address) right = address_of(ec, right, sp);
    kept = wasmicc_c_new_sym(ec->arena, "_right", right->type, WASMICC_CSYM_LOCAL, sp);
    stmts[0] = wasmicc_c_new_stmt(ec->arena, WASMICC_CSTMT_VAR_DECL, sp);
    stmts[0]->as.var_decl.sym = kept;
    stmts[0]->as.var_decl.init = right;
    *io_right = wasmicc_c_build_ident(ec->arena, kept, sp);
    if (by_address) *io_right = wasmicc_c_build_unary(ec->arena, WASMICC_CUNOP_DEREF, *io_right, sp, &err);
    return stmts;
}

/* Says whether a place is a bit-field. */
int cx_is_bits(const wasmicc_cx_expr *place)
{
    const wasmicc_cx_type *rec;
    const wasmicc_c_field *f;
    if (place->kind != WASMICC_CXEXPR_MEMBER || place->as.member.field_name == NULL) return 0;
    rec = wasmicc_cx_type_strip_ref(place->as.member.base->type);
    if (place->as.member.is_arrow && rec != NULL) rec = rec->pointee;
    f = rec != NULL && is_record(rec) ? wasmicc_c_type_find_field(rec->c_type, place->as.member.field_name) : NULL;
    return f != NULL && f->is_bitfield;
}

/* Builds ++, -- and assignments whose value C lowering would not wrap to the type; NULL for all others. */
static wasmicc_c_expr *elab_change(elab_ctx *ec, const wasmicc_cx_expr *e, int wants_value)
{
    const int is_step = e->kind == WASMICC_CXEXPR_UNARY;
    const wasmicc_cx_expr *target = is_step ? e->as.unary.operand : e->as.binary.lhs;
    const int is_post = is_step && (e->as.unary.op == WASMICC_CUNOP_POST_INC || e->as.unary.op == WASMICC_CUNOP_POST_DEC);
    const int is_inc = is_step && (e->as.unary.op == WASMICC_CUNOP_PRE_INC || e->as.unary.op == WASMICC_CUNOP_POST_INC);
    wasmicc_c_expr *place, *right, *value;
    wasmicc_c_stmt **stmts;
    wasmicc_c_binop op;
    size_t n = 0u;
    if (is_step) {
        if (!is_inc && !is_post && e->as.unary.op != WASMICC_CUNOP_PRE_DEC) return NULL;
        if (!wasmicc_cx_type_is_int(target->type) || target->type->c_type->size >= 4u || cx_is_bits(target)) return NULL;
    } else if (!wants_value || !cx_is_assign(e->as.binary.op) || !cx_is_bits(target)) {
        return NULL;
    }
    place = elab_expr(ec, target);
    op = !is_step ? e->as.binary.op : is_inc ? WASMICC_CBIN_ADD_ASSIGN : WASMICC_CBIN_SUB_ASSIGN;
    right = is_step ? wasmicc_c_build_int(ec->arena, 1, wasmicc_c_type_prim(WASMICC_CTYPE_INT), e->span)
                    : elab_expr(ec, e->as.binary.rhs);
    if (is_step && (!is_post || !wants_value)) return wasmicc_c_build_binary(ec->arena, op, place, right, e->span);
    stmts = (wasmicc_c_stmt **)wasmicc_arena_alloc(ec->arena, 3u * sizeof(wasmicc_c_stmt *));
    if (!is_step && !is_steady(e->as.binary.rhs, 0)) stmts[n++] = keep_right(ec, &right, e->span)[0];
    if (!is_steady(target, 1)) {
        const char *err = NULL;
        wasmicc_c_expr *at;
        if (is_step) {
            at = address_of(ec, place, e->span);
            stmts[n++] = keep_right(ec, &at, e->span)[0];
            place = wasmicc_c_build_unary(ec->arena, WASMICC_CUNOP_DEREF, at, e->span, &err);
        } else {
            stmts[n++] = keep_right(ec, &place->as.member.base, e->span)[0];
        }
    }
    value = place;
    if (is_post) stmts[n++] = keep_right(ec, &value, e->span)[0];
    stmts[n++] = expr_stmt(ec, wasmicc_c_build_binary(ec->arena, op, place, right, e->span), e->span);
    return wasmicc_c_build_stmt_expr(ec->arena, stmts, n, value, e->span);
}

static int may_change(const wasmicc_cx_expr *e)
{
    return e->kind == WASMICC_CXEXPR_UNARY || e->kind == WASMICC_CXEXPR_BINARY;
}

/* Builds an expression whose value is not used. */
static wasmicc_c_expr *elab_effect(elab_ctx *ec, const wasmicc_cx_expr *e)
{
    wasmicc_c_expr *change = e != NULL && may_change(e) ? elab_change(ec, e, 0) : NULL;
    return change != NULL ? change : build_expr(ec, e);
}

/* Builds an expression whose value is used. */
static wasmicc_c_expr *elab_expr(elab_ctx *ec, const wasmicc_cx_expr *e)
{
    wasmicc_c_expr *change = e != NULL && may_change(e) ? elab_change(ec, e, 1) : NULL;
    return change != NULL ? change : build_expr(ec, e);
}

/* The text for a place, "main.cpp:12:5"; a null pointer for one inside the library. The last 12 bytes hold the column and the first 12 the line. */
static wasmicc_c_expr *place_text(elab_ctx *ec, wasmicc_span sp)
{
    const wasmicc_cx_type *chars;
    const char *text;
    char digits[24];
    size_t at = sizeof(digits), len;
    wasmicc_loc loc;
    uint32_t v;
    if (wasmicc_source_is_library(ec->src, sp)) return wasmicc_c_build_int(ec->arena, 0, ec->call_place->type, sp);
    loc = wasmicc_source_locate(ec->src, sp);
    digits[--at] = '\0';
    for (v = loc.col; at > 12u; v /= 10u) {
        digits[--at] = (char)('0' + v % 10u);
        if (v < 10u) break;
    }
    digits[--at] = ':';
    for (v = loc.line; at > 1u; v /= 10u) {
        digits[--at] = (char)('0' + v % 10u);
        if (v < 10u) break;
    }
    digits[--at] = ':';
    text = cx_join_in(ec->arena, loc.filename != NULL ? loc.filename : "?", digits + at);
    len = strlen(text) + 1u;
    chars = wasmicc_cx_type_array(ec->arena, wasmicc_cx_type_prim(WASMICC_CX_CHAR), (uint32_t)len);
    return wasmicc_c_decay(ec->arena, wasmicc_c_build_string(ec->arena, text, len, chars->c_type, sp));
}

/* Says whether e calls an operator[] of the library that takes a number. */
static int is_library_index(elab_ctx *ec, const wasmicc_cx_expr *e)
{
    const wasmicc_cx_expr *callee = e->as.call.callee;
    const wasmicc_cx_sym *fn = callee != NULL && callee->kind == WASMICC_CXEXPR_IDENT ? callee->as.ident.sym : NULL;
    return ec->call_place != NULL && fn != NULL && fn->name != NULL && strcmp(fn->name, "operator[]") == 0 &&
        e->as.call.arg_count == 2u && fn->type->param_count > 0u &&
        fn->type->params[fn->type->param_count - 1u]->kind == WASMICC_CX_ULONG &&
        wasmicc_source_is_library(ec->src, fn->span);
}

/* Makes *io_index store the place of the call once its own value is known. */
static void note_call_place(elab_ctx *ec, wasmicc_c_expr **io_index, wasmicc_span sp)
{
    wasmicc_c_stmt **kept = keep_right(ec, io_index, sp);
    wasmicc_c_stmt **stmts = (wasmicc_c_stmt **)wasmicc_arena_alloc(ec->arena, 2u * sizeof(wasmicc_c_stmt *));
    stmts[0] = kept[0];
    stmts[1] = expr_stmt(ec, wasmicc_c_build_binary(
        ec->arena, WASMICC_CBIN_ASSIGN, wasmicc_c_build_ident(ec->arena, ec->call_place, sp), place_text(ec, sp), sp), sp);
    *io_index = wasmicc_c_build_stmt_expr(ec->arena, stmts, 2u, *io_index, sp);
}

/* Builds a call; result is the address where a returned class goes, else NULL. */
static wasmicc_c_expr *elab_call(elab_ctx *ec, const wasmicc_cx_expr *e, wasmicc_c_expr *result)
{
    size_t slot = result != NULL ? 1u : 0u, n = e->as.call.arg_count, i;
    wasmicc_c_expr *callee = elab_expr(ec, e->as.call.callee);
    wasmicc_c_expr **args = NULL;
    if (n == 2u && slot == 0u && needs_right_first(e, e->as.call.args[0], e->as.call.args[1], 0)) {
        wasmicc_c_stmt **stmts;
        args = (wasmicc_c_expr **)wasmicc_arena_alloc(ec->arena, 2u * sizeof(wasmicc_c_expr *));
        args[1] = elab_expr(ec, e->as.call.args[1]);
        stmts = keep_right(ec, &args[1], e->span);
        args[0] = elab_expr(ec, e->as.call.args[0]);
        return wasmicc_c_build_stmt_expr(
            ec->arena, stmts, 1u, wasmicc_c_build_call(ec->arena, callee, args, 2u, e->span), e->span);
    }
    if (n + slot > 0u) {
        args = (wasmicc_c_expr **)wasmicc_arena_alloc(ec->arena, (n + slot) * sizeof(wasmicc_c_expr *));
        if (result != NULL) args[0] = result;
        for (i = 0u; i < n; ++i) args[i + slot] = elab_expr(ec, e->as.call.args[i]);
        if (is_library_index(ec, e)) note_call_place(ec, &args[slot + 1u], e->span);
    }
    return wasmicc_c_build_call(ec->arena, callee, args, n + slot, e->span);
}

static wasmicc_c_stmt *expr_stmt(elab_ctx *ec, wasmicc_c_expr *e, wasmicc_span sp)
{
    wasmicc_c_stmt *s = wasmicc_c_new_stmt(ec->arena, WASMICC_CSTMT_EXPR, sp);
    s->as.expr_stmt.expr = e;
    return s;
}

static wasmicc_c_stmt *block_of(elab_ctx *ec, size_t count, wasmicc_span sp)
{
    wasmicc_c_stmt *s = wasmicc_c_new_stmt(ec->arena, WASMICC_CSTMT_BLOCK, sp);
    s->as.block.stmts = (wasmicc_c_stmt **)wasmicc_arena_alloc(ec->arena, count * sizeof(wasmicc_c_stmt *));
    s->as.block.count = count;
    return s;
}

static int is_record(const wasmicc_cx_type *t)
{
    return t != NULL && (t->kind == WASMICC_CX_STRUCT || t->kind == WASMICC_CX_UNION);
}

/* Stores the values of a list in dest. */
static wasmicc_c_stmt *elab_list_init(elab_ctx *ec, const wasmicc_cx_expr *dest, const wasmicc_cx_expr *list)
{
    wasmicc_c_expr *lit = wasmicc_c_new_expr(ec->arena, WASMICC_CEXPR_COMPOUND_LIT, list->span);
    const int is_zero = list->as.init_list.item_count == 0u; /* a large object of zeros does not fit on the stack */
    wasmicc_c_expr *copy = wasmicc_c_new_expr(
        ec->arena, is_zero ? WASMICC_CEXPR_BUILTIN_MEM_FILL : WASMICC_CEXPR_BUILTIN_MEM_COPY, list->span);
    lit->as.compound_lit.init = elab_expr(ec, list);
    lit->type = lit->as.compound_lit.init->type;
    lit->as.compound_lit.target_type = lit->type;
    copy->type = wasmicc_c_type_prim(WASMICC_CTYPE_VOID);
    copy->as.mem_op.dst = address_of(ec, elab_expr(ec, dest), list->span);
    copy->as.mem_op.src = is_zero ? wasmicc_c_build_int(ec->arena, 0, wasmicc_c_type_prim(WASMICC_CTYPE_INT), list->span) : lit;
    copy->as.mem_op.len = wasmicc_c_build_int(
        ec->arena, (int64_t)lit->type->size, wasmicc_c_type_prim(WASMICC_CTYPE_INT), list->span);
    return expr_stmt(ec, copy, list->span);
}

/* Builds the class value directly in dest, so that nothing is copied or moved. */
static wasmicc_c_stmt *elab_init(elab_ctx *ec, const wasmicc_cx_expr *dest, const wasmicc_cx_expr *value)
{
    wasmicc_c_stmt *s;
    wasmicc_span sp = value->span;
    size_t i;
    if (value->kind == WASMICC_CXEXPR_INIT_LIST) return elab_list_init(ec, dest, value);
    if (value->kind == WASMICC_CXEXPR_CALL && is_record(value->type)) {
        return expr_stmt(ec, elab_call(ec, value, address_of(ec, elab_expr(ec, dest), sp)), sp);
    }
    if (value->kind == WASMICC_CXEXPR_TERNARY) {
        s = wasmicc_c_new_stmt(ec->arena, WASMICC_CSTMT_IF, sp);
        s->as.if_stmt.cond = elab_expr(ec, value->as.ternary.cond);
        s->as.if_stmt.then_branch = elab_init(ec, dest, value->as.ternary.then_expr);
        s->as.if_stmt.else_branch = elab_init(ec, dest, value->as.ternary.else_expr);
        return s;
    }
    if (value->kind == WASMICC_CXEXPR_BINARY && value->as.binary.op == WASMICC_CBIN_COMMA) {
        s = block_of(ec, 2u, sp);
        s->as.block.stmts[0] = expr_stmt(ec, elab_effect(ec, value->as.binary.lhs), sp);
        s->as.block.stmts[1] = elab_init(ec, dest, value->as.binary.rhs);
        return s;
    }
    if (value->kind == WASMICC_CXEXPR_STMT_EXPR && value->as.stmt_expr.value != NULL) {
        const wasmicc_cx_expr *v = value->as.stmt_expr.value;
        size_t n = value->as.stmt_expr.count;
        if (v->kind == WASMICC_CXEXPR_IDENT && v->as.ident.sym->is_elided) v->as.ident.sym->home = dest;
        s = block_of(ec, n + 1u, sp);
        for (i = 0u; i < n; ++i) s->as.block.stmts[i] = elab_stmt(ec, value->as.stmt_expr.stmts[i]);
        s->as.block.stmts[n] = elab_init(ec, dest, v);
        return s;
    }
    if (same_object(final_home(ec, dest), final_home(ec, value))) {
        return wasmicc_c_new_stmt(ec->arena, WASMICC_CSTMT_EMPTY, sp);
    }
    return expr_stmt(ec, wasmicc_c_build_binary(
        ec->arena, WASMICC_CBIN_ASSIGN, elab_expr(ec, dest), elab_expr(ec, value), sp), sp);
}

/* Builds the address of a global or function plus a number of bytes, as static data can hold it. */
static wasmicc_c_expr *data_address(elab_ctx *ec, const wasmicc_cx_expr *name, uint32_t addend)
{
    const wasmicc_c_type *ch = wasmicc_c_type_prim(WASMICC_CTYPE_CHAR);
    wasmicc_c_expr *at = elab_expr(ec, name), *res = wasmicc_c_new_expr(ec->arena, WASMICC_CEXPR_UNARY, name->span);
    if (addend != 0u) {
        wasmicc_c_expr *byte = wasmicc_c_new_expr(ec->arena, WASMICC_CEXPR_INDEX, name->span);
        byte->type = ch;
        byte->as.index_op.base = at;
        byte->as.index_op.index = wasmicc_c_build_int(
            ec->arena, (int64_t)addend, wasmicc_c_type_prim(WASMICC_CTYPE_INT), name->span);
        at = byte;
    }
    res->type = wasmicc_c_type_ptr(ec->arena, ch);
    res->as.unary.op = WASMICC_CUNOP_ADDR;
    res->as.unary.operand = at;
    return res;
}

static void flatten_init_list(
    elab_ctx *ec,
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
            flatten_init_list(ec, src->value, off, out_items, out_cnt, out_cap);
        } else {
            if (*out_cnt == *out_cap) {
                size_t nc = *out_cap == 0u ? 16u : *out_cap * 2u;
                wasmicc_c_init_item *ni = (wasmicc_c_init_item *)wasmicc_arena_alloc(
                    ec->arena, nc * sizeof(wasmicc_c_init_item));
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
                dst->value = src->is_address ? data_address(ec, src->value, src->addend) : elab_expr(ec, src->value);
            }
        }
    }
}

/* Exempts a variable that gets its value in a way the warnings do not follow. */
static void no_warnings_for(wasmicc_c_expr *e)
{
    if (e != NULL && e->kind == WASMICC_CEXPR_IDENT && e->as.ident.sym != NULL) e->as.ident.sym->is_internal = 1;
}

static wasmicc_c_expr *build_expr(elab_ctx *ec, const wasmicc_cx_expr *e)
{
    wasmicc_arena *arena = ec->arena;
    wasmicc_diag_list *diags = ec->diags;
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
    case WASMICC_CXEXPR_IDENT: {
        const wasmicc_cx_expr *home = final_home(ec, e);
        if (home != e) return elab_expr(ec, home);
        res = wasmicc_c_build_ident(arena, elab_sym(arena, e->as.ident.sym), e->span);
        if (e->as.ident.sym == NULL || !is_param_by_address(e->as.ident.sym)) return res;
        return wasmicc_c_build_unary(arena, WASMICC_CUNOP_DEREF, res, e->span, &err);
    }
    case WASMICC_CXEXPR_UNARY:
        res = elab_expr(ec, e->as.unary.operand);
        if (e->as.unary.op == WASMICC_CUNOP_DEREF && res->type->kind == WASMICC_CTYPE_FUNC) return res;
        res = wasmicc_c_build_unary(arena, e->as.unary.op, res, e->span, &err);
        if (err != NULL && diags != NULL) {
            wasmicc_diag_add(diags, WASMICC_DIAG_ERROR, e->span, err, NULL);
        }
        return res;
    case WASMICC_CXEXPR_BINARY:
        if (needs_right_first(e, e->as.binary.lhs, e->as.binary.rhs, 1)) {
            wasmicc_c_expr *right = elab_expr(ec, e->as.binary.rhs);
            wasmicc_c_stmt **stmts = keep_right(ec, &right, e->span);
            return wasmicc_c_build_stmt_expr(arena, stmts, 1u, wasmicc_c_build_binary(
                arena, e->as.binary.op, elab_expr(ec, e->as.binary.lhs), right, e->span), e->span);
        }
        return wasmicc_c_build_binary(
            arena, e->as.binary.op,
            e->as.binary.op == WASMICC_CBIN_COMMA ? elab_effect(ec, e->as.binary.lhs) : elab_expr(ec, e->as.binary.lhs),
            elab_expr(ec, e->as.binary.rhs),
            e->span);
    case WASMICC_CXEXPR_TERNARY:
        res = wasmicc_c_build_ternary(
            arena,
            elab_expr(ec, e->as.ternary.cond),
            elab_expr(ec, e->as.ternary.then_expr),
            elab_expr(ec, e->as.ternary.else_expr),
            e->span);
        /* In C, small integers become int here; in C++ they keep their type. */
        if (wasmicc_cx_type_is_int(e->type) && res->type != NULL && res->type->kind != cty->kind) {
            res = wasmicc_c_build_cast(arena, cty, res, e->span);
        }
        return res;
    case WASMICC_CXEXPR_CAST: {
        const wasmicc_c_type *tt = (e->as.cast.target_type != NULL && e->as.cast.target_type->c_type != NULL)
            ? e->as.cast.target_type->c_type : cty;
        wasmicc_c_expr *opnd = elab_expr(ec, e->as.cast.expr);
        if (opnd != NULL && opnd->type != NULL && opnd->type->kind == WASMICC_CTYPE_FUNC &&
            opnd->kind == WASMICC_CEXPR_UNARY && opnd->as.unary.op == WASMICC_CUNOP_DEREF) {
            opnd = opnd->as.unary.operand; /* a function behind a pointer is that pointer */
        }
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
        return wasmicc_c_build_sizeof_expr(arena, elab_expr(ec, e->as.sizeof_op.expr), e->span);
    case WASMICC_CXEXPR_CALL: {
        wasmicc_c_sym *tmp;
        wasmicc_c_stmt **stmts;
        if (!is_record(e->type)) return elab_call(ec, e, NULL);
        tmp = wasmicc_c_new_sym(arena, "_res", cty, WASMICC_CSYM_LOCAL, e->span);
        stmts = (wasmicc_c_stmt **)wasmicc_arena_alloc(arena, 2u * sizeof(wasmicc_c_stmt *));
        stmts[0] = wasmicc_c_new_stmt(arena, WASMICC_CSTMT_VAR_DECL, e->span);
        stmts[0]->as.var_decl.sym = tmp;
        stmts[1] = expr_stmt(ec, elab_call(
            ec, e, address_of(ec, wasmicc_c_build_ident(arena, tmp, e->span), e->span)), e->span);
        return wasmicc_c_build_stmt_expr(arena, stmts, 2u, wasmicc_c_build_ident(arena, tmp, e->span), e->span);
    }
    case WASMICC_CXEXPR_RET_SLOT:
        return wasmicc_c_build_unary(
            arena, WASMICC_CUNOP_DEREF, wasmicc_c_build_ident(arena, ec->ret_sym, e->span), e->span, &err);
    case WASMICC_CXEXPR_INDEX:
        res = wasmicc_c_build_index(
            arena,
            elab_expr(ec, e->as.index_op.base),
            elab_expr(ec, e->as.index_op.index),
            e->span, &err);
        if (err != NULL && diags != NULL) {
            wasmicc_diag_add(diags, WASMICC_DIAG_ERROR, e->span, err, NULL);
        }
        return res;
    case WASMICC_CXEXPR_MEMBER:
        res = elab_expr(ec, e->as.member.base);
        if (e->as.member.is_arrow) { /* p->m would count as taking the address of p in &p->m */
            res = wasmicc_c_build_unary(arena, WASMICC_CUNOP_DEREF, res, e->span, &err);
        }
        if (err == NULL) res = wasmicc_c_build_member(arena, res, e->as.member.field_name, 0, e->span, &err);
        if (err != NULL && diags != NULL) {
            wasmicc_diag_add(diags, WASMICC_DIAG_ERROR, e->span, err, NULL);
        }
        return res;
    case WASMICC_CXEXPR_VA_START:
        res = wasmicc_c_new_expr(arena, WASMICC_CEXPR_VA_START, e->span);
        res->type = cty;
        res->as.va_op.ap = elab_expr(ec, e->as.va_op.ap);
        no_warnings_for(res->as.va_op.ap);
        res->as.va_op.arg2 = elab_expr(ec, e->as.va_op.arg2);
        return res;
    case WASMICC_CXEXPR_VA_ARG:
        res = wasmicc_c_new_expr(arena, WASMICC_CEXPR_VA_ARG, e->span);
        res->as.va_op.ap = elab_expr(ec, e->as.va_op.ap);
        res->as.va_op.arg_type = (e->as.va_op.arg_type != NULL && e->as.va_op.arg_type->c_type != NULL)
            ? e->as.va_op.arg_type->c_type : cty;
        res->type = res->as.va_op.arg_type;
        return res;
    case WASMICC_CXEXPR_VA_END:
        res = wasmicc_c_new_expr(arena, WASMICC_CEXPR_VA_END, e->span);
        res->type = cty;
        res->as.va_op.ap = elab_expr(ec, e->as.va_op.ap);
        return res;
    case WASMICC_CXEXPR_VA_COPY:
        res = wasmicc_c_new_expr(arena, WASMICC_CEXPR_VA_COPY, e->span);
        res->type = cty;
        res->as.va_op.ap = elab_expr(ec, e->as.va_op.ap);
        no_warnings_for(res->as.va_op.ap);
        res->as.va_op.arg2 = elab_expr(ec, e->as.va_op.arg2);
        return res;
    case WASMICC_CXEXPR_INIT_LIST: {
        wasmicc_c_init_item *items = NULL;
        size_t cnt = 0u, cap = 0u;
        res = wasmicc_c_new_expr(arena, WASMICC_CEXPR_INIT_LIST, e->span);
        res->type = cty;
        flatten_init_list(ec, e, 0u, &items, &cnt, &cap);
        res->as.init_list.items = items;
        res->as.init_list.item_count = cnt;
        return res;
    }
    case WASMICC_CXEXPR_BUILTIN_MEM_FILL:
        res = wasmicc_c_new_expr(arena, WASMICC_CEXPR_BUILTIN_MEM_FILL, e->span);
        res->type = cty;
        res->as.mem_op.dst = elab_expr(ec, e->as.mem_op.dst);
        res->as.mem_op.src = elab_expr(ec, e->as.mem_op.src);
        res->as.mem_op.len = elab_expr(ec, e->as.mem_op.len);
        return res;
    case WASMICC_CXEXPR_BUILTIN_MEM_SIZE:
        res = wasmicc_c_new_expr(arena, WASMICC_CEXPR_BUILTIN_MEM_SIZE, e->span);
        res->type = cty;
        return res;
    case WASMICC_CXEXPR_BUILTIN_MEM_GROW:
        res = wasmicc_c_new_expr(arena, WASMICC_CEXPR_BUILTIN_MEM_GROW, e->span);
        res->type = cty;
        res->as.unary.operand = elab_expr(ec, e->as.mem_op.len);
        return res;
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
        const wasmicc_cx_expr *val = e->as.mat_temp.expr;
        if (val != NULL && val->kind == WASMICC_CXEXPR_CALL && is_record(val->type)) {
            return address_of(ec, elab_expr(ec, val), e->span);
        }
        stmts[0] = wasmicc_c_new_stmt(arena, WASMICC_CSTMT_VAR_DECL, e->span);
        stmts[0]->as.var_decl.sym = tmp;
        stmts[0]->as.var_decl.init = elab_expr(ec, val);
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
                stmts[i] = elab_stmt(ec, e->as.stmt_expr.stmts[i]);
            }
        }
        return wasmicc_c_build_stmt_expr(
            arena, stmts, e->as.stmt_expr.count, elab_expr(ec, e->as.stmt_expr.value), e->span);
    }
    default:
        return wasmicc_c_build_int(arena, 0, cty, e->span);
    }
}

static wasmicc_c_stmt *elab_stmt(elab_ctx *ec, const wasmicc_cx_stmt *s)
{
    wasmicc_arena *arena = ec->arena;
    wasmicc_c_stmt *cs;
    size_t i;
    if (s == NULL) return NULL;

    switch (s->kind) {
    case WASMICC_CXSTMT_EMPTY:
        return wasmicc_c_new_stmt(arena, WASMICC_CSTMT_EMPTY, s->span);
    case WASMICC_CXSTMT_EXPR: {
        const wasmicc_cx_expr *e = s->as.expr_stmt.expr;
        if (e != NULL && e->is_init && (is_record(e->type) || e->as.binary.rhs->kind == WASMICC_CXEXPR_INIT_LIST)) {
            return elab_init(ec, e->as.binary.lhs, e->as.binary.rhs);
        }
        return expr_stmt(ec, elab_effect(ec, e), s->span);
    }
    case WASMICC_CXSTMT_BLOCK:
        cs = wasmicc_c_new_stmt(arena, WASMICC_CSTMT_BLOCK, s->span);
        cs->as.block.count = s->as.block.count;
        if (s->as.block.count > 0u) {
            cs->as.block.stmts = (wasmicc_c_stmt **)wasmicc_arena_alloc(
                arena, s->as.block.count * sizeof(wasmicc_c_stmt *));
            for (i = 0u; i < s->as.block.count; ++i) {
                cs->as.block.stmts[i] = elab_stmt(ec, s->as.block.stmts[i]);
            }
        }
        return cs;
    case WASMICC_CXSTMT_VAR_DECL: {
        wasmicc_cx_sym *sym = s->as.var_decl.sym;
        const wasmicc_cx_expr *init = s->as.var_decl.init;
        int elsewhere = sym->home != NULL || sym->nrvo > 0;
        if (sym->nrvo > 0 && sym->debug_type != NULL && ec->ret_sym != NULL) { /* the caller's object, by its name here */
            ec->ret_sym->name = sym->name;
            ec->ret_sym->is_internal = 1;
            ec->ret_sym->type_text = cx_join_in(arena, sym->debug_type, " &");
            ec->ret_sym->addr_taken = 1;
        }
        if (elsewhere && init == NULL) return wasmicc_c_new_stmt(arena, WASMICC_CSTMT_EMPTY, s->span);
        if (elsewhere) return elab_init(ec, sym_ref(ec, sym, s->span), init);
        cs = wasmicc_c_new_stmt(arena, WASMICC_CSTMT_VAR_DECL, s->span);
        cs->as.var_decl.sym = elab_sym(arena, sym);
        if (init != NULL && is_record(sym->type) && init->kind != WASMICC_CXEXPR_INIT_LIST) {
            wasmicc_c_stmt *blk = block_of(ec, 2u, s->span);
            blk->as.block.stmts[0] = cs;
            blk->as.block.stmts[1] = elab_init(ec, sym_ref(ec, sym, s->span), init);
            return blk;
        }
        cs->as.var_decl.init = elab_expr(ec, init);
        return cs;
    }
    case WASMICC_CXSTMT_IF: {
        wasmicc_c_stmt *if_s;
        if (s->as.if_stmt.unless_nrvo != NULL) {
            if (s->as.if_stmt.unless_nrvo->nrvo <= 0) return elab_stmt(ec, s->as.if_stmt.then_branch);
            return wasmicc_c_new_stmt(arena, WASMICC_CSTMT_EMPTY, s->span);
        }
        if_s = wasmicc_c_new_stmt(arena, WASMICC_CSTMT_IF, s->span);
        if_s->as.if_stmt.cond = elab_expr(ec, s->as.if_stmt.cond);
        if_s->as.if_stmt.then_branch = elab_stmt(ec, s->as.if_stmt.then_branch);
        if_s->as.if_stmt.else_branch = elab_stmt(ec, s->as.if_stmt.else_branch);
        return if_s;
    }
    case WASMICC_CXSTMT_WHILE:
        cs = wasmicc_c_new_stmt(arena, WASMICC_CSTMT_WHILE, s->span);
        cs->as.while_stmt.cond = elab_expr(ec, s->as.while_stmt.cond);
        cs->as.while_stmt.body = elab_stmt(ec, s->as.while_stmt.body);
        return cs;
    case WASMICC_CXSTMT_DO_WHILE:
        cs = wasmicc_c_new_stmt(arena, WASMICC_CSTMT_DO_WHILE, s->span);
        cs->as.while_stmt.cond = elab_expr(ec, s->as.while_stmt.cond);
        cs->as.while_stmt.body = elab_stmt(ec, s->as.while_stmt.body);
        return cs;
    case WASMICC_CXSTMT_FOR:
        cs = wasmicc_c_new_stmt(arena, WASMICC_CSTMT_FOR, s->span);
        cs->as.for_stmt.init = elab_stmt(ec, s->as.for_stmt.init);
        cs->as.for_stmt.cond = elab_expr(ec, s->as.for_stmt.cond);
        cs->as.for_stmt.step = elab_effect(ec, s->as.for_stmt.step);
        cs->as.for_stmt.body = elab_stmt(ec, s->as.for_stmt.body);
        return cs;
    case WASMICC_CXSTMT_BREAK:
        return wasmicc_c_new_stmt(arena, WASMICC_CSTMT_BREAK, s->span);
    case WASMICC_CXSTMT_CONTINUE:
        return wasmicc_c_new_stmt(arena, WASMICC_CSTMT_CONTINUE, s->span);
    case WASMICC_CXSTMT_RETURN:
        cs = wasmicc_c_new_stmt(arena, WASMICC_CSTMT_RETURN, s->span);
        if (ec->ret_sym != NULL && s->as.ret_stmt.expr != NULL) {
            wasmicc_c_stmt *blk = block_of(ec, 2u, s->span);
            blk->as.block.stmts[0] = elab_init(
                ec, ret_slot(ec, s->as.ret_stmt.expr->type, s->span), s->as.ret_stmt.expr);
            blk->as.block.stmts[1] = cs;
            return blk;
        }
        cs->as.ret_stmt.expr = elab_expr(ec, s->as.ret_stmt.expr);
        return cs;
    case WASMICC_CXSTMT_SWITCH:
        cs = wasmicc_c_new_stmt(arena, WASMICC_CSTMT_SWITCH, s->span);
        cs->as.switch_stmt.expr = elab_expr(ec, s->as.switch_stmt.expr);
        cs->as.switch_stmt.body = elab_stmt(ec, s->as.switch_stmt.body);
        cs->as.switch_stmt.covers_all = s->as.switch_stmt.covers_all;
        return cs;
    case WASMICC_CXSTMT_CASE:
        cs = wasmicc_c_new_stmt(arena, WASMICC_CSTMT_CASE, s->span);
        cs->as.case_stmt.val = s->as.case_stmt.val;
        cs->as.case_stmt.is_default = s->as.case_stmt.is_default;
        cs->as.case_stmt.stmt = elab_stmt(ec, s->as.case_stmt.stmt);
        return cs;
    case WASMICC_CXSTMT_LABEL:
        cs = wasmicc_c_new_stmt(arena, WASMICC_CSTMT_LABEL, s->span);
        cs->as.label_stmt.name = s->as.label_stmt.name;
        cs->as.label_stmt.stmt = elab_stmt(ec, s->as.label_stmt.stmt);
        return cs;
    case WASMICC_CXSTMT_GOTO:
        cs = wasmicc_c_new_stmt(arena, WASMICC_CSTMT_GOTO, s->span);
        cs->as.goto_stmt.label = s->as.goto_stmt.label;
        return cs;
    default:
        return wasmicc_c_new_stmt(arena, WASMICC_CSTMT_EMPTY, s->span);
    }
}

/* Adds the warnings about the functions the user wrote; a template gives each of them once. */
static void warn_functions(const wasmicc_source_mgr *src, wasmicc_diag_list *diags, const wasmicc_c_tu *tu)
{
    size_t i, k, n;
    for (i = 0u; i < tu->decl_count; ++i) {
        const size_t before = diags->count;
        if (wasmicc_source_is_library(src, tu->decls[i]->span)) continue;
        wasmicc_c_warn_function(diags, tu, tu->decls[i]);
        for (k = n = before; k < diags->count; ++k) {
            if (!wasmicc_diag_has(diags, n, diags->items[k].span, diags->items[k].message)) diags->items[n++] = diags->items[k];
        }
        diags->count = n;
    }
}

int wasmicc_cx_elaborate(
    wasmicc_arena *arena,
    const wasmicc_source_mgr *src,
    wasmicc_diag_list *diags,
    const wasmicc_cx_tu *cx_tu,
    wasmicc_c_tu *out_c_tu
)
{
    size_t i;
    elab_ctx ec;
    if (arena == NULL || cx_tu == NULL || out_c_tu == NULL) return 0;

    ec.arena = arena;
    ec.diags = diags;
    ec.ret_sym = NULL;
    ec.src = src;
    ec.call_place = elab_sym(arena, cx_tu->call_place);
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
        cd->is_noreturn = sd->sym != NULL && sd->sym->is_noreturn;
        cd->is_init = sd->is_init || (sd->sym != NULL && sd->sym->is_startup && sd->body != NULL);
        if (sd->kind == WASMICC_CXDECL_FUNC) {
            const wasmicc_cx_type *ret = sd->sym != NULL && sd->sym->type != NULL ? sd->sym->type->ret : NULL;
            size_t slot = sd->body != NULL && is_record(ret) ? 1u : 0u, k;
            if (slot != 0u) {
                ec.ret_sym = wasmicc_c_new_sym(
                    arena, "_result", wasmicc_c_type_ptr(arena, ret->c_type), WASMICC_CSYM_PARAM, sd->span);
            }
            cd->param_count = sd->param_count + slot;
            if (cd->param_count > 0u) {
                cd->params = (wasmicc_c_sym **)wasmicc_arena_alloc(arena, cd->param_count * sizeof(wasmicc_c_sym *));
                if (slot != 0u) cd->params[0] = ec.ret_sym;
                for (k = 0u; k < sd->param_count; ++k) {
                    cd->params[k + slot] = elab_sym(arena, sd->params[k]);
                }
            }
            cd->body = elab_stmt(&ec, sd->body);
            ec.ret_sym = NULL;
        } else {
            cd->init = elab_expr(&ec, sd->init);
        }
        out_c_tu->decls[i] = cd;
    }

    if (diags != NULL && wasmicc_diag_error_count(diags) == 0u) warn_functions(src, diags, out_c_tu);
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

wasmicc_cx_sym *cx_get_rt_atexit(cx_parser *p)
{
    const wasmicc_cx_type *cb = wasmicc_cx_type_ptr(
        p->arena, wasmicc_cx_type_func(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), NULL, 0u, 0));
    return ensure_rt_func(p, &p->sym_atexit, CX_ATEXIT_NAME, wasmicc_cx_type_prim(WASMICC_CX_INT), &cb, 1u);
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
    wasmicc_cx_expr *a, *id, *kept, *obj, *se;
    wasmicc_cx_sym *tmp;
    wasmicc_cx_stmt *vd, *es;
    size_t cap = 0u;
    int keeps_inside;
    if (lv->kind == WASMICC_CXEXPR_STR_LIT) {
        return cx_make_cast(p, wasmicc_cx_type_ptr(p->arena, lv->type), cx_decay(p, lv), sp);
    }
    if (!modifies_and_yields(lv)) {
        a = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
        a->as.unary.op = WASMICC_CUNOP_ADDR;
        a->as.unary.operand = lv;
        a->type = wasmicc_cx_type_ptr(p->arena, lv->type);
        return a;
    }
    /* Keep the address, and change the object through it. */
    obj = lv->kind == WASMICC_CXEXPR_BINARY ? lv->as.binary.lhs : lv->as.unary.operand;
    a = cx_make_addr_of(p, obj, sp);
    keeps_inside = lv->right_first && !cx_type_is_record(lv->type); /* the right side comes before the address */
    tmp = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    tmp->name = cx_fmt_temp_name(p, "_obj", p->temp_counter++);
    tmp->mangled_name = tmp->name;
    tmp->type = a->type;
    tmp->kind = WASMICC_CXSYM_LOCAL;
    vd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
    vd->as.var_decl.sym = tmp;
    vd->as.var_decl.init = keeps_inside ? NULL : a;
    id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    id->as.ident.sym = tmp;
    id->type = tmp->type;
    kept = keeps_inside ? cx_assign_expr(p, id, a, sp) : id;
    a = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
    a->as.unary.op = WASMICC_CUNOP_DEREF;
    a->as.unary.operand = kept;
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
    if (s == NULL || sym == NULL) return;
    cx_check_dtor(p, ty, sym->span);
    if (!wasmicc_cx_type_has_dtor(ty)) return;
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

/* Makes s run only when sym is not built in the caller's result. */
wasmicc_cx_stmt *cx_unless_nrvo(cx_parser *p, const wasmicc_cx_sym *sym, wasmicc_cx_stmt *s)
{
    wasmicc_cx_stmt *if_s = cx_alloc_stmt(p, WASMICC_CXSTMT_IF, s->span);
    if_s->as.if_stmt.unless_nrvo = sym;
    if_s->as.if_stmt.cond = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, s->span);
    if_s->as.if_stmt.cond->as.int_lit.val = 1;
    if_s->as.if_stmt.cond->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
    if_s->as.if_stmt.then_branch = s;
    return if_s;
}

static void emit_dtor_var_list_skip(
    cx_parser *p, const cx_scope *s, const wasmicc_cx_sym *returned,
    wasmicc_cx_stmt ***stmts, size_t *cnt, size_t *cap, wasmicc_span sp)
{
    size_t i;
    if (s == NULL) return;
    for (i = s->dtor_count; i > 0u; --i) {
        const cx_dtor_var *dv = &s->dtor_vars[i - 1u];
        wasmicc_cx_expr *id;
        wasmicc_cx_stmt *ds;
        id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        id->as.ident.sym = dv->sym;
        id->type = dv->ty;
        ds = cx_emit_dtor_call_stmt(p, cx_make_addr_of(p, id, sp), dv->ty, sp);
        if (ds != NULL && returned != NULL && dv->sym == returned) ds = cx_unless_nrvo(p, returned, ds);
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
    cx_parser *p, int target_mask, const wasmicc_cx_sym *returned,
    wasmicc_cx_stmt ***stmts, size_t *cnt, size_t *cap, wasmicc_span sp)
{
    const cx_scope *s;
    for (s = p->scope; s != NULL; s = s->parent) {
        emit_dtor_var_list_skip(p, s, returned, stmts, cnt, cap, sp);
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
