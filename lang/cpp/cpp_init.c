/* Object initialisation and the lifetimes of temporaries. */
#include "cpp_internal.h"

#include <string.h>

/* ---------- Small tree builders ---------- */

wasmcc_cx_sym *cx_new_local(cx_parser *p, const char *prefix, const wasmcc_cx_type *ty)
{
    wasmcc_cx_sym *s = (wasmcc_cx_sym *)wasmcc_arena_calloc(p->arena, 1u, sizeof(wasmcc_cx_sym));
    s->name = cx_fmt_temp_name(p, prefix, p->temp_counter++);
    s->mangled_name = s->name;
    s->type = ty;
    s->kind = WASMCC_CXSYM_LOCAL;
    return s;
}

wasmcc_cx_expr *cx_ident_of(cx_parser *p, wasmcc_cx_sym *sym, wasmcc_span sp)
{
    wasmcc_cx_expr *id = cx_alloc_expr(p, WASMCC_CXEXPR_IDENT, sp);
    id->as.ident.sym = sym;
    id->type = sym->type;
    return id;
}

wasmcc_cx_expr *cx_int_lit(cx_parser *p, int64_t v, const wasmcc_cx_type *ty, wasmcc_span sp)
{
    wasmcc_cx_expr *e = cx_alloc_expr(p, WASMCC_CXEXPR_INT_LIT, sp);
    e->as.int_lit.val = v;
    e->type = ty;
    return e;
}

wasmcc_cx_expr *cx_assign_expr(
    cx_parser *p, wasmcc_cx_expr *lhs, wasmcc_cx_expr *rhs, wasmcc_span sp)
{
    wasmcc_cx_expr *asn = cx_alloc_expr(p, WASMCC_CXEXPR_BINARY, sp);
    asn->as.binary.op = WASMCC_CBIN_ASSIGN;
    asn->as.binary.lhs = lhs;
    asn->as.binary.rhs = rhs;
    asn->type = lhs->type;
    return asn;
}

static void append(cx_parser *p, const cx_stmt_list *out, wasmcc_cx_stmt *s)
{
    if (s != NULL) cx_append_stmt(p, out->stmts, out->cnt, out->cap, s);
}

void cx_append_expr(cx_parser *p, const cx_stmt_list *out, wasmcc_cx_expr *e, wasmcc_span sp)
{
    wasmcc_cx_stmt *s = cx_alloc_stmt(p, WASMCC_CXSTMT_EXPR, sp);
    s->as.expr_stmt.expr = e;
    append(p, out, s);
}

/* Appends obj = value as an initialisation, so a class value is built in obj itself. */
static void append_init(
    cx_parser *p, const cx_stmt_list *out, wasmcc_cx_expr *obj, wasmcc_cx_expr *value, wasmcc_span sp)
{
    wasmcc_cx_expr *asn = cx_assign_expr(p, obj, value, sp);
    asn->is_init = 1;
    cx_append_expr(p, out, asn, sp);
}

wasmcc_cx_stmt *cx_var_decl(cx_parser *p, wasmcc_cx_sym *sym, wasmcc_cx_expr *init, wasmcc_span sp)
{
    wasmcc_cx_stmt *vd = cx_alloc_stmt(p, WASMCC_CXSTMT_VAR_DECL, sp);
    vd->as.var_decl.sym = sym;
    vd->as.var_decl.init = init;
    return vd;
}

wasmcc_cx_expr *cx_element_of(cx_parser *p, wasmcc_cx_expr *arr, wasmcc_cx_expr *idx, wasmcc_span sp)
{
    wasmcc_cx_expr *e = cx_alloc_expr(p, WASMCC_CXEXPR_INDEX, sp);
    e->as.index_op.base = arr;
    e->as.index_op.index = idx;
    e->type = arr->type->elem;
    return e;
}

static wasmcc_cx_expr *element_at(cx_parser *p, wasmcc_cx_expr *arr, uint64_t k, wasmcc_span sp)
{
    return cx_element_of(p, arr, cx_int_lit(p, (int64_t)k, wasmcc_cx_type_prim(WASMCC_CX_ULONG), sp), sp);
}

/* ---------- Temporaries ---------- */

/* Says whether e is a class value that is not an object yet. */
int cx_is_class_prvalue(const wasmcc_cx_expr *e)
{
    return e != NULL && cx_type_is_record(e->type) && !e->is_xvalue && !cx_is_lvalue_expr(e);
}

/* Makes slot mark sym as alive and has the full expression destroy it. */
static void own_temp(cx_parser *p, wasmcc_cx_sym *sym, wasmcc_cx_stmt *slot, wasmcc_span sp)
{
    cx_temp_item *it;
    wasmcc_cx_sym *active = cx_new_local(p, "_tact", wasmcc_cx_type_prim(WASMCC_CX_INT));
    slot->kind = WASMCC_CXSTMT_EXPR;
    slot->as.expr_stmt.expr = cx_assign_expr(
        p, cx_ident_of(p, active, sp), cx_int_lit(p, 1, active->type, sp), sp);
    if (p->full_temp_count == p->full_temp_cap) {
        size_t nc = p->full_temp_cap == 0u ? 8u : p->full_temp_cap * 2u;
        cx_temp_item *nt = (cx_temp_item *)wasmcc_arena_alloc(p->arena, nc * sizeof(cx_temp_item));
        if (p->full_temp_count > 0u) memcpy(nt, p->full_temps, p->full_temp_count * sizeof(cx_temp_item));
        p->full_temps = nt;
        p->full_temp_cap = nc;
    }
    it = &p->full_temps[p->full_temp_count++];
    it->sym = sym;
    it->active_sym = active;
    it->active_stmt = slot;
    it->ty = sym->type;
}

/* Puts the temporaries from `right` to `end` before those from `left` on, for a right side that runs first. */
void cx_swap_temps(cx_parser *p, size_t left, size_t right, size_t end)
{
    const size_t l = right - left, r = end - right;
    cx_temp_item *kept;
    if (l == 0u || end <= right) return;
    kept = (cx_temp_item *)wasmcc_arena_alloc(p->arena, l * sizeof(*kept));
    memcpy(kept, p->full_temps + left, l * sizeof(*kept));
    memmove(p->full_temps + left, p->full_temps + right, r * sizeof(*kept));
    memcpy(p->full_temps + left + r, kept, l * sizeof(*kept));
}

static cx_temp_item *find_temp(cx_parser *p, const wasmcc_cx_sym *sym)
{
    size_t i;
    for (i = p->full_temp_count; i > 0u; --i) {
        if (p->full_temps[i - 1u].sym == sym) return &p->full_temps[i - 1u];
    }
    return NULL;
}

/* Stops the full expression from destroying sym, which then only needs its declaration. */
static void disown_temp(cx_parser *p, wasmcc_cx_sym *sym)
{
    cx_temp_item *it = find_temp(p, sym);
    if (it == NULL) return;
    it->active_stmt->kind = WASMCC_CXSTMT_VAR_DECL;
    it->active_stmt->as.var_decl.sym = sym;
    it->active_stmt->as.var_decl.init = NULL;
    p->full_temp_count--;
    memmove(it, it + 1, (size_t)(&p->full_temps[p->full_temp_count] - it) * sizeof(*it));
}

/* Hands the object of a class value to whatever it initialises. */
wasmcc_cx_expr *cx_take_prvalue(cx_parser *p, wasmcc_cx_expr *e)
{
    if (e == NULL) return e;
    if (e->kind == WASMCC_CXEXPR_STMT_EXPR && e->as.stmt_expr.value != NULL) {
        wasmcc_cx_expr *v = e->as.stmt_expr.value;
        if (v->kind == WASMCC_CXEXPR_IDENT) {
            if (v->as.ident.sym->is_elided) disown_temp(p, v->as.ident.sym);
        } else {
            (void)cx_take_prvalue(p, v);
        }
    } else if (e->kind == WASMCC_CXEXPR_TERNARY) {
        (void)cx_take_prvalue(p, e->as.ternary.then_expr);
        (void)cx_take_prvalue(p, e->as.ternary.else_expr);
    } else if (e->kind == WASMCC_CXEXPR_BINARY && e->as.binary.op == WASMCC_CBIN_COMMA) {
        (void)cx_take_prvalue(p, e->as.binary.rhs);
    }
    return e;
}

wasmcc_cx_expr *cx_stmt_expr(
    cx_parser *p, wasmcc_cx_stmt **stmts, size_t cnt, wasmcc_cx_expr *value, wasmcc_span sp)
{
    wasmcc_cx_expr *se = cx_alloc_expr(p, WASMCC_CXEXPR_STMT_EXPR, sp);
    se->as.stmt_expr.stmts = stmts;
    se->as.stmt_expr.count = cnt;
    se->as.stmt_expr.value = value;
    se->type = value->type;
    return se;
}

/* Gives a class value that is not plain bits an owner; other values come back unchanged. */
wasmcc_cx_expr *cx_own_result(cx_parser *p, wasmcc_cx_expr *e)
{
    wasmcc_cx_stmt **stmts = NULL;
    size_t cnt = 0u, cap = 0u;
    cx_stmt_list out;
    wasmcc_cx_sym *tmp;
    if (!cx_is_class_prvalue(e) || !cx_type_is_nontrivial(e->type)) return e;
    if (e->kind == WASMCC_CXEXPR_STMT_EXPR && e->as.stmt_expr.value != NULL &&
        e->as.stmt_expr.value->kind == WASMCC_CXEXPR_IDENT && e->as.stmt_expr.value->as.ident.sym->is_elided) {
        return e;
    }
    out.stmts = &stmts;
    out.cnt = &cnt;
    out.cap = &cap;
    tmp = cx_new_local(p, "_rtmp", wasmcc_cx_type_unqual(p->arena, e->type));
    tmp->is_elided = 1;
    append(p, &out, cx_var_decl(p, tmp, NULL, e->span));
    append_init(p, &out, cx_ident_of(p, tmp, e->span), cx_take_prvalue(p, e), e->span);
    if (wasmcc_cx_type_has_dtor(tmp->type)) own_temp(p, tmp, stmts[0], e->span);
    return cx_stmt_expr(p, stmts, cnt, cx_ident_of(p, tmp, e->span), e->span);
}

static wasmcc_cx_stmt *destroy_if_active(cx_parser *p, const cx_temp_item *it, wasmcc_span sp)
{
    wasmcc_cx_stmt *ds = cx_emit_dtor_call_stmt(
        p, cx_make_addr_of(p, cx_ident_of(p, it->sym, sp), sp), it->ty, sp);
    wasmcc_cx_stmt *if_s;
    if (ds == NULL) return NULL;
    cx_check_dtor(p, it->ty, sp);
    if_s = cx_alloc_stmt(p, WASMCC_CXSTMT_IF, sp);
    if_s->as.if_stmt.cond = cx_ident_of(p, it->active_sym, sp);
    if_s->as.if_stmt.then_branch = ds;
    return if_s;
}

/* Declares the temporaries made since mark before statement start and destroys them at the end. */
void cx_finish_temps(cx_parser *p, size_t mark, const cx_stmt_list *out, size_t start, wasmcc_span sp)
{
    size_t n, i, moved;
    if (p->full_temp_count <= mark) {
        p->full_temp_count = mark;
        return;
    }
    n = (p->full_temp_count - mark) * 2u;
    moved = *out->cnt - start;
    for (i = 0u; i < n; ++i) append(p, out, cx_alloc_stmt(p, WASMCC_CXSTMT_EMPTY, sp));
    memmove(*out->stmts + start + n, *out->stmts + start, moved * sizeof(wasmcc_cx_stmt *));
    for (i = mark; i < p->full_temp_count; ++i) {
        const cx_temp_item *it = &p->full_temps[i];
        size_t at = start + (i - mark) * 2u;
        (*out->stmts)[at] = cx_var_decl(p, it->active_sym, cx_int_lit(p, 0, it->active_sym->type, sp), sp);
        (*out->stmts)[at + 1u] = cx_var_decl(p, it->sym, NULL, sp);
    }
    for (i = p->full_temp_count; i > mark; --i) append(p, out, destroy_if_active(p, &p->full_temps[i - 1u], sp));
    p->full_temp_count = mark;
}

