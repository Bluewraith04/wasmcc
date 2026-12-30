/* new and delete expressions and the allocation functions they call. */
#include "cpp_internal.h"

#include <string.h>

/* Memory from the plain allocation functions is aligned to this (__STDCPP_DEFAULT_NEW_ALIGNMENT__). */
#define NEW_ALIGN 16u

/* ---------- Allocation functions ---------- */

static const char *const fn_names[2][2] = {
    { "operator new", "operator new[]" }, { "operator delete", "operator delete[]" }
};

/* Linked names, by array form, then by the size and alignment arguments. */
static const char *const new_linked[2][2] = {
    { "_Znwm", "_ZnwmSt11align_val_t" }, { "_Znam", "_ZnamSt11align_val_t" }
};
static const char *const delete_linked[2][2][2] = {
    { { "_ZdlPv", "_ZdlPvSt11align_val_t" }, { "_ZdlPvm", "_ZdlPvmSt11align_val_t" } },
    { { "_ZdaPv", "_ZdaPvSt11align_val_t" }, { "_ZdaPvm", "_ZdaPvmSt11align_val_t" } }
};

/* Says whether name is that of an allocation function; such members are static. */
int cx_is_alloc_name(const char *name)
{
    size_t i;
    for (i = 0u; name != NULL && i < 4u; ++i) {
        if (strcmp(name, fn_names[i / 2u][i % 2u]) == 0) return 1;
    }
    return 0;
}

static const wasmicc_cx_type *void_ptr(cx_parser *p)
{
    return wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID));
}

/* Finds a global function by its linked name, or declares it as name. */
static wasmicc_cx_sym *global_fn(
    cx_parser *p, const char *linked, const char *name, const wasmicc_cx_type *ret,
    const wasmicc_cx_type *const *params, size_t cnt)
{
    wasmicc_span sp = { 0u, 0u, 0u };
    const wasmicc_cx_type **ptys;
    wasmicc_cx_decl *d;
    wasmicc_cx_sym *sym = cx_lookup_func_by_mangled(p->global_scope, linked);
    if (sym != NULL) return sym;
    ptys = (const wasmicc_cx_type **)wasmicc_arena_alloc(p->arena, cnt * sizeof(*ptys));
    memcpy(ptys, params, cnt * sizeof(*ptys));
    sym = cx_insert_sym_in(
        p, p->global_scope, name, wasmicc_cx_type_func(p->arena, ret, ptys, cnt, 0), WASMICC_CXSYM_FUNC, sp);
    sym->mangled_name = linked;
    sym->is_extern = 1;
    d = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
    d->kind = WASMICC_CXDECL_FUNC;
    d->sym = sym;
    d->span = sp;
    cx_append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
    return sym;
}

/* Declares the global functions that exist without <new>. */
void cx_declare_alloc_fns(cx_parser *p)
{
    const wasmicc_cx_type *none = wasmicc_cx_type_prim(WASMICC_CX_VOID);
    const wasmicc_cx_type *vp = void_ptr(p);
    const wasmicc_cx_type *params[2];
    size_t arr;
    if (p->alloc_fns_declared) return;
    p->alloc_fns_declared = 1;
    params[1] = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
    for (arr = 0u; arr < 2u; ++arr) {
        params[0] = params[1];
        (void)global_fn(p, new_linked[arr][0], fn_names[0][arr], vp, params, 1u);
        params[0] = vp;
        (void)global_fn(p, delete_linked[arr][0][0], fn_names[1][arr], none, params, 1u);
        (void)global_fn(p, delete_linked[arr][1][0], fn_names[1][arr], none, params, 2u);
    }
}

typedef struct alloc_set {
    wasmicc_cx_sym **v;
    size_t cnt;
    size_t cap;
    cx_template_def *tmpls;
    const wasmicc_cx_type *rec; /* the class that was searched, NULL for the global functions */
} alloc_set;

static const wasmicc_cx_type *class_of(const wasmicc_cx_type *t)
{
    while (t != NULL && t->kind == WASMICC_CX_ARRAY) t = t->elem;
    if (!cx_type_is_record(t)) return NULL;
    if (t->unqual_self != NULL) t = t->unqual_self;
    return t->cls != NULL ? t : NULL;
}

static alloc_set class_alloc_fns(cx_parser *p, const wasmicc_cx_type *ty, const char *name)
{
    alloc_set set;
    memset(&set, 0, sizeof(set));
    set.rec = class_of(ty);
    if (set.rec == NULL) return set;
    cx_collect_hierarchy_methods(set.rec, name, &set.v, &set.cnt, &set.cap, p->arena);
    set.tmpls = cx_find_class_member_template(set.rec, name);
    if (set.cnt == 0u && set.tmpls == NULL) set.rec = NULL;
    return set;
}

static alloc_set global_alloc_fns(cx_parser *p, const char *name)
{
    alloc_set set;
    memset(&set, 0, sizeof(set));
    cx_declare_alloc_fns(p);
    cx_collect_scope_cands_rec(p->global_scope, name, &set.v, &set.cnt, &set.cap, p->arena, 0);
    set.tmpls = cx_lookup_template_in_scope_rec(p->global_scope, name, 0);
    return set;
}