/* Ends a full expression: destroys its temporaries after its value has been computed. */
wasmcc_cx_expr *cx_wrap_full_expr_temps(
    cx_parser *p, wasmcc_cx_expr *expr, size_t mark, int discard, wasmcc_span sp)
{
    wasmcc_cx_stmt **stmts = NULL;
    size_t cnt = 0u, cap = 0u;
    cx_stmt_list out;
    wasmcc_cx_expr *value = NULL, *se;
    if (p->full_temp_count <= mark || expr == NULL) {
        p->full_temp_count = mark;
        return expr;
    }
    out.stmts = &stmts;
    out.cnt = &cnt;
    out.cap = &cap;
    if (expr->type == NULL || expr->type->kind == WASMCC_CX_VOID ||
        (discard && cx_type_is_record(expr->type))) {
        cx_append_expr(p, &out, expr, sp);
    } else {
        wasmcc_cx_sym *res = cx_new_local(p, "_fres", expr->type);
        res->is_elided = 1;
        append(p, &out, cx_var_decl(p, res, expr, sp));
        value = cx_ident_of(p, res, sp);
    }
    cx_finish_temps(p, mark, &out, 0u, sp);
    se = cx_alloc_expr(p, WASMCC_CXEXPR_STMT_EXPR, sp);
    se->as.stmt_expr.stmts = stmts;
    se->as.stmt_expr.count = cnt;
    se->as.stmt_expr.value = value;
    se->type = value != NULL ? value->type : wasmcc_cx_type_prim(WASMCC_CX_VOID);
    return se;
}

/* Finds the temporary that e is, or is a part of. */
static wasmcc_cx_sym *temp_behind(cx_parser *p, const wasmcc_cx_expr *e)
{
    while (e != NULL) {
        switch (e->kind) {
        case WASMCC_CXEXPR_IDENT:
            return find_temp(p, e->as.ident.sym) != NULL ? e->as.ident.sym : NULL;
        case WASMCC_CXEXPR_STMT_EXPR: e = e->as.stmt_expr.value; break;
        case WASMCC_CXEXPR_MEMBER:    e = e->as.member.base; break;
        case WASMCC_CXEXPR_INDEX:     e = e->as.index_op.base; break;
        case WASMCC_CXEXPR_CAST:      e = e->as.cast.expr; break;
        case WASMCC_CXEXPR_UNARY:
            if (e->as.unary.op != WASMCC_CUNOP_DEREF && e->as.unary.op != WASMCC_CUNOP_ADDR) return NULL;
            e = e->as.unary.operand;
            break;
        default:
            return NULL;
        }
    }
    return NULL;
}

/* Lets the temporary that init stands for live as long as the enclosing scope. */
void cx_extend_temp(cx_parser *p, const wasmcc_cx_expr *init)
{
    wasmcc_cx_sym *sym = temp_behind(p, init);
    if (sym == NULL) return;
    cx_register_scope_dtor(p, sym, sym->type);
    disown_temp(p, sym);
}

/* Lets the arrays behind initializer lists made since mark live as long as the enclosing scope. */
void cx_extend_list_arrays(cx_parser *p, size_t mark)
{
    size_t i = mark;
    while (i < p->full_temp_count) {
        wasmcc_cx_sym *sym = p->full_temps[i].sym;
        if (sym->type->kind != WASMCC_CX_ARRAY) {
            i++;
            continue;
        }
        cx_register_scope_dtor(p, sym, sym->type);
        disown_temp(p, sym);
    }
}

/* ---------- Object initialisation ---------- */

static int is_class_type(const wasmcc_cx_type *t)
{
    return cx_type_is_record(t) && t->cls != NULL;
}

/* Says whether an object of type t runs a constructor when nothing initialises it. */
int cx_has_default_init(const wasmcc_cx_type *t)
{
    while (t != NULL && t->kind == WASMCC_CX_ARRAY) t = t->elem;
    return is_class_type(t) && (t->cls->has_user_ctor || t->cls->def_ctor_sym != NULL);
}

static int class_is_plain(const wasmcc_cx_type *t);

/* Says whether values of type t can be stored without running constructors. */
int cx_type_is_plain(const wasmcc_cx_type *t)
{
    int known;
    while (t != NULL && t->kind == WASMCC_CX_ARRAY) t = t->elem;
    if (!cx_type_is_record(t)) return 1;
    if (t->unqual_self != NULL) t = t->unqual_self;
    if (t->cls == NULL) return 1;
    if (cx_known_fact(t, CXFACT_PLAIN, &known)) return known;
    return cx_keep_fact(t, CXFACT_PLAIN, class_is_plain(t));
}

static int class_is_plain(const wasmcc_cx_type *t)
{
    size_t i;
    if (t->cls->has_user_ctor || t->cls->has_vtable || cx_type_is_nontrivial(t)) return 0;
    if (t->cls->base_class != NULL && !cx_type_is_plain(t->cls->base_class)) return 0;
    for (i = 0u; i < t->cls->member_count; ++i) {
        const wasmcc_cx_member *m = &t->cls->members[i];
        if (m->kind == WASMCC_CXMEM_FIELD && !cx_type_is_plain(m->type)) return 0;
    }
    return 1;
}

static int is_same_or_derived(cx_parser *p, const wasmcc_cx_type *from, const wasmcc_cx_type *to)
{
    return from != NULL && (wasmcc_cx_type_equal_unqual(from, to) || cx_is_derived(p, from, to));
}

static int is_same_array(const wasmcc_cx_type *a, const wasmcc_cx_type *b)
{
    return a != NULL && b != NULL && a->kind == WASMCC_CX_ARRAY && b->kind == WASMCC_CX_ARRAY &&
           a->array_len == b->array_len && wasmcc_cx_type_equal_unqual(a->elem, b->elem);
}

/* ---------- Conversions in braces, which must keep the value ---------- */

/* The integers a type can hold: their number of bits, and whether they can be negative. */
typedef struct int_range {
    unsigned bits;
    int is_signed;
} int_range;

static int_range range_of(const wasmcc_cx_type *ty)
{
    int_range r;
    if (ty->kind == WASMCC_CX_ENUM) ty = ty->enum_underlying;
    r.bits = ty->kind == WASMCC_CX_BOOL ? 1u : ty->c_type->size * 8u;
    r.is_signed = wasmcc_cx_type_is_signed(ty);
    return r;
}

/* Says whether range r holds the integer val, whose type may be unsigned. */
static int range_holds(int_range r, int64_t val, int val_signed)
{
    unsigned bits = r.is_signed ? r.bits - 1u : r.bits;
    if (val_signed && val < 0) return r.is_signed && (bits >= 63u || val >= -((int64_t)1 << bits));
    return bits >= 64u || ((uint64_t)val >> bits) == 0u;
}

/* Says whether floating-point type ty holds the integer val exactly. */
static int float_holds(const wasmcc_cx_type *ty, int64_t val, int val_signed)
{
    uint64_t mag = val_signed && val < 0 ? 0u - (uint64_t)val : (uint64_t)val;
    const unsigned digits = ty->kind == WASMCC_CX_FLOAT ? 24u : 53u;
    while (mag != 0u && (mag & 1u) == 0u) mag >>= 1u;
    return (mag >> digits) == 0u;
}

/* Says whether the implicit conversion of e to ty may change its value. */
static int narrows(cx_parser *p, const wasmcc_cx_type *ty, const wasmcc_cx_expr *e)
{
    const wasmcc_cx_type *st = wasmcc_cx_type_decay(p->arena, wasmcc_cx_type_strip_ref(e->type));
    const wasmcc_c_field *bits;
    int_range from, to;
    int64_t val = 0;
    double real = 0.0;
    int from_float;
    if (ty->kind == WASMCC_CX_BOOL && (st->kind == WASMCC_CX_PTR || st->kind == WASMCC_CX_MEMPTR)) return 1;
    if (ty->kind == WASMCC_CX_ENUM && ty->is_fixed_enum && wasmcc_cx_type_is_int(st)) ty = ty->enum_underlying;
    if (!wasmcc_cx_type_is_arith(ty) || ty->kind == WASMCC_CX_ENUM || wasmcc_cx_type_equal_unqual(st, ty) ||
        !(wasmcc_cx_type_is_arith(st) || (st->kind == WASMCC_CX_ENUM && !st->is_scoped_enum))) {
        return 0;
    }
    from_float = wasmcc_cx_type_is_float(st);
    if (from_float && !wasmcc_cx_type_is_float(ty)) return 1;
    if (from_float) {
        if (ty->kind != WASMCC_CX_FLOAT) return 0;
        if (cx_eval_number(e, &val, &real) != 2) return 1;
        return (real > 3.4028234663852886e38 && real <= 1.7976931348623157e308) ||
               (real < -3.4028234663852886e38 && real >= -1.7976931348623157e308);
    }
    if (wasmcc_cx_type_is_float(ty)) {
        return cx_eval_number(e, &val, &real) != 1 || !float_holds(ty, val, wasmcc_cx_type_is_signed(st));
    }
    from = range_of(st);
    to = range_of(ty);
    bits = cx_bitfield_of(e);
    if (bits != NULL && bits->bit_width < from.bits) from.bits = bits->bit_width;
    if (from.is_signed == to.is_signed ? from.bits <= to.bits : to.is_signed && from.bits < to.bits) return 0;
    if (st->kind == WASMCC_CX_ENUM && !st->is_fixed_enum && ty->kind == wasmcc_cx_type_promote(st)->kind) return 0;
    return cx_eval_number(e, &val, &real) != 1 || !range_holds(to, val, wasmcc_cx_type_is_signed(st));
}

/* Reports value e, written in braces, when its conversion to ty may change it. */
void cx_check_narrowing(cx_parser *p, const wasmcc_cx_type *ty, wasmcc_cx_expr *e)
{
    size_t mark = p->full_temp_count;
    ty = wasmcc_cx_type_strip_ref(ty);
    if (ty == NULL || e->type == NULL || e->kind == WASMCC_CXEXPR_BRACED_INIT || e->kind == WASMCC_CXEXPR_OVERLOAD_SET ||
        !wasmcc_cx_type_is_scalar(ty) || cx_type_is_dependent(ty) || cx_type_is_dependent(e->type)) {
        return;
    }
    if (cx_type_is_record(e->type)) { /* only what follows the conversion function counts */
        wasmcc_cx_sym *conv = cx_find_conv_op_sym(e->type, ty, 0);
        if (conv == NULL || wasmcc_cx_type_equal_unqual(wasmcc_cx_type_strip_ref(conv->type->ret), ty)) return;
        e = cx_apply_conv_op(p, conv, e, e->span);
        p->full_temp_count = mark;
    }
    if (narrows(p, ty, e)) {
        cx_error_types(p, e->span, "a value in braces must fit in '%1' without a change", "use static_cast<%1>",
                       wasmcc_cx_type_unqual(p->arena, ty), NULL);
    }
}

/* Says whether e is a string literal that can fill an array of type ty. */
static int is_string_for(const wasmcc_cx_expr *e, const wasmcc_cx_type *ty)
{
    return e->kind == WASMCC_CXEXPR_STR_LIT && ty->kind == WASMCC_CX_ARRAY && ty->elem != NULL &&
           wasmcc_cx_type_is_arith(ty->elem);
}

static wasmcc_cx_expr *empty_list(cx_parser *p, const wasmcc_cx_type *ty, wasmcc_span sp)
{
    wasmcc_cx_expr *il = cx_alloc_expr(p, WASMCC_CXEXPR_INIT_LIST, sp);
    il->type = wasmcc_cx_type_unqual(p->arena, ty);
    return il;
}