static void check_alloc_access(cx_parser *p, const wasmicc_cx_type *rec, const wasmicc_cx_sym *sym, wasmicc_span sp)
{
    const wasmicc_cx_type *owner = NULL;
    wasmicc_cx_access acc = WASMICC_CXACC_PUBLIC;
    const wasmicc_cx_member *cm = cx_find_member_in_hierarchy(rec, sym->name, -1, &owner, &acc);
    size_t i;
    if (cm == NULL) return;
    for (i = 0u; i < owner->cls->member_count; ++i) {
        if (owner->cls->members[i].sym == sym) cm = &owner->cls->members[i];
    }
    cx_check_member_access_combined(p, rec, owner, cm, acc, sp);
}

static int is_align_type(const wasmicc_cx_type *t)
{
    return t != NULL && t->kind == WASMICC_CX_ENUM && t->tag != NULL && strcmp(t->tag, "align_val_t") == 0;
}

static uint32_t align_of(const wasmicc_cx_type *t)
{
    return t->c_type != NULL && t->c_type->align > 0u ? t->c_type->align : 1u;
}

static uint32_t size_of(const wasmicc_cx_type *t)
{
    return t->c_type != NULL ? t->c_type->size : 0u;
}

static wasmicc_cx_expr *size_lit(cx_parser *p, uint64_t v, wasmicc_span sp)
{
    return cx_int_lit(p, (int64_t)v, wasmicc_cx_type_prim(WASMICC_CX_ULONG), sp);
}

static wasmicc_cx_expr **new_args(cx_parser *p, size_t n)
{
    return (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, n * sizeof(wasmicc_cx_expr *));
}

static const wasmicc_cx_sym *called_fn(const wasmicc_cx_expr *e)
{
    if (e->kind != WASMICC_CXEXPR_CALL || e->as.call.callee->kind != WASMICC_CXEXPR_IDENT) return NULL;
    return e->as.call.callee->as.ident.sym;
}

static int is_linked_as(const wasmicc_cx_sym *sym, const char *a, const char *b)
{
    return sym != NULL && (strcmp(sym->mangled_name, a) == 0 || strcmp(sym->mangled_name, b) == 0);
}

/* Calls the operator new that fits the element type and the placement arguments. */
static wasmicc_cx_expr *call_new(
    cx_parser *p, const wasmicc_cx_type *elem, int arr, int global, wasmicc_cx_expr *size,
    wasmicc_cx_expr **place, size_t pcnt, wasmicc_span sp)
{
    const wasmicc_cx_type *align_ty = NULL;
    uint32_t align = align_of(elem);
    wasmicc_cx_expr **args = new_args(p, pcnt + 2u);
    wasmicc_cx_expr *call;
    alloc_set set;
    size_t i, n = 0u;
    memset(&set, 0, sizeof(set));
    if (!global) set = class_alloc_fns(p, elem, fn_names[0][arr]);
    if (set.rec == NULL) set = global_alloc_fns(p, fn_names[0][arr]);
    args[n++] = size;
    if (align > NEW_ALIGN) {
        for (i = 0u; i < set.cnt; ++i) {
            const wasmicc_cx_type *fty = set.v[i]->type;
            if (fty->param_count == pcnt + 2u && is_align_type(fty->params[1])) align_ty = fty->params[1];
        }
        if (align_ty == NULL && set.rec == NULL && pcnt == 0u) {
            const wasmicc_cx_type *params[2];
            params[0] = params[1] = size->type;
            args[n++] = size_lit(p, align, sp);
            return cx_make_call_expr(
                p, global_fn(p, new_linked[arr][1], new_linked[arr][1], void_ptr(p), params, 2u), args, n, sp);
        }
        if (align_ty != NULL) args[n++] = cx_make_cast(p, align_ty, size_lit(p, align, sp), sp);
    }
    for (i = 0u; i < pcnt; ++i) args[n++] = place[i];
    call = cx_resolve_and_build_call_tmpl(
        p, set.v, set.cnt, set.tmpls, NULL, 0u, NULL, NULL, 0, 1, args, n, sp);
    if (set.rec != NULL && called_fn(call) != NULL) check_alloc_access(p, set.rec, called_fn(call), sp);
    return call;
}

typedef struct usual_delete {
    wasmicc_cx_sym *sym; /* NULL for the global function */
    const wasmicc_cx_type *rec;
    int sized;
    const wasmicc_cx_type *align_ty;
} usual_delete;

/* Says whether a member can be called by a delete expression, and with which arguments. */
static int is_usual_delete(wasmicc_cx_sym *sym, usual_delete *out)
{
    const wasmicc_cx_type *fty = sym->type;
    size_t k = 1u;
    memset(out, 0, sizeof(*out));
    out->sym = sym;
    if (fty->param_count == 0u || fty->params[0]->kind != WASMICC_CX_PTR) return 0;
    if (k < fty->param_count && fty->params[k]->kind == WASMICC_CX_ULONG) {
        out->sized = 1;
        k++;
    }
    if (k < fty->param_count && is_align_type(fty->params[k])) out->align_ty = fty->params[k++];
    return k == fty->param_count;
}