/* Appends a loop that counts at from first up to limit; the caller fills body. */
void cx_append_loop(
    cx_parser *p, const cx_stmt_list *out, wasmcc_cx_sym *at, uint64_t first, wasmcc_cx_expr *limit,
    cx_stmt_list *body, size_t *body_cap, wasmcc_span sp)
{
    wasmcc_cx_stmt *loop = cx_alloc_stmt(p, WASMCC_CXSTMT_FOR, sp);
    wasmcc_cx_stmt *blk = cx_alloc_stmt(p, WASMCC_CXSTMT_BLOCK, sp);
    wasmcc_cx_expr *cond = cx_alloc_expr(p, WASMCC_CXEXPR_BINARY, sp);
    wasmcc_cx_expr *step = cx_alloc_expr(p, WASMCC_CXEXPR_UNARY, sp);
    cond->as.binary.op = WASMCC_CBIN_LT;
    cond->as.binary.lhs = cx_ident_of(p, at, sp);
    cond->as.binary.rhs = limit;
    cond->type = wasmcc_cx_type_prim(WASMCC_CX_BOOL);
    step->as.unary.op = WASMCC_CUNOP_PRE_INC;
    step->as.unary.operand = cx_ident_of(p, at, sp);
    step->type = at->type;
    body->stmts = &blk->as.block.stmts;
    body->cnt = &blk->as.block.count;
    body->cap = body_cap;
    loop->as.for_stmt.init = cx_var_decl(p, at, cx_int_lit(p, (int64_t)first, at->type, sp), sp);
    loop->as.for_stmt.cond = cond;
    loop->as.for_stmt.step = step;
    loop->as.for_stmt.body = blk;
    append(p, out, loop);
}

/* Appends the copy of the first bytes of src, read as type ty, as one assignment of a struct that holds a ty. */
static void copy_as(
    cx_parser *p, const cx_stmt_list *out, wasmcc_cx_expr *dst, wasmcc_cx_expr *src,
    const wasmcc_cx_type *ty, wasmcc_span sp)
{
    wasmcc_cx_type *box = wasmcc_cx_type_record(p->arena, cx_fmt_temp_name(p, "__block_", p->temp_counter++), 0);
    wasmcc_c_field *field = (wasmcc_c_field *)wasmcc_arena_calloc(p->arena, 1u, sizeof(wasmcc_c_field));
    const wasmcc_cx_type **types = (const wasmcc_cx_type **)wasmcc_arena_alloc(p->arena, sizeof(*types));
    wasmcc_cx_expr *side[2];
    size_t i;
    if (ty->c_type->size == 0u) return;
    types[0] = ty;
    field->name = "all";
    field->type = ty->c_type;
    wasmcc_cx_type_layout_record(p->arena, box, field, types, 1u);
    for (i = 0u; i < 2u; ++i) {
        side[i] = cx_alloc_expr(p, WASMCC_CXEXPR_UNARY, sp);
        side[i]->as.unary.op = WASMCC_CUNOP_DEREF;
        side[i]->as.unary.operand = cx_make_cast(
            p, wasmcc_cx_type_ptr(p->arena, box), cx_make_addr_of(p, i == 0u ? dst : src, sp), sp);
        side[i]->type = box;
    }
    cx_append_expr(p, out, cx_assign_expr(p, side[0], side[1], sp), sp);
}

/* Appends the copy of an array whose elements need no code to copy. */
void cx_copy_block(
    cx_parser *p, const cx_stmt_list *out, wasmcc_cx_expr *dst, wasmcc_cx_expr *src, wasmcc_span sp)
{
    copy_as(p, out, dst, src, dst->type, sp);
}

/* Assigns the members of a class but not its padding, which can hold members of a derived class. */
wasmcc_cx_expr *cx_assign_data(cx_parser *p, wasmcc_cx_expr *lhs, wasmcc_cx_expr *rhs, wasmcc_span sp)
{
    const wasmcc_cx_type *ty = lhs->type;
    const wasmcc_cx_type *bytes = wasmcc_cx_type_array(
        p->arena, wasmcc_cx_type_prim(WASMCC_CX_UCHAR), cx_data_size(ty));
    const wasmcc_cx_type *from_ty = wasmcc_cx_type_lref(p->arena, wasmcc_cx_type_qual(p->arena, ty, 1, 0));
    wasmcc_cx_expr *se = cx_alloc_expr(p, WASMCC_CXEXPR_STMT_EXPR, sp);
    wasmcc_cx_expr *ptr[2], *side[2];
    wasmcc_cx_stmt **stmts = NULL;
    size_t cnt = 0u, cap = 0u, i;
    cx_stmt_list out;
    out.stmts = &stmts;
    out.cnt = &cnt;
    out.cap = &cap;
    ptr[0] = cx_bind_ref_arg(p, from_ty, rhs, sp);
    ptr[1] = cx_make_addr_of(p, lhs, sp);
    for (i = 0u; i < 2u; ++i) {
        wasmcc_cx_sym *sym = cx_new_local(p, i == 0u ? "_from" : "_to", ptr[i]->type);
        wasmcc_cx_stmt *decl = cx_alloc_stmt(p, WASMCC_CXSTMT_VAR_DECL, sp);
        decl->as.var_decl.sym = sym;
        decl->as.var_decl.init = ptr[i];
        cx_append_stmt(p, &stmts, &cnt, &cap, decl);
        side[i] = cx_alloc_expr(p, WASMCC_CXEXPR_UNARY, sp);
        side[i]->as.unary.op = WASMCC_CUNOP_DEREF;
        side[i]->as.unary.operand = cx_ident_of(p, sym, sp);
        side[i]->type = ty;
    }
    copy_as(p, &out, side[1], side[0], bytes, sp);
    se->as.stmt_expr.stmts = stmts;
    se->as.stmt_expr.count = cnt;
    se->as.stmt_expr.value = side[1]->as.unary.operand;
    se->type = ptr[1]->type;
    side[0] = cx_alloc_expr(p, WASMCC_CXEXPR_UNARY, sp);
    side[0]->as.unary.op = WASMCC_CUNOP_DEREF;
    side[0]->as.unary.operand = se;
    side[0]->type = ty;
    return side[0];
}

/* Initialises the elements of an array from first to limit, from src's elements or else each in the same way. */
void cx_init_elements(
    cx_parser *p, const cx_stmt_list *out, wasmcc_cx_expr *arr, uint64_t first, wasmcc_cx_expr *limit,
    wasmcc_cx_expr *src, cx_init_form form, wasmcc_span sp)
{
    const wasmcc_cx_type *ul = wasmcc_cx_type_prim(WASMCC_CX_ULONG);
    wasmcc_cx_sym *isym = cx_new_local(p, "_mi", ul);
    size_t cap = 0u, mark = p->full_temp_count;
    cx_stmt_list inner;
    wasmcc_cx_expr *from = NULL;
    if (src != NULL) {
        from = cx_element_of(p, src, cx_ident_of(p, isym, sp), sp);
        if (src->is_xvalue) from = cx_make_xvalue_wrap(p, from, sp);
    }
    cx_append_loop(p, out, isym, first, limit, &inner, &cap, sp);
    cx_init_object(p, &inner, cx_element_of(p, arr, cx_ident_of(p, isym, sp), sp),
                   from != NULL ? &from : NULL, from != NULL ? 1u : 0u, form, sp);
    cx_finish_temps(p, mark, &inner, 0u, sp);
}

/* Initialises the elements of an array from first to its end. */
static void init_rest_of_array(
    cx_parser *p, const cx_stmt_list *out, wasmcc_cx_expr *arr, uint64_t first,
    wasmcc_cx_expr *src, cx_init_form form, wasmcc_span sp)
{
    wasmcc_cx_expr *limit = cx_int_lit(p, (int64_t)arr->type->array_len, wasmcc_cx_type_prim(WASMCC_CX_ULONG), sp);
    cx_init_elements(p, out, arr, first, limit, src, form, sp);
}

static void init_from_values(
    cx_parser *p, const cx_stmt_list *out, wasmcc_cx_expr *obj,
    wasmcc_cx_expr **args, size_t acnt, size_t *io_next, wasmcc_span sp);

/* Says whether value a is only the first of those for an aggregate written without inner braces. */
static int takes_several(cx_parser *p, const wasmcc_cx_type *ty, wasmcc_cx_expr *a)
{
    if (!cx_is_aggregate_ty(ty) || a->kind == WASMCC_CXEXPR_BRACED_INIT || is_string_for(a, ty)) return 0;
    if (ty->kind == WASMCC_CX_ARRAY) return !is_same_array(ty, a->type);
    return ty->field_count > 0u && !cx_can_convert(p, a, ty);
}

/* Initialises one part of an aggregate; values without inner braces may fill several parts. */
static void init_part(
    cx_parser *p, const cx_stmt_list *out, wasmcc_cx_expr *part,
    wasmcc_cx_expr **args, size_t acnt, size_t *io_next, wasmcc_span sp)
{
    wasmcc_cx_expr *a = args[*io_next];
    if (takes_several(p, part->type, a)) {
        init_from_values(p, out, part, args, acnt, io_next, sp);
        return;
    }
    (*io_next)++;
    cx_check_narrowing(p, part->type, a);
    cx_init_object(p, out, part, &a, 1u, CXINIT_COPY, a->span);
}

static wasmcc_cx_expr *member_of(cx_parser *p, wasmcc_cx_expr *obj, size_t k, wasmcc_span sp)
{
    const wasmcc_c_field *fld = &obj->type->c_type->fields[k];
    wasmcc_cx_expr *m = cx_alloc_expr(p, WASMCC_CXEXPR_MEMBER, sp);
    m->as.member.base = obj;
    m->as.member.field_name = fld->name;
    m->as.member.field = fld;
    m->type = obj->type->field_types[k];
    return m;
}

static wasmcc_cx_expr *default_member_init(const wasmcc_cx_type *ty, const char *name)
{
    size_t i;
    if (ty->cls == NULL || name == NULL) return NULL;
    for (i = 0u; i < ty->cls->member_count; ++i) {
        const wasmcc_cx_member *m = &ty->cls->members[i];
        if (m->kind == WASMCC_CXMEM_FIELD && m->owner_class == NULL && m->name != NULL &&
            strcmp(m->name, name) == 0) {
            return m->default_init;
        }
    }
    return NULL;
}

/* Applies a default member initialiser to part. */
void cx_init_member_default(
    cx_parser *p, const cx_stmt_list *out, wasmcc_cx_expr *part, wasmcc_cx_expr *di,
    wasmcc_cx_sym *this_sym, wasmcc_span sp)
{
    di = cx_use_deferred(p, di, this_sym);
    if (di->kind == WASMCC_CXEXPR_BRACED_INIT) {
        cx_init_object(p, out, part, di->as.braced_init.elems, di->as.braced_init.elem_count, CXINIT_LIST, sp);
    } else {
        cx_init_object(p, out, part, &di, 1u, CXINIT_COPY, sp);
    }
}

static int is_unnamed_bits(const wasmcc_cx_type *ty, size_t k)
{
    return ty->c_type->fields[k].is_bitfield && ty->c_type->fields[k].name == NULL;
}

/* ---------- Plain objects ---------- */

typedef struct value_items {
    wasmcc_cx_init_item *v;
    size_t cnt;
    size_t cap;
} value_items;

static void add_item(
    cx_parser *p, value_items *items, uint32_t offset, const wasmcc_c_field *fld,
    const wasmcc_cx_type *ty, wasmcc_cx_expr *value)
{
    wasmcc_cx_init_item *it;
    if (items->cnt == items->cap) {
        size_t nc = items->cap == 0u ? 8u : items->cap * 2u;
        wasmcc_cx_init_item *nv = (wasmcc_cx_init_item *)wasmcc_arena_alloc(p->arena, nc * sizeof(*nv));
        if (items->cnt > 0u) memcpy(nv, items->v, items->cnt * sizeof(*nv));
        items->v = nv;
        items->cap = nc;
    }
    it = &items->v[items->cnt++];
    memset(it, 0, sizeof(*it));
    it->offset = offset;
    it->field = fld;
    it->target_type = ty;
    it->value = value;
}

static void list_values(
    cx_parser *p, value_items *items, const wasmcc_cx_type *ty, uint32_t offset,
    wasmcc_cx_expr **args, size_t acnt, size_t *io_next);

/* Converts a value to type ty, which has no constructors. */
static wasmcc_cx_expr *convert_init(cx_parser *p, const wasmcc_cx_type *ty, wasmcc_cx_expr *a)
{
    if (!wasmcc_cx_type_is_ref(ty)) ty = wasmcc_cx_type_unqual(p->arena, ty);
    cx_check_assign_types(p, ty, a, a->span);
    return cx_convert_arg(p, ty, a);
}

/* Steps over the values that one part of type ty takes. */
static void skip_part(cx_parser *p, const wasmcc_cx_type *ty, wasmcc_cx_expr **args, size_t acnt, size_t *io_next)
{
    size_t k, n = ty->kind == WASMCC_CX_ARRAY ? ty->array_len : ty->kind == WASMCC_CX_UNION ? 1u : ty->field_count;
    if (!takes_several(p, ty, args[*io_next])) {
        (*io_next)++;
        return;
    }
    for (k = 0u; k < n && *io_next < acnt; ++k) {
        skip_part(p, ty->kind == WASMCC_CX_ARRAY ? ty->elem : ty->field_types[k], args, acnt, io_next);
    }
}

/* Gives an array type without a size the size that its initialiser needs. */
const wasmcc_cx_type *cx_complete_array(
    cx_parser *p, const wasmcc_cx_type *ty, wasmcc_cx_expr **args, size_t acnt)
{
    size_t n = 0u, next = 0u;
    if (ty == NULL || ty->kind != WASMCC_CX_ARRAY || ty->array_len != 0u || acnt == 0u) return ty;
    if (acnt == 1u && args[0]->kind == WASMCC_CXEXPR_BRACED_INIT && args[0]->as.braced_init.elem_count == 1u &&
        is_string_for(args[0]->as.braced_init.elems[0], ty)) {
        args = args[0]->as.braced_init.elems;
    }
    if (acnt == 1u && is_string_for(args[0], ty)) {
        n = args[0]->type->array_len;
    } else {
        while (next < acnt) {
            const size_t at = next;
            skip_part(p, ty->elem, args, acnt, &next);
            if (next == at) {
                cx_error_types(p, args[at]->span, "too many values for '%1'", NULL, ty, NULL);
                break;
            }
            n++;
        }
    }
    return wasmcc_cx_type_array(p->arena, ty->elem, (uint32_t)n);
}

/* Adds the values for one part of a plain aggregate. */
static void list_part(
    cx_parser *p, value_items *items, const wasmcc_cx_type *ty, uint32_t offset, const wasmcc_c_field *fld,
    wasmcc_cx_expr **args, size_t acnt, size_t *io_next)
{
    wasmcc_cx_expr *a = args[*io_next];
    if (takes_several(p, ty, a)) {
        list_values(p, items, ty, offset, args, acnt, io_next);
        return;
    }
    (*io_next)++;
    if (a->kind == WASMCC_CXEXPR_BRACED_INIT && cx_is_aggregate_ty(ty) &&
        !(a->as.braced_init.elem_count == 1u && is_string_for(a->as.braced_init.elems[0], ty))) {
        size_t next = 0u;
        list_values(p, items, ty, offset, a->as.braced_init.elems, a->as.braced_init.elem_count, &next);
        if (next < a->as.braced_init.elem_count) {
            cx_error_types(p, a->as.braced_init.elems[next]->span, "too many values for '%1'", NULL, ty, NULL);
        }
        return;
    }
    if (a->kind == WASMCC_CXEXPR_BRACED_INIT && ty->kind == WASMCC_CX_ARRAY) a = a->as.braced_init.elems[0];
    if (is_string_for(a, ty)) {
        if (a->type->array_len - 1u > ty->array_len) {
            cx_error_types(p, a->span, "this string is too long for '%1'", NULL, ty, NULL);
        }
        add_item(p, items, offset, fld, ty, a);
        return;
    }
    cx_check_narrowing(p, ty, a);
    add_item(p, items, offset, fld, ty, convert_init(p, ty, a));
}

/* Adds the values for a plain aggregate, with its default member initialisers. */
static void list_values(
    cx_parser *p, value_items *items, const wasmcc_cx_type *ty, uint32_t offset,
    wasmcc_cx_expr **args, size_t acnt, size_t *io_next)
{
    size_t k;
    if (ty->kind == WASMCC_CX_ARRAY) {
        for (k = 0u; k < ty->array_len; ++k) {
            if (*io_next >= acnt && !cx_has_default_init(ty)) return;
            if (*io_next < acnt) {
                list_part(p, items, ty->elem, offset + (uint32_t)(k * ty->elem->c_type->size), NULL, args, acnt, io_next);
            } else {
                list_values(p, items, ty->elem, offset + (uint32_t)(k * ty->elem->c_type->size), NULL, 0u, io_next);
            }
        }
        return;
    }
    for (k = 0u; k < ty->field_count && k < ty->c_type->field_count; ++k) {
        const wasmcc_c_field *fld = &ty->c_type->fields[k];
        const wasmcc_cx_type *ft = ty->field_types[k];
        wasmcc_cx_expr *di;
        size_t next = 0u;
        if (is_unnamed_bits(ty, k)) continue;
        if (*io_next < acnt) {
            list_part(p, items, ft, offset + fld->offset, fld, args, acnt, io_next);
            if (ty->kind == WASMCC_CX_UNION) return;
            continue;
        }
        di = default_member_init(ty, fld->name);
        if (di != NULL) {
            di = cx_use_deferred(p, di, NULL);
            if (wasmcc_cx_type_is_scalar(ft)) di = convert_init(p, ft, di); /* it need not stand in braces */
            list_part(p, items, ft, offset + fld->offset, fld, &di, 1u, &next);
            if (ty->kind == WASMCC_CX_UNION) return;
        } else if (wasmcc_cx_type_is_ref(ft)) {
            cx_error_with(p, cx_peek_n(p, -1)->span, "'%1' is a reference, so it needs a value here", NULL, fld->name, NULL, NULL);
        } else if (ty->kind != WASMCC_CX_UNION && cx_has_default_init(ft)) {
            list_values(p, items, ft, offset + fld->offset, NULL, 0u, &next);
        }
    }
}

/* Builds the value list of a plain object; it can become constant data. */
static wasmcc_cx_expr *plain_list(
    cx_parser *p, const wasmcc_cx_type *ty, wasmcc_cx_expr **args, size_t acnt, wasmcc_span sp)
{
    value_items items = { NULL, 0u, 0u };
    wasmcc_cx_expr *il = empty_list(p, ty, sp);
    size_t next = 0u;
    if (ty->unqual_self != NULL && ty->kind != WASMCC_CX_ARRAY) ty = ty->unqual_self;
    list_values(p, &items, ty, 0u, args, acnt, &next);
    if (next < acnt) cx_error_types(p, args[next]->span, "too many values for '%1'", NULL, ty, NULL);
    il->as.init_list.items = items.v;
    il->as.init_list.item_count = items.cnt;
    return il;
}

/* ---------- Other objects ---------- */

/* Initialises an aggregate part by part from the values left in args. */
static void init_from_values(
    cx_parser *p, const cx_stmt_list *out, wasmcc_cx_expr *obj,
    wasmcc_cx_expr **args, size_t acnt, size_t *io_next, wasmcc_span sp)
{
    const wasmcc_cx_type *ty = obj->type;
    size_t k;
    if (ty->kind == WASMCC_CX_ARRAY) {
        for (k = 0u; k < ty->array_len && *io_next < acnt; ++k) {
            init_part(p, out, element_at(p, obj, k, sp), args, acnt, io_next, sp);
        }
        if (k < ty->array_len) init_rest_of_array(p, out, obj, k, NULL, CXINIT_LIST, sp);
        return;
    }
    for (k = 0u; k < ty->field_count && k < ty->c_type->field_count; ++k) {
        wasmcc_cx_expr *part = member_of(p, obj, k, sp);
        wasmcc_cx_expr *di;
        if (is_unnamed_bits(ty, k)) continue;
        if (*io_next < acnt) {
            init_part(p, out, part, args, acnt, io_next, sp);
            if (ty->kind == WASMCC_CX_UNION) return;
            continue;
        }
        di = default_member_init(ty, part->as.member.field_name);
        if (di != NULL) cx_init_member_default(p, out, part, di, NULL, sp);
        else if (ty->kind != WASMCC_CX_UNION) cx_init_object(p, out, part, NULL, 0u, CXINIT_LIST, sp);
        if (ty->kind == WASMCC_CX_UNION && di != NULL) return;
    }
}

/* Uses a constructor that takes an initializer list when every value fits its element type. */
static int init_from_list_ctor(
    cx_parser *p, const cx_stmt_list *out, wasmcc_cx_expr *obj,
    wasmcc_cx_expr **args, size_t acnt, int allow_explicit, wasmcc_span sp)
{
    const wasmcc_cx_type *ty = obj->type, *elem = NULL;
    wasmcc_cx_member *m = cx_find_list_ctor(p, ty, args, acnt, allow_explicit, &elem, sp);
    wasmcc_cx_expr *list;
    wasmcc_cx_expr **cargs = &list;
    size_t ccnt = 1u;
    if (m == NULL) return 0;
    cx_check_member_access(p, ty, m, sp);
    cx_use_fn(p, m->sym, sp);
    list = cx_build_initializer_list_expr(p, m->type->params[0], elem, args, acnt, sp);
    cx_add_default_args(p, m->type, m->sym, &cargs, &ccnt);
    cx_append_expr(p, out, cx_make_ctor_call_with_this(
        p, m->sym, m->type, cx_make_addr_of(p, obj, sp), cargs, ccnt, sp), sp);
    return 1;
}

/* Says whether the program wrote the body of the default constructor. */
static int has_own_default_ctor(const wasmcc_cx_class_info *ci)
{
    size_t i;
    for (i = 0u; i < ci->member_count; ++i) {
        const wasmcc_cx_member *m = &ci->members[i];
        if (m->kind == WASMCC_CXMEM_CTOR && !m->is_defaulted && m->type != NULL &&
            (m->type->param_count == 0u || (m->sym != NULL && m->sym->default_args != NULL && m->sym->default_args[0] != NULL))) {
            return 1;
        }
    }
    return 0;
}

static void init_class_inside(
    cx_parser *p, const cx_stmt_list *out, wasmcc_cx_expr *obj,
    wasmcc_cx_expr **args, size_t acnt, cx_init_form form, wasmcc_span sp);

/* Initialises a class object, and reports one that needs another of its kind first, without end. */
static void init_class(
    cx_parser *p, const cx_stmt_list *out, wasmcc_cx_expr *obj,
    wasmcc_cx_expr **args, size_t acnt, cx_init_form form, wasmcc_span sp)
{
    if (p->init_depth >= CX_INIT_DEPTH_MAX) {
        cx_error_types(p, sp, "making '%1' from these values never ends", NULL, obj->type, NULL);
        return;
    }
    p->init_depth++;
    init_class_inside(p, out, obj, args, acnt, form, sp);
    p->init_depth--;
}