/* Finds the operator delete of the class of elem; sym is NULL when the global one is used. */
static usual_delete find_class_delete(cx_parser *p, const wasmicc_cx_type *elem, int arr, wasmicc_span sp)
{
    alloc_set set = class_alloc_fns(p, elem, fn_names[1][arr]);
    int over_aligned = align_of(elem) > NEW_ALIGN, best_rank = -1;
    usual_delete best, cur;
    size_t i;
    memset(&best, 0, sizeof(best));
    if (set.rec == NULL) return best;
    for (i = 0u; i < set.cnt; ++i) {
        int rank;
        if (!is_usual_delete(set.v[i], &cur)) continue;
        rank = ((cur.align_ty != NULL) == over_aligned ? 2 : 0) + (cur.sized ? 0 : 1);
        if (rank <= best_rank) continue;
        best = cur;
        best_rank = rank;
    }
    if (best.sym == NULL) {
        cx_error_types(p, sp, "'%1' has no operator delete that 'delete' can call", NULL, set.rec, NULL);
    } else {
        best.rec = set.rec;
    }
    return best;
}

/* Frees the memory of one object or array; size is NULL when it is not known. */
static wasmicc_cx_expr *call_delete(
    cx_parser *p, const wasmicc_cx_type *elem, int arr, const usual_delete *fn, wasmicc_cx_expr *ptr,
    wasmicc_cx_expr *size, wasmicc_span sp)
{
    wasmicc_cx_expr **args = new_args(p, 3u);
    wasmicc_cx_sym *sym = fn->sym;
    size_t n = 0u;
    args[n++] = cx_make_cast(p, void_ptr(p), ptr, sp);
    if (sym != NULL) {
        check_alloc_access(p, fn->rec, sym, sp);
        if (sym->is_deleted) cx_error_with(p, sp, "'%1' is deleted", NULL, sym->name, NULL, NULL);
        cx_use_fn(p, sym, sp);
        if (fn->sized) args[n++] = size;
        if (fn->align_ty != NULL) args[n++] = cx_make_cast(p, fn->align_ty, size_lit(p, align_of(elem), sp), sp);
    } else {
        int over_aligned = align_of(elem) > NEW_ALIGN;
        const char *linked = delete_linked[arr][size != NULL][over_aligned];
        const wasmicc_cx_type *params[3];
        params[0] = args[0]->type;
        params[1] = params[2] = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
        cx_declare_alloc_fns(p);
        if (size != NULL) args[n++] = size;
        if (over_aligned) args[n++] = size_lit(p, align_of(elem), sp);
        sym = global_fn(p, linked, linked, wasmicc_cx_type_prim(WASMICC_CX_VOID), params, n);
        if (over_aligned) args[n - 1u] = cx_make_cast(p, sym->type->params[n - 1u], args[n - 1u], sp);
    }
    return cx_make_call_expr(p, sym, args, n, sp);
}

/* ---------- Building blocks ---------- */

static wasmicc_cx_expr *binary(
    cx_parser *p, wasmicc_c_binop op, wasmicc_cx_expr *a, wasmicc_cx_expr *b, const wasmicc_cx_type *ty, wasmicc_span sp)
{
    wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
    e->as.binary.op = op;
    e->as.binary.lhs = a;
    e->as.binary.rhs = b;
    e->type = ty;
    return e;
}

static wasmicc_cx_expr *deref(cx_parser *p, const wasmicc_cx_type *ty, wasmicc_cx_expr *ptr, wasmicc_span sp)
{
    wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
    e->as.unary.op = WASMICC_CUNOP_DEREF;
    e->as.unary.operand = ptr;
    e->type = ty;
    return e;
}

static cx_stmt_list list_of(wasmicc_cx_stmt *block, size_t *cap)
{
    cx_stmt_list out;
    out.stmts = &block->as.block.stmts;
    out.cnt = &block->as.block.count;
    out.cap = cap;
    return out;
}

static void append(cx_parser *p, const cx_stmt_list *out, wasmicc_cx_stmt *s)
{
    if (s != NULL) cx_append_stmt(p, out->stmts, out->cnt, out->cap, s);
}

/* Appends "if (ptr) body". */
static void append_if_set(
    cx_parser *p, const cx_stmt_list *out, wasmicc_cx_sym *ptr, wasmicc_cx_stmt *body, wasmicc_span sp)
{
    wasmicc_cx_stmt *s = cx_alloc_stmt(p, WASMICC_CXSTMT_IF, sp);
    s->as.if_stmt.cond = binary(
        p, WASMICC_CBIN_NE, cx_ident_of(p, ptr, sp), cx_int_lit(p, 0, ptr->type, sp),
        wasmicc_cx_type_prim(WASMICC_CX_BOOL), sp);
    s->as.if_stmt.then_branch = body;
    append(p, out, s);
}

/* The place of the element count kept in front of an array, given the address of its first element. */
static wasmicc_cx_expr *stored_count(cx_parser *p, wasmicc_cx_sym *first, wasmicc_span sp)
{
    const wasmicc_cx_type *ul = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
    return deref(p, ul, cx_adjust_ptr_offset(
        p, cx_ident_of(p, first, sp), wasmicc_cx_type_ptr(p->arena, ul), -(int32_t)size_of(ul), sp), sp);
}