static void init_class_inside(
    cx_parser *p, const cx_stmt_list *out, wasmcc_cx_expr *obj,
    wasmcc_cx_expr **args, size_t acnt, cx_init_form form, wasmcc_span sp)
{
    const wasmcc_cx_type *ty = obj->type;
    const wasmcc_cx_type *uty = wasmcc_cx_type_unqual(p->arena, ty);
    int allow_explicit = form != CXINIT_COPY && form != CXINIT_COPY_LIST;
    int listed = form == CXINIT_LIST || form == CXINIT_COPY_LIST;
    int from_same = acnt == 1u && is_same_or_derived(p, args[0]->type, uty);
    const wasmcc_cx_class_info *ci = ty->cls;
    wasmcc_cx_member *cm;
    wasmcc_cx_sym *conv;
    size_t written = acnt, k;
    if (listed && acnt > 0u && ci->has_user_ctor &&
        init_from_list_ctor(p, out, obj, args, acnt, allow_explicit, sp)) {
        return;
    }
    if (from_same && cx_is_class_prvalue(args[0]) && wasmcc_cx_type_equal_unqual(args[0]->type, uty)) {
        append_init(p, out, obj, cx_take_prvalue(p, args[0]), sp);
        return;
    }
    if (acnt == 1u && !from_same && !(listed && cx_is_aggregate_ty(uty))) {
        conv = cx_find_conv_to_class(p, uty, args[0], allow_explicit, sp);
        if (conv != NULL) {
            wasmcc_cx_expr *value = cx_apply_conv_op(p, conv, args[0], sp);
            init_class(p, out, obj, &value, 1u, CXINIT_DIRECT, sp);
            return;
        }
    }
    if (acnt == 0u && form != CXINIT_DEFAULT && !has_own_default_ctor(ci)) {
        append_init(p, out, obj, empty_list(p, ty, sp), sp);
    }
    if (acnt > 0u && cx_is_aggregate_ty(uty) && !from_same && listed) {
        size_t next = 0u;
        init_from_values(p, out, obj, args, acnt, &next, sp);
        if (next < acnt) cx_error_types(p, args[next]->span, "too many values for '%1'", NULL, uty, NULL);
        return;
    }
    /* "T a = b" converts b once, so the constructor must take b as it is */
    cm = cx_select_class_ctor_ex(
        p, ty, &args, &acnt, allow_explicit, form == CXINIT_COPY && acnt == 1u && !from_same && is_class_type(args[0]->type), sp);
    if (from_same && form == CXINIT_COPY && (cm == NULL || cm->type == NULL || cm->type->param_count == 0u ||
                                             wasmcc_cx_type_equal_unqual(wasmcc_cx_type_strip_ref(cm->type->params[0]), uty))) {
        cx_warn_sliced(p, uty, args[0]);
    }
    if (cm != NULL && cm->sym != NULL) {
        for (k = 0u; listed && k < written && k < cm->type->param_count; ++k) {
            cx_check_narrowing(p, cm->type->params[k], args[k]);
        }
        cx_append_expr(p, out, cx_make_ctor_call_with_this(
            p, cm->sym, cm->type, cx_make_addr_of(p, obj, sp), args, acnt, sp), sp);
    } else if (acnt == 0u && ci->def_ctor_sym != NULL) {
        cx_append_expr(p, out, cx_make_ctor_call_with_this(
            p, ci->def_ctor_sym, NULL, cx_make_addr_of(p, obj, sp), NULL, 0u, sp), sp);
    } else if (from_same) {
        append_init(p, out, obj, cx_coerce_for_target(p, uty, args[0], sp), sp);
    } else if (acnt == 0u && ci->has_user_ctor && listed &&
               init_from_list_ctor(p, out, obj, args, 0u, allow_explicit, sp)) {
        return;
    } else if (acnt > 0u || ci->has_user_ctor || cx_lacks_default_ctor(p, uty)) {
        for (k = 0u; k < acnt; ++k) if (cx_type_is_dependent(args[k]->type)) return;
        if (acnt == 0u) cx_error_types(p, sp, "'%1' has no constructor without arguments", NULL, uty, NULL);
        else if (acnt == 1u && form == CXINIT_COPY && args[0]->type != NULL) cx_error_convert(p, uty, args[0], args[0]->span);
        else cx_error_no_ctor(p, uty, args, acnt, allow_explicit, sp);
    }
}

/* Says whether a lambda object of type ty is made from values that include a captured array. */
static int captures_array(const wasmcc_cx_type *ty, wasmcc_cx_expr *const *args, size_t acnt)
{
    size_t k;
    if (ty->cls == NULL || !ty->cls->is_lambda) return 0;
    for (k = 0u; k < acnt && k < ty->field_count; ++k) {
        if (is_same_array(ty->field_types[k], args[k]->type)) return 1;
    }
    return 0;
}

/* Appends the statements that initialise obj from args; form says how the program wrote them. */
void cx_init_object(
    cx_parser *p, const cx_stmt_list *out, wasmcc_cx_expr *obj,
    wasmcc_cx_expr **args, size_t acnt, cx_init_form form, wasmcc_span sp)
{
    const wasmcc_cx_type *ty = obj->type;
    const wasmcc_cx_type *elem = NULL;
    if (ty == NULL) return;
    if (acnt == 1u && args[0]->kind == WASMCC_CXEXPR_BRACED_INIT &&
        (form == CXINIT_COPY || (form == CXINIT_DIRECT && !(is_class_type(ty) && ty->cls->has_user_ctor)) ||
         !cx_is_aggregate_ty(ty)) &&
        !wasmcc_cx_type_is_ref(ty) && !(is_class_type(ty) && form != CXINIT_COPY && ty->cls->has_user_ctor)) {
        const wasmcc_cx_expr *b = args[0];
        args = b->as.braced_init.elems;
        acnt = b->as.braced_init.elem_count;
        form = form == CXINIT_COPY ? CXINIT_COPY_LIST : CXINIT_LIST;
    }
    if (cx_is_init_list_type(ty, &elem) && (form == CXINIT_LIST || form == CXINIT_COPY_LIST) &&
        !(acnt == 1u && is_same_or_derived(p, args[0]->type, ty))) {
        append_init(p, out, obj, cx_build_initializer_list_expr(p, ty, elem, args, acnt, sp), sp);
        return;
    }
    if (cx_is_aggregate_ty(ty) && cx_type_is_plain(ty) && !captures_array(ty, args, acnt) &&
        (form == CXINIT_LIST || form == CXINIT_COPY_LIST || (form == CXINIT_DIRECT && acnt == 0u && !cx_lacks_default_ctor(p, ty))) &&
        !(acnt == 1u && (is_same_array(ty, args[0]->type) || is_string_for(args[0], ty) ||
                         (cx_type_is_record(ty) && cx_type_is_record(args[0]->type) && cx_can_convert(p, args[0], ty))))) {
        append_init(p, out, obj, plain_list(p, ty, args, acnt, sp), sp);
        return;
    }
    if (wasmcc_cx_type_is_ref(ty)) {
        wasmcc_cx_expr *value = acnt == 1u ? args[0] : NULL;
        if (acnt != 1u && (form == CXINIT_LIST || form == CXINIT_COPY_LIST)) {
            value = cx_make_object(p, ty->pointee, args, acnt, form, sp);
        }
        else if (form == CXINIT_LIST || form == CXINIT_COPY_LIST) cx_check_narrowing(p, ty, value);
        if (value == NULL) cx_error_always(p, sp, "a reference needs one value", NULL);
        else append_init(p, out, obj, cx_convert_arg(p, ty, value), sp);
        return;
    }
    if (ty->kind == WASMCC_CX_ARRAY) {
        size_t next = 0u;
        if (form == CXINIT_DEFAULT) {
            if (cx_has_default_init(ty)) init_rest_of_array(p, out, obj, 0u, NULL, form, sp);
            return;
        }
        if (acnt == 1u && is_string_for(args[0], ty)) {
            value_items items = { NULL, 0u, 0u };
            wasmcc_cx_expr *il = empty_list(p, ty, sp);
            list_part(p, &items, ty, 0u, NULL, args, 1u, &next);
            il->as.init_list.items = items.v;
            il->as.init_list.item_count = items.cnt;
            append_init(p, out, obj, il, sp);
            return;
        }
        if (acnt == 1u && is_same_array(ty, args[0]->type)) {
            if (cx_type_needs_copy_move_ctor(ty, args[0]->is_xvalue)) {
                init_rest_of_array(p, out, obj, 0u, args[0], CXINIT_COPY, sp);
            } else {
                cx_copy_block(p, out, obj, args[0], sp);
            }
            return;
        }
        init_from_values(p, out, obj, args, acnt, &next, sp);
        if (next < acnt) cx_error_types(p, args[next]->span, "too many values for '%1'", NULL, ty, NULL);
        return;
    }
    if (is_class_type(ty)) {
        init_class(p, out, obj, args, acnt, form, sp);
        return;
    }
    if (form == CXINIT_DEFAULT && acnt == 0u) return;
    if (acnt > 1u) {
        cx_error_types(p, args[1]->span, "too many values for '%1'", NULL, ty, NULL);
    } else if (acnt == 0u) {
        const wasmcc_cx_type *ut = wasmcc_cx_type_unqual(p->arena, ty);
        wasmcc_cx_expr *z = cx_int_lit(p, 0, wasmcc_cx_type_prim(WASMCC_CX_INT), sp);
        z->is_null_const = 1;
        append_init(p, out, obj, cx_type_is_record(ty) ? empty_list(p, ty, sp) : cx_make_cast(p, ut, z, sp), sp);
    } else {
        wasmcc_cx_expr *value = args[0];
        if (form == CXINIT_LIST || form == CXINIT_COPY_LIST) cx_check_narrowing(p, ty, value);
        if (form == CXINIT_DIRECT || form == CXINIT_LIST) { /* explicit conversions count too */
            wasmcc_cx_sym *conv = cx_type_is_record(value->type) ? cx_find_conv_op_sym(value->type, ty, 1) : NULL;
            if (conv != NULL) value = cx_apply_conv_op(p, conv, value, sp);
            if (value->type != NULL && value->type->kind == WASMCC_CX_NULLPTR && ty->kind == WASMCC_CX_BOOL) {
                value = cx_int_lit(p, 0, wasmcc_cx_type_prim(WASMCC_CX_BOOL), sp);
            }
        }
        if (form == CXINIT_LIST && ty->kind == WASMCC_CX_ENUM && ty->is_fixed_enum &&
            cx_can_convert(p, value, ty->enum_underlying) && !wasmcc_cx_type_is_float(value->type)) {
            value = cx_make_cast(p, wasmcc_cx_type_unqual(p->arena, ty), value, sp); /* as in std::byte b{1} */
        }
        append_init(p, out, obj, convert_init(p, ty, value), sp);
    }
}

/* Moves an initialisation of the whole of sym into its declaration when there is nothing else. */
static void fold_into_decl(wasmcc_cx_stmt **stmts, size_t *cnt, size_t at)
{
    const wasmcc_cx_expr *e;
    if (*cnt != at + 2u || stmts[at]->kind != WASMCC_CXSTMT_VAR_DECL ||
        stmts[at + 1u]->kind != WASMCC_CXSTMT_EXPR) {
        return;
    }
    e = stmts[at + 1u]->as.expr_stmt.expr;
    if (e == NULL || !e->is_init || stmts[at]->as.var_decl.init != NULL || e->as.binary.lhs->kind != WASMCC_CXEXPR_IDENT ||
        e->as.binary.lhs->as.ident.sym != stmts[at]->as.var_decl.sym) {
        return;
    }
    stmts[at]->as.var_decl.init = e->as.binary.rhs;
    (*cnt)--;
}