/* The bytes in front of an array that hold its element count; 0 when delete[] does not need it. */
static uint32_t count_space(cx_parser *p, const wasmicc_cx_type *elem, const usual_delete *fn)
{
    uint32_t space = size_of(wasmicc_cx_type_prim(WASMICC_CX_ULONG));
    (void)p;
    if (!wasmicc_cx_type_has_dtor(elem) && !fn->sized) return 0u;
    return align_of(elem) > space ? align_of(elem) : space;
}

static wasmicc_cx_expr *array_size(
    cx_parser *p, const wasmicc_cx_type *elem, wasmicc_cx_expr *count, uint32_t space, wasmicc_span sp)
{
    const wasmicc_cx_type *ul = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
    wasmicc_cx_expr *e = binary(p, WASMICC_CBIN_MUL, cx_make_cast(p, ul, count, sp), size_lit(p, size_of(elem), sp), ul, sp);
    return space == 0u ? e : binary(p, WASMICC_CBIN_ADD, e, size_lit(p, space, sp), ul, sp);
}

/* ---------- new ---------- */

typedef struct new_expr {
    const wasmicc_cx_type *elem;
    int is_array;
    int count_known;
    int64_t count;
    wasmicc_cx_expr *count_expr;
    wasmicc_cx_sym *count_sym;
    int global;
    wasmicc_cx_expr **place;
    size_t place_cnt;
    wasmicc_cx_expr **args;
    size_t arg_cnt;
    cx_init_form form;
    wasmicc_span span;
} new_expr;

/* Says whether the parenthesis here holds placement arguments and not the type. */
static int placement_ahead(const cx_parser *p)
{
    size_t k = 0u;
    int depth = 0;
    if (!cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) return 0;
    if (!cx_is_type_start_at(p, 1u)) return 1;
    for (;;) {
        const wasmicc_tok *t = cx_peek_n(p, k++);
        if (t->kind == WASMICC_TOK_EOF) return 0;
        if (t->kind != WASMICC_TOK_PUNCT) continue;
        if (t->subkind == WASMICC_CPPPUNCT_LPAREN) depth++;
        else if (t->subkind == WASMICC_CPPPUNCT_RPAREN && --depth == 0) break;
    }
    return cx_is_type_start_at(p, k);
}

/* Parses the pointer operators of a type written without parentheses. */
static const wasmicc_cx_type *parse_new_pointers(cx_parser *p, const wasmicc_cx_type *ty)
{
    for (;;) {
        int is_const = 0, is_volatile = 0;
        if (cx_match_punct(p, WASMICC_CPPPUNCT_STAR)) {
            ty = wasmicc_cx_type_ptr(p->arena, ty);
        } else if (cx_peek(p)->kind == WASMICC_TOK_IDENT && cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                   cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_COLONCOLON &&
                   cx_peek_n(p, 2u)->kind == WASMICC_TOK_PUNCT && cx_peek_n(p, 2u)->subkind == WASMICC_CPPPUNCT_STAR &&
                   cx_lookup_tag(p, cx_peek(p)->text) != NULL) {
            ty = wasmicc_cx_type_memptr(p->arena, cx_lookup_tag(p, cx_peek(p)->text), ty);
            cx_advance(p);
            cx_advance(p);
            cx_advance(p);
        } else {
            return ty;
        }
        for (;;) {
            if (cx_match_kw(p, WASMICC_CPPKW_CONST)) is_const = 1;
            else if (cx_match_kw(p, WASMICC_CPPKW_VOLATILE)) is_volatile = 1;
            else break;
        }
        if (is_const || is_volatile) ty = wasmicc_cx_type_qual(p->arena, ty, is_const, is_volatile);
    }
}

/* Parses the array bounds; all but the first are part of the element type. */
static void parse_new_bounds(cx_parser *p, new_expr *n)
{
    wasmicc_cx_expr **bounds = NULL;
    size_t cnt = 0u, cap = 0u;
    while (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACKET)) {
        wasmicc_cx_expr *b;
        cx_advance(p);
        b = cx_at_punct(p, WASMICC_CPPPUNCT_RBRACKET) ? NULL : cx_parse_expr(p);
        cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACKET, "expected ']'", "insert ']'");
        if (!n->is_array) {
            n->is_array = 1;
            n->count_expr = b;
        } else {
            bounds = (wasmicc_cx_expr **)wasmicc_arena_grow(p->arena, bounds, cnt, &cap, sizeof(*bounds), 4u);
            bounds[cnt++] = b;
        }
    }
    while (cnt > 0u) {
        const wasmicc_cx_expr *b = bounds[--cnt];
        int64_t len = 0;
        if (b == NULL || !cx_eval_int(b, &len) || len <= 0) {
            cx_error_at(p, n->span, "only the first array size of a new expression can vary", NULL);
            len = 1;
        }
        n->elem = wasmicc_cx_type_array(p->arena, n->elem, (uint32_t)len);
    }
}