/* Builds an unnamed object of type ty; its full expression destroys it. */
wasmcc_cx_expr *cx_make_object(
    cx_parser *p, const wasmcc_cx_type *ty, wasmcc_cx_expr **args, size_t acnt, cx_init_form form, wasmcc_span sp)
{
    wasmcc_cx_stmt **stmts = NULL;
    size_t cnt = 0u, cap = 0u;
    cx_stmt_list out;
    wasmcc_cx_sym *tmp;
    ty = wasmcc_cx_type_unqual(p->arena, ty);
    if (acnt == 1u && !(form == CXINIT_LIST && ty->cls != NULL && ty->cls->has_user_ctor) &&
        cx_is_class_prvalue(args[0]) && wasmcc_cx_type_equal_unqual(args[0]->type, ty)) {
        return args[0];
    }
    if (ty->cls != NULL && ty->cls->is_abstract) {
        cx_error_abstract(p, ty, sp);
    }
    out.stmts = &stmts;
    out.cnt = &cnt;
    out.cap = &cap;
    tmp = cx_new_local(p, "_ctmp", ty);
    tmp->is_elided = 1;
    append(p, &out, cx_var_decl(p, tmp, NULL, sp));
    cx_init_object(p, &out, cx_ident_of(p, tmp, sp), args, acnt, form, sp);
    if (wasmcc_cx_type_has_dtor(ty)) own_temp(p, tmp, stmts[0], sp);
    else fold_into_decl(stmts, &cnt, 0u);
    return cx_stmt_expr(p, stmts, cnt, cx_ident_of(p, tmp, sp), sp);
}

/* Declares sym and initialises it; the caller ends the full expression and registers the destructor. */
void cx_init_variable(
    cx_parser *p, const cx_stmt_list *out, wasmcc_cx_sym *sym,
    wasmcc_cx_expr **args, size_t acnt, cx_init_form form, wasmcc_span sp)
{
    size_t at = *out->cnt;
    append(p, out, cx_var_decl(p, sym, NULL, sp));
    cx_init_object(p, out, cx_ident_of(p, sym, sp), args, acnt, form, sp);
    fold_into_decl(*out->stmts, out->cnt, at);
}

static int is_int_or_enum(const wasmcc_cx_type *ty)
{
    return wasmcc_cx_type_is_int(ty) || ty->kind == WASMCC_CX_ENUM;
}

/* Replaces the integer constants in a list of values by literals. */
static void fold_items(cx_parser *p, wasmcc_cx_expr *list)
{
    size_t i;
    int64_t val;
    if (list->kind != WASMCC_CXEXPR_INIT_LIST) return;
    for (i = 0u; i < list->as.init_list.item_count; ++i) {
        wasmcc_cx_init_item *it = &list->as.init_list.items[i];
        wasmcc_cx_expr *v = it->value;
        fold_items(p, v);
        if (v->kind == WASMCC_CXEXPR_INT_LIT || v->type == NULL || !is_int_or_enum(v->type)) continue;
        if (cx_eval_int(v, &val)) it->value = cx_int_lit(p, val, wasmcc_cx_type_unqual(p->arena, v->type), v->span);
    }
}

/* Initialises a variable that lives to the end of the program; returns its value when that is constant data. */
wasmcc_cx_expr *cx_init_static(
    cx_parser *p, const cx_stmt_list *out, wasmcc_cx_sym *sym,
    wasmcc_cx_expr **args, size_t acnt, cx_init_form form, wasmcc_span sp)
{
    size_t at = *out->cnt, mark = p->full_temp_count;
    const wasmcc_cx_type *ty;
    wasmcc_cx_expr *e;
    int64_t val;
    if (wasmcc_cx_type_is_ref(sym->type) && acnt == 1u && !args[0]->is_xvalue && !cx_is_lvalue_expr(args[0]) &&
        !wasmcc_cx_type_is_ref(args[0]->type != NULL ? args[0]->type : sym->type->pointee) &&
        (args[0]->type == NULL || args[0]->type->kind != WASMCC_CX_FUNC) &&
        args[0]->kind != WASMCC_CXEXPR_STR_LIT && args[0]->kind != WASMCC_CXEXPR_OVERLOAD_SET) {
        wasmcc_cx_sym *obj = cx_new_local(p, "_robj", wasmcc_cx_type_unqual(p->arena, sym->type->pointee));
        wasmcc_cx_expr *id;
        if (cx_is_class_prvalue(args[0]) && cx_is_derived(p, args[0]->type, obj->type)) {
            obj->type = wasmcc_cx_type_unqual(p->arena, args[0]->type);
        }
        cx_add_static_object(p, obj, cx_init_static(p, out, obj, args, 1u, form, sp), sp);
        cx_register_exit_dtor(p, out, obj, sp);
        id = cx_ident_of(p, obj, sp);
        if (sym->type->kind == WASMCC_CX_RREF) id = cx_make_xvalue_wrap(p, id, sp);
        return cx_init_static(p, out, sym, &id, 1u, form, sp);
    }
    cx_init_object(p, out, cx_ident_of(p, sym, sp), args, acnt, form, sp);
    if (*out->cnt != at + 1u || p->full_temp_count != mark || (*out->stmts)[at]->kind != WASMCC_CXSTMT_EXPR) return NULL;
    e = (*out->stmts)[at]->as.expr_stmt.expr;
    if (!e->is_init || e->as.binary.lhs->kind != WASMCC_CXEXPR_IDENT || e->as.binary.lhs->as.ident.sym != sym) {
        return NULL;
    }
    fold_items(p, e->as.binary.rhs);
    ty = wasmcc_cx_type_unqual(p->arena, sym->type);
    if (is_int_or_enum(ty) && cx_eval_int(cx_make_cast(p, ty, e->as.binary.rhs, sp), &val)) {
        e->as.binary.rhs = cx_int_lit(p, val, ty, sp);
    } else if ((ty->kind == WASMCC_CX_PTR || ty->kind == WASMCC_CX_NULLPTR || ty->kind == WASMCC_CX_MEMPTR) &&
               cx_eval_int(e->as.binary.rhs, &val)) { /* null, or the place of a member */
        e->as.binary.rhs = cx_make_cast(p, ty, cx_int_lit(p, val, wasmcc_cx_type_prim(WASMCC_CX_INT), sp), sp);
    } else if (ty->kind == WASMCC_CX_BOOL || !cx_is_static_init_const(e->as.binary.rhs)) {
        return NULL;
    }
    (*out->cnt)--;
    return e->as.binary.rhs;
}

/* Gives sym static storage; init is its constant data, if any. */
void cx_add_static_object(cx_parser *p, wasmcc_cx_sym *sym, wasmcc_cx_expr *init, wasmcc_span sp)
{
    wasmcc_cx_decl *d = (wasmcc_cx_decl *)wasmcc_arena_calloc(p->arena, 1u, sizeof(wasmcc_cx_decl));
    sym->kind = WASMCC_CXSYM_GLOBAL;
    sym->is_static = 1;
    d->kind = WASMCC_CXDECL_GLOBAL_VAR;
    d->sym = sym;
    d->span = sp;
    d->init = init;
    if (p->cur_tu != NULL && p->cur_tu_cap != NULL) cx_append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
}

/* Has the program destroy sym when it ends. */
void cx_register_exit_dtor(cx_parser *p, const cx_stmt_list *out, wasmcc_cx_sym *sym, wasmcc_span sp)
{
    wasmcc_cx_expr **args;
    cx_check_dtor(p, sym->type, sp);
    if (!wasmcc_cx_type_has_dtor(sym->type)) return;
    args = (wasmcc_cx_expr **)wasmcc_arena_alloc(p->arena, sizeof(wasmcc_cx_expr *));
    args[0] = cx_make_addr_of(p, cx_ident_of(p, cx_synth_global_dtor_fn(p, sym, sym->type, sp), sp), sp);
    cx_append_expr(p, out, cx_make_call_expr(p, cx_get_rt_atexit(p), args, 1u, sp), sp);
}

/* Makes a braced list into a std::initializer_list of its first value's type. */
wasmcc_cx_expr *cx_list_value(cx_parser *p, const wasmcc_cx_expr *list, wasmcc_span sp)
{
    wasmcc_cx_expr **v = list->as.braced_init.elems, *none;
    const wasmcc_cx_type *elem = NULL, *ty;
    if (list->as.braced_init.elem_count > 0u && v[0]->type != NULL) {
        elem = wasmcc_cx_type_unqual(p->arena, wasmcc_cx_type_decay(p->arena, v[0]->type));
    }
    ty = elem != NULL ? cx_init_list_of(p, elem, sp) : NULL;
    if (ty != NULL) return cx_build_initializer_list_expr(p, ty, elem, v, list->as.braced_init.elem_count, sp);
    if (elem == NULL) cx_error_always(p, sp, "the type of an empty list is not known", NULL);
    none = cx_int_lit(p, 0, wasmcc_cx_type_prim(WASMCC_CX_INT), sp);
    return none;
}

static int is_in_function(const cx_parser *p)
{
    const cx_scope *s = p->scope;
    while (s != NULL && s->kind != CXSCOPE_FUNC) s = s->parent;
    return s != NULL;
}

/* Works out a declared type that depends on the initialiser: auto, T without arguments or T[]. */
static const wasmcc_cx_type *deduce_decl_type(
    cx_parser *p, const cx_decl_specs *ds, const wasmcc_cx_type *ty,
    wasmcc_cx_expr ***io_args, size_t *io_acnt, cx_init_form *io_form, wasmcc_span sp)
{
    wasmcc_cx_expr **args = *io_args;
    if (ds->ctad_td != NULL) {
        int listed = *io_form == CXINIT_LIST || *io_form == CXINIT_COPY_LIST;
        const wasmcc_cx_type *ct = cx_deduce_ctad_class(p, ds->ctad_td, args, *io_acnt, listed, sp);
        if (ct == NULL) {
            size_t k;
            for (k = 0u; k < *io_acnt; ++k) if (cx_type_is_dependent(args[k]->type)) return cx_unknown_type(p);
            if (*io_acnt == 0u) {
                cx_error_with(p, ds->ctad_span, "'%1' needs template arguments", "write '%1<...>'", ds->ctad_td->name, NULL, NULL);
            } else {
                cx_error_with(p, ds->ctad_span, "the template arguments of '%1' do not follow from these values", "write '%1<...>'",
                              ds->ctad_td->name, NULL, NULL);
            }
            return cx_unknown_type(p);
        }
        return ds->auto_const ? wasmcc_cx_type_qual(p->arena, ct, 1, 0) : ct;
    }
    if (!ds->is_auto) return cx_complete_array(p, ty, args, *io_acnt);
    if (*io_form == CXINIT_COPY_LIST) {
        wasmcc_cx_expr *list = cx_alloc_expr(p, WASMCC_CXEXPR_BRACED_INIT, sp);
        list->as.braced_init.elems = args;
        list->as.braced_init.elem_count = *io_acnt;
        args = (wasmcc_cx_expr **)wasmcc_arena_alloc(p->arena, sizeof(wasmcc_cx_expr *));
        p->in_static_list = ds->is_static || !is_in_function(p);
        args[0] = cx_list_value(p, list, sp);
        p->in_static_list = 0;
        *io_args = args;
        *io_acnt = 1u;
        *io_form = CXINIT_COPY;
    }
    if (*io_acnt != 1u) {
        cx_error_always(p, sp, "an auto variable needs one value", NULL);
        return cx_unknown_type(p);
    }
    if (args[0]->kind == WASMCC_CXEXPR_OVERLOAD_SET) args[0] = cx_decay(p, args[0]);
    return cx_deduce_auto_type(p, ds, ty, args[0]);
}

/* Makes the type of a constexpr variable const. */
const wasmcc_cx_type *cx_const_object(cx_parser *p, const wasmcc_cx_type *ty)
{
    if (ty->is_const || wasmcc_cx_type_is_ref(ty) || ty->kind == WASMCC_CX_FUNC) return ty;
    if (ty->kind == WASMCC_CX_ARRAY) {
        const wasmcc_cx_type *elem = cx_const_object(p, ty->elem);
        return elem == ty->elem ? ty : wasmcc_cx_type_array(p->arena, elem, ty->array_len);
    }
    return wasmcc_cx_type_qual(p->arena, ty, 1, 0);
}