static void parse_new(cx_parser *p, new_expr *n)
{
    cx_decl_specs ds;
    if (placement_ahead(p)) {
        cx_advance(p);
        cx_parse_arg_list(p, WASMICC_CPPPUNCT_RPAREN, &n->place, &n->place_cnt);
    }
    if (cx_match_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
        cx_declarator decl;
        cx_parse_decl_specs(p, &ds);
        n->elem = cx_parse_declarator(p, ds.type, 1, &decl);
        cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
    } else {
        cx_parse_decl_specs(p, &ds);
        n->elem = parse_new_pointers(p, ds.type);
        parse_new_bounds(p, n);
    }
    if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN) || cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        (void)cx_parse_init_clause(p, &n->args, &n->arg_cnt, &n->form);
    }
    if (ds.is_auto || ds.ctad_td != NULL) {
        n->elem = cx_complete_decl_type(p, &ds, n->elem, &n->args, &n->arg_cnt, &n->form, n->span);
    }
    (void)cx_require_class(p, n->elem, n->span);
    if (!n->is_array && n->elem->kind == WASMICC_CX_ARRAY) {
        const wasmicc_cx_type *arr = cx_complete_array(p, n->elem, n->args, n->arg_cnt);
        n->is_array = 1;
        n->elem = arr->elem;
        n->count_expr = size_lit(p, arr->array_len, n->span);
    }
}

/* The number of elements that the initialiser of an array gives a value. */
static uint32_t listed_elements(cx_parser *p, const new_expr *n)
{
    if (n->arg_cnt == 0u) return 0u;
    return cx_complete_array(p, wasmicc_cx_type_array(p->arena, n->elem, 0u), n->args, n->arg_cnt)->array_len;
}

/* The bytes to ask for; a count that does not fit asks for more than there can be. */
static wasmicc_cx_expr *requested_size(cx_parser *p, const cx_stmt_list *out, new_expr *n, uint32_t listed, uint32_t space)
{
    const wasmicc_cx_type *ul = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
    const wasmicc_cx_type *cty;
    uint32_t esz = size_of(n->elem);
    uint32_t most = (0xffffffffu - space) / (esz > 0u ? esz : 1u);
    wasmicc_cx_expr *bad, *pick;
    if (!n->is_array) return size_lit(p, esz, n->span);
    if (n->count_known) return size_lit(p, (uint64_t)n->count * esz + space, n->span);
    n->count_expr = cx_decay(p, cx_coerce_for_target(
        p, size_of(n->count_expr->type) > size_of(ul) ? wasmicc_cx_type_prim(WASMICC_CX_ULLONG) : ul,
        n->count_expr, n->span));
    cty = n->count_expr->type;
    n->count_sym = cx_new_local(p, "_nc", cty);
    append(p, out, cx_var_decl(p, n->count_sym, n->count_expr, n->span));
    if (esz <= 1u && space == 0u && listed == 0u && size_of(cty) <= size_of(ul)) {
        return cx_ident_of(p, n->count_sym, n->span);
    }
    bad = binary(p, WASMICC_CBIN_GT, cx_ident_of(p, n->count_sym, n->span), cx_int_lit(p, (int64_t)most, cty, n->span),
                 wasmicc_cx_type_prim(WASMICC_CX_BOOL), n->span);
    if (listed > 0u) {
        bad = binary(
            p, WASMICC_CBIN_LOGOR, bad,
            binary(p, WASMICC_CBIN_LT, cx_ident_of(p, n->count_sym, n->span), cx_int_lit(p, listed, cty, n->span),
                   bad->type, n->span),
            bad->type, n->span);
    }
    pick = cx_alloc_expr(p, WASMICC_CXEXPR_TERNARY, n->span);
    pick->as.ternary.cond = bad;
    pick->as.ternary.then_expr = size_lit(p, 0xffffffffu, n->span);
    pick->as.ternary.else_expr = array_size(p, n->elem, cx_ident_of(p, n->count_sym, n->span), space, n->span);
    pick->type = ul;
    return pick;
}

/* Sets the elements from listed on to zero bytes. */
static void append_zero_fill(
    cx_parser *p, const cx_stmt_list *out, const new_expr *n, wasmicc_cx_sym *first, uint32_t listed, wasmicc_cx_expr *count)
{
    const wasmicc_cx_type *ul = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
    wasmicc_cx_expr *fill = cx_alloc_expr(p, WASMICC_CXEXPR_BUILTIN_MEM_FILL, n->span);
    wasmicc_cx_expr *left = count;
    if (listed > 0u) left = binary(p, WASMICC_CBIN_SUB, count, size_lit(p, listed, n->span), ul, n->span);
    fill->as.mem_op.dst = cx_adjust_ptr_offset(
        p, cx_ident_of(p, first, n->span), void_ptr(p), (int32_t)(listed * size_of(n->elem)), n->span);
    fill->as.mem_op.src = cx_int_lit(p, 0, wasmicc_cx_type_prim(WASMICC_CX_INT), n->span);
    fill->as.mem_op.len = array_size(p, n->elem, left, 0u, n->span);
    fill->type = wasmicc_cx_type_prim(WASMICC_CX_VOID);
    cx_append_expr(p, out, fill, n->span);
}

static void init_new_array(
    cx_parser *p, const cx_stmt_list *out, const new_expr *n, wasmicc_cx_sym *first, uint32_t listed)
{
    int runs_ctor = cx_has_default_init(n->elem);
    const wasmicc_cx_type *arr_ty = wasmicc_cx_type_array(p->arena, n->elem, listed > 0u ? listed : 1u);
    wasmicc_cx_expr *arr = deref(
        p, arr_ty, cx_make_cast(p, wasmicc_cx_type_ptr(p->arena, arr_ty), cx_ident_of(p, first, n->span), n->span), n->span);
    wasmicc_cx_expr *count;
    if (n->form == CXINIT_DEFAULT && !runs_ctor) return;
    if (listed > 0u) cx_init_object(p, out, arr, n->args, n->arg_cnt, CXINIT_LIST, n->span);
    if (n->count_known && n->count <= (int64_t)listed) return;
    count = n->count_known
        ? size_lit(p, (uint64_t)n->count, n->span)
        : cx_make_cast(p, wasmicc_cx_type_prim(WASMICC_CX_ULONG), cx_ident_of(p, n->count_sym, n->span), n->span);
    if (!runs_ctor && cx_type_is_plain(n->elem)) {
        append_zero_fill(p, out, n, first, listed, count);
    } else {
        cx_init_elements(
            p, out, arr, listed, count, NULL, n->form == CXINIT_DEFAULT ? CXINIT_DEFAULT : CXINIT_LIST, n->span);
    }
}

static wasmicc_cx_expr *build_new(cx_parser *p, new_expr *n)
{
    wasmicc_cx_stmt **stmts = NULL;
    size_t cnt = 0u, cap = 0u, bcap = 0u;
    cx_stmt_list out, inner;
    const wasmicc_cx_type *ptr_ty = wasmicc_cx_type_ptr(p->arena, n->elem);
    wasmicc_cx_stmt *body = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, n->span);
    wasmicc_cx_sym *first = cx_new_local(p, "_np", ptr_ty);
    wasmicc_cx_sym *size_sym = cx_new_local(p, "_ns", wasmicc_cx_type_prim(WASMICC_CX_ULONG));
    wasmicc_cx_expr *call, *size;
    const wasmicc_cx_sym *fn;
    uint32_t listed = n->is_array ? listed_elements(p, n) : 0u, space = 0u;
    int in_place;
    out.stmts = &stmts;
    out.cnt = &cnt;
    out.cap = &cap;
    inner = list_of(body, &bcap);

    call = call_new(p, n->elem, n->is_array, n->global, cx_ident_of(p, size_sym, n->span), n->place, n->place_cnt, n->span);
    fn = called_fn(call);
    in_place = is_linked_as(fn, "_ZnwmPv", "_ZnamPv");
    if (n->is_array && !in_place) {
        usual_delete del;
        memset(&del, 0, sizeof(del));
        if (!n->global) del = find_class_delete(p, n->elem, 1, n->span);
        space = count_space(p, n->elem, &del);
    }
    size = requested_size(p, &out, n, listed, space);
    if (in_place) {
        call = call->as.call.args[1];
    } else if (fn != NULL && size->kind == WASMICC_CXEXPR_INT_LIT) {
        call->as.call.args[0] = size;
    } else {
        append(p, &out, cx_var_decl(p, size_sym, size, n->span));
    }
    append(p, &out, cx_var_decl(p, first, cx_make_cast(p, ptr_ty, call, n->span), n->span));

    if (space > 0u) {
        wasmicc_cx_expr *count = n->count_known
            ? size_lit(p, (uint64_t)n->count, n->span)
            : cx_make_cast(p, size_sym->type, cx_ident_of(p, n->count_sym, n->span), n->span);
        cx_append_expr(p, &inner, cx_assign_expr(
            p, cx_ident_of(p, first, n->span),
            cx_adjust_ptr_offset(p, cx_ident_of(p, first, n->span), ptr_ty, (int32_t)space, n->span), n->span), n->span);
        cx_append_expr(p, &inner, cx_assign_expr(p, stored_count(p, first, n->span), count, n->span), n->span);
    }
    if (n->is_array) {
        init_new_array(p, &inner, n, first, listed);
    } else {
        cx_init_object(
            p, &inner, deref(p, n->elem, cx_ident_of(p, first, n->span), n->span), n->args, n->arg_cnt, n->form, n->span);
    }
    if (body->as.block.count > 0u) {
        if (in_place || is_linked_as(fn, new_linked[n->is_array][0], new_linked[n->is_array][1])) append(p, &out, body);
        else append_if_set(p, &out, first, body, n->span);
    }
    return cx_stmt_expr(p, stmts, cnt, cx_ident_of(p, first, n->span), n->span);
}