/* Gives the full type of a variable, which its initialiser may decide. */
const wasmcc_cx_type *cx_complete_decl_type(
    cx_parser *p, const cx_decl_specs *ds, const wasmcc_cx_type *ty,
    wasmcc_cx_expr ***io_args, size_t *io_acnt, cx_init_form *io_form, wasmcc_span sp)
{
    ty = deduce_decl_type(p, ds, ty, io_args, io_acnt, io_form, sp);
    return ds->is_constexpr && ty != NULL ? cx_const_object(p, ty) : ty;
}

/* Records the value of a constant for constant expressions; init or the statements from start on give it. */
wasmcc_cx_expr *cx_record_constant(
    cx_parser *p, wasmcc_cx_sym *sym, wasmcc_cx_expr *init, const cx_stmt_list *out, size_t start, wasmcc_span sp)
{
    if (sym->is_constexpr && !wasmcc_cx_type_is_int(sym->type)) {
        if (!cx_eval_object(p, sym, init, *out->stmts + start, *out->cnt - start)) {
            cx_error_constant(p, init, sp, "the value of a constexpr variable must be a constant");
        }
        return init;
    }
    if (init == NULL && sym->is_constexpr && *out->cnt > start &&
        !cx_eval_object(p, sym, init, *out->stmts + start, *out->cnt - start) &&
        (p->diags == NULL || p->diags->error_count == 0u)) {
        cx_error_constant(p, NULL, sp, "the value of a constexpr variable must be a constant");
    }
    if (init == NULL || !sym->type->is_const) return init;
    if (!cx_eval_const(p, init, &sym->const_int_val)) {
        if (sym->is_constexpr) {
            cx_error_constant(p, init, init->span, "the value of a constexpr variable must be a constant");
        }
        return init;
    }
    sym->has_const_int = 1;
    if (!sym->is_constexpr || init->kind == WASMCC_CXEXPR_INT_LIT || !wasmcc_cx_type_is_int(sym->type)) return init;
    return cx_int_lit(p, sym->const_int_val, wasmcc_cx_type_unqual(p->arena, sym->type), sp);
}

static void name_static_array(cx_parser *p, wasmcc_cx_sym *sym, wasmcc_cx_expr *init, wasmcc_span sp)
{
    sym->mangled_name = cx_fmt_temp_name(p, "__wasmcc_list_", p->temp_counter++);
    cx_add_static_object(p, sym, init, sp);
}

/* Makes constant data into the list of values of an object of type ty; NULL when static data cannot hold it. */
static wasmcc_cx_expr *data_list(cx_parser *p, const wasmcc_cx_type *ty, const wasmcc_cx_const_data *d, wasmcc_span sp)
{
    const wasmcc_cx_type *ptr = wasmcc_cx_type_ptr(p->arena, wasmcc_cx_type_prim(WASMCC_CX_VOID));
    wasmcc_cx_expr *il = empty_list(p, ty, sp);
    wasmcc_cx_init_item *items;
    size_t cnt = 0u, r = 0u;
    uint32_t at = 0u;
    items = (wasmcc_cx_init_item *)wasmcc_arena_calloc(p->arena, (size_t)d->size / 2u + 4u, sizeof(*items));
    while (at < d->size) {
        wasmcc_cx_init_item *it = &items[cnt];
        uint32_t size = at % 4u == 0u && d->size - at >= 4u ? 4u : 1u, word;
        it->offset = at;
        if (r < d->ref_count && d->refs[r].offset == at) {
            const wasmcc_cx_const_ref *ref = &d->refs[r++];
            it->target_type = ptr;
            if (ref->sym != NULL) {
                if (ref->sym->is_list_array && ref->sym->kind != WASMCC_CXSYM_GLOBAL) {
                    wasmcc_cx_expr *values = data_list(p, ref->sym->type, ref->sym->const_data, sp);
                    if (values == NULL) return NULL;
                    name_static_array(p, (wasmcc_cx_sym *)ref->sym, values, sp);
                }
                if (ref->sym->kind != WASMCC_CXSYM_FUNC && ref->sym->kind != WASMCC_CXSYM_GLOBAL) return NULL;
                it->value = cx_ident_of(p, (wasmcc_cx_sym *)ref->sym, sp);
                it->is_address = 1;
                it->addend = ref->addend;
            } else {
                if (ref->addend != 0u) return NULL;
                it->value = (wasmcc_cx_expr *)ref->lit;
            }
            ++cnt;
            at += 4u;
            continue;
        }
        if (!cx_const_data_word(d, at, size, &word)) return NULL;
        at += size;
        if (word == 0u) continue;
        it->target_type = wasmcc_cx_type_prim(size == 4u ? WASMCC_CX_UINT : WASMCC_CX_UCHAR);
        it->value = cx_int_lit(p, (int64_t)word, it->target_type, sp);
        ++cnt;
    }
    il->as.init_list.items = items;
    il->as.init_list.item_count = cnt;
    return il;
}

/* Gives the arrays behind the lists of a static object static storage, and destroys them at exit. */
static void settle_lists(cx_parser *p, const cx_stmt_list *out, wasmcc_span sp)
{
    cx_static_array *a = p->static_arrays;
    p->static_arrays = NULL;
    for (; a != NULL; a = a->next) {
        if (a->sym->kind != WASMCC_CXSYM_GLOBAL) name_static_array(p, a->sym, NULL, sp);
        a->decl->kind = WASMCC_CXSTMT_EMPTY;
        cx_register_exit_dtor(p, out, a->sym, sp);
    }
}

/* Turns the code that initialises a static object into data when its value is constant. */
static void settle_static(
    cx_parser *p, wasmcc_cx_sym *sym, wasmcc_cx_expr **io_init, const cx_stmt_list *out, size_t mark, wasmcc_span sp)
{
    const wasmcc_cx_const_data *d = sym->const_data;
    wasmcc_cx_expr *il;
    if (*out->cnt == 0u) {
        if (d == NULL && !sym->has_const_int && sym->type->is_const && *io_init != NULL) {
            sym->start_data = cx_eval_data(p, sym, *io_init, NULL, 0u, 1);
        }
        return;
    }
    if (p->full_temp_count != mark) return;
    if (d == NULL) d = cx_eval_data(p, sym, *io_init, *out->stmts, *out->cnt, 1);
    il = d != NULL ? data_list(p, sym->type, d, sp) : NULL;
    if (il == NULL) return;
    if (sym->type->is_const) sym->start_data = d;
    *io_init = il;
    *out->cnt = 0u;
}

/* Appends "if (!guard) { guard = 1; body }". */
static void append_once(
    cx_parser *p, const cx_stmt_list *out, wasmcc_cx_sym *guard, wasmcc_cx_stmt **body, size_t cnt, wasmcc_span sp)
{
    wasmcc_cx_stmt *if_s = cx_alloc_stmt(p, WASMCC_CXSTMT_IF, sp);
    wasmcc_cx_stmt *blk = cx_alloc_stmt(p, WASMCC_CXSTMT_BLOCK, sp);
    wasmcc_cx_expr *cond = cx_alloc_expr(p, WASMCC_CXEXPR_UNARY, sp);
    size_t cap = 0u, i;
    cx_stmt_list inner;
    inner.stmts = &blk->as.block.stmts;
    inner.cnt = &blk->as.block.count;
    inner.cap = &cap;
    cx_append_expr(p, &inner, cx_assign_expr(p, cx_ident_of(p, guard, sp), cx_int_lit(p, 1, guard->type, sp), sp), sp);
    for (i = 0u; i < cnt; ++i) append(p, &inner, body[i]);
    cond->as.unary.op = WASMCC_CUNOP_NOT;
    cond->as.unary.operand = cx_ident_of(p, guard, sp);
    cond->type = wasmcc_cx_type_prim(WASMCC_CX_BOOL);
    if_s->as.if_stmt.cond = cond;
    if_s->as.if_stmt.then_branch = blk;
    append(p, out, if_s);
}

/* Declares a static local variable, which is initialised when control first reaches it. */
void cx_init_local_static(
    cx_parser *p, const cx_stmt_list *out, wasmcc_cx_sym *sym,
    wasmcc_cx_expr **args, size_t acnt, cx_init_form form, size_t mark, wasmcc_span sp)
{
    wasmcc_cx_stmt **stmts = NULL;
    size_t cnt = 0u, cap = 0u;
    cx_stmt_list body;
    wasmcc_cx_sym *guard;
    wasmcc_cx_expr *init;
    body.stmts = &stmts;
    body.cnt = &cnt;
    body.cap = &cap;
    p->in_static_list = cx_holds_list(sym->type);
    init = cx_init_static(p, &body, sym, args, acnt, form, sp);
    p->in_static_list = 0;
    init = cx_record_constant(p, sym, init, &body, 0u, sp);
    settle_static(p, sym, &init, &body, mark, sp);
    settle_lists(p, &body, sp);
    sym->mangled_name = cx_fmt_temp_name(p, "__wasmcc_lstat_", p->temp_counter++);
    cx_add_static_object(p, sym, init, sp); /* not a C local: lambdas and local classes inside can use it */
    cx_register_exit_dtor(p, &body, sym, sp);
    if (cnt == 0u) return;
    cx_finish_temps(p, mark, &body, 0u, sp);
    guard = cx_new_local(p, "_guard_", wasmcc_cx_type_prim(WASMCC_CX_CHAR));
    guard->is_static = 1;
    append(p, out, cx_var_decl(p, guard, cx_int_lit(p, 0, guard->type, sp), sp));
    append_once(p, out, guard, stmts, cnt, sp);
}

static wasmcc_cx_decl *add_global_decl(cx_parser *p, wasmcc_cx_sym *sym, wasmcc_cx_expr *init, wasmcc_span sp)
{
    wasmcc_cx_decl *d = (wasmcc_cx_decl *)wasmcc_arena_calloc(p->arena, 1u, sizeof(wasmcc_cx_decl));
    d->kind = WASMCC_CXDECL_GLOBAL_VAR;
    d->sym = sym;
    d->span = sp;
    d->init = init;
    if (p->cur_tu != NULL && p->cur_tu_cap != NULL) cx_append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
    return d;
}

/* The value of constant sym of the function around this one, which no capture holds; NULL when it is not known. */
wasmcc_cx_expr *cx_outer_constant(cx_parser *p, wasmcc_cx_sym *sym, wasmcc_span sp)
{
    const wasmcc_cx_type *ty = wasmcc_cx_type_unqual(p->arena, sym->type);
    wasmcc_cx_expr *id = cx_ident_of(p, sym, sp), *init;
    int64_t n;
    double f;
    int kind;
    if (!sym->has_const_int && sym->const_data == NULL) return NULL;
    if (sym->has_const_int || is_int_or_enum(ty)) return cx_eval_int(id, &n) ? cx_int_lit(p, n, ty, sp) : NULL;
    kind = wasmcc_cx_type_is_arith(ty) ? cx_eval_number(id, &n, &f) : 0;
    if (kind == 2) {
        wasmcc_cx_expr *e = cx_alloc_expr(p, WASMCC_CXEXPR_FLOAT_LIT, sp);
        e->as.float_lit.val = f;
        e->type = ty;
        return e;
    }
    if (sym->static_copy == NULL) {
        init = data_list(p, sym->type, sym->const_data, sp);
        if (init == NULL) return NULL;
        sym->static_copy = (wasmcc_cx_sym *)wasmcc_arena_alloc(p->arena, sizeof(wasmcc_cx_sym));
        *sym->static_copy = *sym;
        sym->static_copy->mangled_name = cx_fmt_temp_name(p, "__wasmcc_const_", p->temp_counter++);
        cx_add_static_object(p, sym->static_copy, init, sp);
    }
    return cx_ident_of(p, sym->static_copy, sp);
}