/* Parses the rest of a new expression; global says that it began with "::". */
wasmicc_cx_expr *cx_parse_new(cx_parser *p, int global, wasmicc_span sp)
{
    new_expr n;
    const wasmicc_cx_type *rec;
    memset(&n, 0, sizeof(n));
    n.global = global;
    n.span = sp;
    n.form = CXINIT_DEFAULT;
    parse_new(p, &n);
    rec = class_of(n.elem);
    if (rec != NULL && rec->cls->is_abstract) {
        cx_error_abstract(p, n.elem, sp);
    }
    if (n.is_array && n.count_expr == NULL) {
        if (n.form == CXINIT_DEFAULT) cx_error_at(p, sp, "a new array needs a size or an initializer", NULL);
        n.count_expr = size_lit(p, listed_elements(p, &n), sp);
    }
    if (n.is_array) {
        n.count_known = cx_eval_int(n.count_expr, &n.count);
        if (n.count_known && n.count < 0) cx_error_at(p, sp, "the size of a new array is negative", NULL);
        else if (n.count_known && n.count < (int64_t)listed_elements(p, &n)) {
            cx_error_always(p, sp, "too many values for the size of this array", NULL);
        }
    }
    return build_new(p, &n);
}

/* ---------- delete ---------- */

/* Gives the pointer that delete works on; an object is converted to one. */
static wasmicc_cx_expr *deleted_pointer(cx_parser *p, wasmicc_cx_expr *e, wasmicc_span sp)
{
    wasmicc_cx_sym **convs = NULL, *found = NULL;
    size_t cnt = 0u, cap = 0u, i;
    if (cx_type_is_record(e->type)) {
        cx_collect_hierarchy_methods(e->type, "operator$conv", &convs, &cnt, &cap, p->arena);
        for (i = 0u; i < cnt; ++i) {
            const wasmicc_cx_type *ret = wasmicc_cx_type_strip_ref(convs[i]->type->ret);
            if (ret->kind != WASMICC_CX_PTR || convs[i]->is_explicit) continue;
            if (found != NULL) cx_error_at(p, sp, "the object converts to more than one pointer type", NULL);
            found = convs[i];
        }
        if (found != NULL) e = cx_apply_conv_op(p, found, e, sp);
    }
    e = cx_decay(p, e);
    if (e->type == NULL || e->type->kind != WASMICC_CX_PTR) {
        cx_error_always(p, sp, "delete needs a pointer", NULL);
        e = cx_make_cast(p, void_ptr(p), cx_int_lit(p, 0, wasmicc_cx_type_prim(WASMICC_CX_INT), sp), sp);
    }
    cx_complete_class(p, e->type->pointee, sp);
    return e;
}

/* Destroys the elements of an array from the last to the first and frees it. */
static void delete_array(
    cx_parser *p, const cx_stmt_list *out, wasmicc_cx_sym *first, const usual_delete *fn, wasmicc_span sp)
{
    const wasmicc_cx_type *elem = first->type->pointee;
    const wasmicc_cx_type *ul = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
    uint32_t space = count_space(p, elem, fn);
    wasmicc_cx_expr *start = cx_ident_of(p, first, sp), *size = NULL;
    if (space > 0u) {
        wasmicc_cx_sym *count = cx_new_local(p, "_dc", ul);
        append(p, out, cx_var_decl(p, count, stored_count(p, first, sp), sp));
        if (wasmicc_cx_type_has_dtor(elem)) {
            wasmicc_cx_sym *left = cx_new_local(p, "_dl", ul);
            wasmicc_cx_stmt *loop = cx_alloc_stmt(p, WASMICC_CXSTMT_FOR, sp);
            wasmicc_cx_expr *step = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            wasmicc_cx_expr *at = cx_alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
            step->as.unary.op = WASMICC_CUNOP_PRE_DEC;
            step->as.unary.operand = cx_ident_of(p, left, sp);
            step->type = ul;
            at->as.index_op.base = cx_ident_of(p, first, sp);
            at->as.index_op.index = binary(
                p, WASMICC_CBIN_SUB, cx_ident_of(p, left, sp), size_lit(p, 1u, sp), ul, sp);
            at->type = elem;
            loop->as.for_stmt.init = cx_var_decl(p, left, cx_ident_of(p, count, sp), sp);
            loop->as.for_stmt.cond = binary(
                p, WASMICC_CBIN_NE, cx_ident_of(p, left, sp), size_lit(p, 0u, sp),
                wasmicc_cx_type_prim(WASMICC_CX_BOOL), sp);
            loop->as.for_stmt.step = step;
            loop->as.for_stmt.body = cx_emit_dtor_call_stmt(p, cx_make_addr_of(p, at, sp), elem, sp);
            append(p, out, loop);
        }
        start = cx_adjust_ptr_offset(p, start, void_ptr(p), -(int32_t)space, sp);
        size = array_size(p, elem, cx_ident_of(p, count, sp), space, sp);
    }
    cx_append_expr(p, out, call_delete(p, elem, 1, fn, start, size, sp), sp);
}