/* Declares a global that another file defines. */
void cx_declare_global(cx_parser *p, wasmcc_cx_sym *sym, wasmcc_span sp)
{
    (void)add_global_decl(p, sym, NULL, sp);
}

/* Defines a global: its constant data, or the code that initialises it at start-up and destroys it at exit. */
void cx_define_global(
    cx_parser *p, wasmcc_cx_sym *sym, wasmcc_cx_expr **args, size_t acnt, cx_init_form form, wasmcc_span sp)
{
    wasmcc_cx_stmt *blk = cx_alloc_stmt(p, WASMCC_CXSTMT_BLOCK, sp);
    size_t cap = 0u, mark = p->full_temp_count;
    cx_stmt_list out;
    wasmcc_cx_decl *d;
    if (!cx_require_class(p, sym->type, sp)) return;
    d = add_global_decl(p, sym, NULL, sp);
    out.stmts = &blk->as.block.stmts;
    out.cnt = &blk->as.block.count;
    out.cap = &cap;
    p->in_static_list = cx_holds_list(sym->type);
    d->init = cx_init_static(p, &out, sym, args, acnt, form, sp);
    p->in_static_list = 0;
    d->init = cx_record_constant(p, sym, d->init, &out, 0u, sp);
    settle_static(p, sym, &d->init, &out, mark, sp);
    settle_lists(p, &out, sp);
    cx_register_exit_dtor(p, &out, sym, sp);
    cx_finish_temps(p, mark, &out, 0u, sp);
    if (blk->as.block.count == 0u) return;
    if (sym->is_inline) { /* every file that uses it has this code */
        wasmcc_cx_sym *guard = cx_new_local(p, "_guard_", wasmcc_cx_type_prim(WASMCC_CX_CHAR));
        wasmcc_cx_stmt *once = cx_alloc_stmt(p, WASMCC_CXSTMT_BLOCK, sp);
        size_t ocap = 0u, len = strlen(sym->mangled_name);
        char *name = (char *)wasmcc_arena_alloc(p->arena, len + 8u);
        memcpy(name, "__guard", 7u);
        memcpy(name + 7u, sym->mangled_name, len + 1u);
        guard->kind = WASMCC_CXSYM_GLOBAL;
        guard->mangled_name = name;
        guard->is_inline = 1;
        (void)add_global_decl(p, guard, NULL, sp);
        out.stmts = &once->as.block.stmts;
        out.cnt = &once->as.block.count;
        out.cap = &ocap;
        append_once(p, &out, guard, blk->as.block.stmts, blk->as.block.count, sp);
        blk = once;
    }
    cx_add_init_stmt(p, blk);
}

/* Builds the statement that initialises the object at obj_addr; NULL when there is nothing to do. */
wasmcc_cx_stmt *cx_emit_object_init_stmts_ex(
    cx_parser *p, wasmcc_cx_expr *obj_addr, const wasmcc_cx_type *ty,
    wasmcc_cx_expr **args, size_t acnt, int allow_explicit, wasmcc_span sp)
{
    wasmcc_cx_stmt *blk = cx_alloc_stmt(p, WASMCC_CXSTMT_BLOCK, sp);
    size_t cap = 0u;
    cx_stmt_list out;
    wasmcc_cx_expr *obj = obj_addr;
    if (ty == NULL || ty->cls == NULL) return NULL;
    if (obj_addr->kind == WASMCC_CXEXPR_UNARY && obj_addr->as.unary.op == WASMCC_CUNOP_ADDR &&
        obj_addr->as.unary.operand->type != NULL &&
        wasmcc_cx_type_equal_unqual(obj_addr->as.unary.operand->type, ty)) {
        obj = obj_addr->as.unary.operand;
    } else {
        obj = cx_alloc_expr(p, WASMCC_CXEXPR_UNARY, sp);
        obj->as.unary.op = WASMCC_CUNOP_DEREF;
        obj->as.unary.operand = cx_make_cast(p, wasmcc_cx_type_ptr(p->arena, ty), obj_addr, sp);
        obj->type = ty;
    }
    out.stmts = &blk->as.block.stmts;
    out.cnt = &blk->as.block.count;
    out.cap = &cap;
    cx_init_object(p, &out, obj, args, acnt,
                   acnt == 0u ? CXINIT_DEFAULT : allow_explicit ? CXINIT_DIRECT : CXINIT_COPY, sp);
    if (blk->as.block.count == 0u) return NULL;
    return blk->as.block.count == 1u ? blk->as.block.stmts[0] : blk;
}

wasmcc_cx_stmt *cx_emit_object_init_stmts(
    cx_parser *p, wasmcc_cx_expr *obj_addr, const wasmcc_cx_type *ty,
    wasmcc_cx_expr **args, size_t acnt, wasmcc_span sp)
{
    return cx_emit_object_init_stmts_ex(p, obj_addr, ty, args, acnt, 1, sp);
}

/* ---------- Initializer lists ---------- */

int cx_is_init_list_type(const wasmcc_cx_type *ty, const wasmcc_cx_type **out_elem)
{
    if (ty == NULL) return 0;
    ty = wasmcc_cx_type_strip_ref(ty);
    if (ty != NULL && ty->unqual_self != NULL) ty = ty->unqual_self;
    if (ty != NULL && ty->kind == WASMCC_CX_STRUCT && ty->tmpl_def != NULL &&
        ty->tmpl_arg_count >= 1u && ty->tmpl_args[0].kind == 0) {
        const cx_template_def *td = (const cx_template_def *)ty->tmpl_def;
        if (td->name != NULL && strcmp(td->name, "initializer_list") == 0) {
            if (out_elem != NULL) *out_elem = ty->tmpl_args[0].type;
            return 1;
        }
    }
    return 0;
}

static cx_template_def *std_template(const cx_parser *p, const char *name)
{
    const cx_namespace *ns = cx_find_child_ns(p->global_ns, "std", 1, 0);
    return ns != NULL ? cx_tmpl_canon(cx_lookup_template_in_scope_rec(ns->scope, name, 0)) : NULL;
}

/* The class std::name<args>; NULL when it has no definition. */
const wasmcc_cx_type *cx_std_class(
    cx_parser *p, const char *name, const wasmcc_cx_targ_desc *args, size_t acnt, wasmcc_span sp)
{
    cx_template_def *td = std_template(p, name);
    return td != NULL ? cx_instantiate_class_template(p, td, args, acnt, sp) : NULL;
}

/* Says whether ty was made from the class template std::name. */
int cx_is_std_class(const cx_parser *p, const wasmcc_cx_type *ty, const char *name)
{
    return ty->tmpl_def != NULL && cx_tmpl_canon((cx_template_def *)ty->tmpl_def) == std_template(p, name);
}

/* Finds std::initializer_list<elem>; NULL when <initializer_list> is not included. */
const wasmcc_cx_type *cx_init_list_of(cx_parser *p, const wasmcc_cx_type *elem, wasmcc_span sp)
{
    cx_template_def *td = std_template(p, "initializer_list");
    wasmcc_cx_targ_desc arg;
    if (td == NULL) {
        cx_error_always(p, sp, "a list of values needs <initializer_list>", "add #include <initializer_list>");
        return NULL;
    }
    memset(&arg, 0, sizeof(arg));
    arg.type = elem;
    return cx_instantiate_class_template(p, td, &arg, 1u, sp);
}

/* Builds the array behind an initializer list, which lives to the end of the full expression. */
wasmcc_cx_expr *cx_build_initializer_list_expr(
    cx_parser *p, const wasmcc_cx_type *il_ty, const wasmcc_cx_type *elem_ty,
    wasmcc_cx_expr *const *elems, size_t ecnt, wasmcc_span sp)
{
    const wasmcc_cx_type *list_ty = wasmcc_cx_type_unqual(p->arena, wasmcc_cx_type_strip_ref(il_ty));
    const wasmcc_cx_type *ce = wasmcc_cx_type_qual(p->arena, elem_ty, 1, 0);
    const wasmcc_cx_type *ptr_ty = wasmcc_cx_type_ptr(p->arena, ce);
    const wasmcc_cx_type *ul = wasmcc_cx_type_prim(WASMCC_CX_ULONG);
    wasmcc_cx_expr *cargs[2], *null_e;
    wasmcc_cx_stmt **stmts = NULL;
    size_t cnt = 0u, cap = 0u, k;
    cx_stmt_list out;
    wasmcc_cx_sym *list = cx_new_local(p, "_il_o", list_ty);
    const wasmcc_cx_type *saved_class = p->cur_class;
    const int is_static = p->in_static_list;
    out.stmts = &stmts;
    out.cnt = &cnt;
    out.cap = &cap;
    if (ecnt > 0u) {
        const wasmcc_cx_type *arr_ty = wasmcc_cx_type_array(p->arena, elem_ty, (uint32_t)ecnt);
        wasmcc_cx_sym *arr = cx_new_local(p, "_il_a", arr_ty);
        append(p, &out, cx_var_decl(p, arr, NULL, sp));
        if (is_static) {
            cx_static_array *node = (cx_static_array *)wasmcc_arena_alloc(p->arena, sizeof(cx_static_array));
            arr->is_list_array = 1;
            node->sym = arr;
            node->decl = stmts[0];
            node->next = p->static_arrays;
            p->static_arrays = node;
        }
        if (is_static || cx_type_is_record(elem_ty) || elem_ty->kind == WASMCC_CX_ARRAY) {
            p->in_static_list = is_static && cx_holds_list(elem_ty);
            for (k = 0u; k < ecnt; ++k) {
                wasmcc_cx_expr *v = elems[k];
                if (wasmcc_cx_type_is_scalar(elem_ty)) cx_check_narrowing(p, elem_ty, v);
                cx_init_object(p, &out, element_at(p, cx_ident_of(p, arr, sp), k, sp), &v, 1u, CXINIT_COPY, v->span);
            }
            p->in_static_list = is_static;
            if (!is_static && wasmcc_cx_type_has_dtor(arr_ty)) own_temp(p, arr, stmts[0], sp);
        } else {
            wasmcc_cx_expr *il = empty_list(p, arr_ty, sp);
            wasmcc_cx_init_item *items = (wasmcc_cx_init_item *)wasmcc_arena_calloc(
                p->arena, ecnt, sizeof(wasmcc_cx_init_item));
            for (k = 0u; k < ecnt; ++k) {
                items[k].offset = (uint32_t)(k * elem_ty->c_type->size);
                items[k].target_type = elem_ty;
                cx_check_narrowing(p, elem_ty, elems[k]);
                items[k].value = cx_convert_arg(p, wasmcc_cx_type_unqual(p->arena, elem_ty), elems[k]);
            }
            il->as.init_list.items = items;
            il->as.init_list.item_count = ecnt;
            stmts[0]->as.var_decl.init = il;
        }
        cargs[0] = cx_make_cast(p, ptr_ty, cx_decay(p, cx_ident_of(p, arr, sp)), sp);
    } else {
        null_e = cx_int_lit(p, 0, wasmcc_cx_type_prim(WASMCC_CX_INT), sp);
        cargs[0] = cx_make_cast(p, ptr_ty, null_e, sp);
    }
    cargs[1] = cx_int_lit(p, (int64_t)ecnt, ul, sp);
    append(p, &out, cx_var_decl(p, list, NULL, sp));
    p->cur_class = list_ty; /* the constructor is private to the library */
    cx_init_object(p, &out, cx_ident_of(p, list, sp), cargs, 2u, CXINIT_DIRECT, sp);
    p->cur_class = saved_class;
    return cx_stmt_expr(p, stmts, cnt, cx_ident_of(p, list, sp), sp);
}