static void delete_object(
    cx_parser *p, const cx_stmt_list *out, wasmicc_cx_sym *ptr, int global, wasmicc_span sp)
{
    const wasmicc_cx_type *elem = ptr->type->pointee;
    const wasmicc_cx_type *rec = class_of(elem);
    wasmicc_cx_sym *dtor = rec != NULL ? rec->cls->dtor_sym : NULL;
    usual_delete fn;
    if (rec != NULL && rec->cls->has_vtable && !rec->cls->is_final && (dtor == NULL || !dtor->is_virtual)) {
        const char *msg = "'%1' has virtual functions but no virtual destructor, so deleting it through this type destroys only the '%1' part";
        const char *fix = "write 'virtual ~%1() = default;' in '%1'";
        const wasmicc_cx_type *home = p->cur_class; /* std::unique_ptr deletes here */
        if (!cx_in_library(p, sp)) cx_warn(p, sp, msg, fix, rec, NULL);
        else if (home != NULL && home->tmpl_def != NULL && rec->cls->is_base &&
                 strcmp(((const cx_template_def *)home->tmpl_def)->name, "default_delete") == 0) {
            cx_warn_use(p, sp, msg, fix, rec, NULL);
        }
    }
    if (dtor != NULL && dtor->is_virtual && dtor->vslot >= 0) {
        wasmicc_cx_expr **args = new_args(p, 1u);
        args[0] = cx_ident_of(p, ptr, sp);
        /* the slot after the destructor also frees the object */
        cx_append_expr(p, out, cx_emit_virtual_call_expr(
            p, dtor->vslot + (global ? 0 : 1), dtor->type, args, 1u, sp), sp);
        if (!global) return;
    } else {
        append(p, out, cx_emit_dtor_call_stmt(p, cx_ident_of(p, ptr, sp), elem, sp));
    }
    memset(&fn, 0, sizeof(fn));
    if (!global) fn = find_class_delete(p, elem, 0, sp);
    cx_append_expr(p, out, call_delete(
        p, elem, 0, &fn, cx_ident_of(p, ptr, sp),
        size_of(elem) > 0u && elem->kind != WASMICC_CX_VOID && !(dtor != NULL && dtor->is_virtual)
            ? size_lit(p, size_of(elem), sp) : NULL, sp), sp);
}

/* Parses the rest of a delete expression; global says that it began with "::". */
wasmicc_cx_expr *cx_parse_delete(cx_parser *p, int global, wasmicc_span sp)
{
    wasmicc_cx_stmt **stmts = NULL;
    size_t cnt = 0u, cap = 0u, bcap = 0u;
    cx_stmt_list out, inner;
    wasmicc_cx_stmt *body = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
    wasmicc_cx_expr *value, *se;
    wasmicc_cx_sym *ptr;
    int is_array = cx_match_punct(p, WASMICC_CPPPUNCT_LBRACKET);
    if (is_array) cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACKET, "expected ']'", "insert ']'");
    value = deleted_pointer(p, cx_parse_cast(p), sp);
    ptr = cx_new_local(p, "_dp", wasmicc_cx_type_unqual(p->arena, value->type));
    out.stmts = &stmts;
    out.cnt = &cnt;
    out.cap = &cap;
    inner = list_of(body, &bcap);
    append(p, &out, cx_var_decl(p, ptr, value, sp));
    cx_check_dtor(p, ptr->type->pointee, sp);
    if (is_array) {
        usual_delete fn;
        memset(&fn, 0, sizeof(fn));
        if (!global) fn = find_class_delete(p, ptr->type->pointee, 1, sp);
        delete_array(p, &inner, ptr, &fn, sp);
    } else {
        delete_object(p, &inner, ptr, global, sp);
    }
    append_if_set(p, &out, ptr, body, sp);
    se = cx_alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
    se->as.stmt_expr.stmts = stmts;
    se->as.stmt_expr.count = cnt;
    se->type = wasmicc_cx_type_prim(WASMICC_CX_VOID);
    return se;
}

/* Makes the function that destroys an object of class rec and frees its memory, for the virtual table. */
wasmicc_cx_sym *cx_make_deleting_dtor(cx_parser *p, const wasmicc_cx_type *rec, wasmicc_span sp)
{
    const wasmicc_cx_sym *dtor = rec->cls->dtor_sym;
    wasmicc_cx_sym *sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    wasmicc_cx_sym *self = cx_new_local(p, "_self", wasmicc_cx_type_ptr(p->arena, rec));
    wasmicc_cx_decl *d = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
    wasmicc_cx_stmt *body = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
    usual_delete fn = find_class_delete(p, rec, 0, sp);
    size_t cap = 0u, len = strlen(dtor->mangled_name);
    cx_stmt_list out = list_of(body, &cap);
    char *linked = (char *)wasmicc_arena_alloc(p->arena, len + 1u);
    memcpy(linked, dtor->mangled_name, len + 1u);
    linked[len - 3u] = '0'; /* "D1Ev" becomes "D0Ev" */
    *sym = *dtor;
    sym->mangled_name = linked;
    sym->is_inline = 1;
    sym->fn_body = NULL;
    self->kind = WASMICC_CXSYM_PARAM;
    append(p, &out, cx_emit_dtor_call_stmt(p, cx_ident_of(p, self, sp), rec, sp));
    cx_append_expr(p, &out, call_delete(
        p, rec, 0, &fn, cx_ident_of(p, self, sp), size_lit(p, size_of(rec), sp), sp), sp);
    d->kind = WASMICC_CXDECL_FUNC;
    d->sym = sym;
    d->span = sp;
    d->param_count = 1u;
    d->params = (wasmicc_cx_sym **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_sym *));
    d->params[0] = self;
    d->body = body;
    cx_append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
    return sym;
}
