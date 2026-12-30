#include "cpp_parse.h"
#include "cpp_internal.h"
#include "cpp_mangle.h"

#include <stdlib.h>
#include <string.h>

enum { WRAP_PTR = 0, WRAP_LREF, WRAP_RREF, WRAP_ARRAY, WRAP_FUNC, WRAP_MEMPTR };

typedef struct cx_decl_wrap {
    int kind; /* WRAP_... */
    int is_const;
    int is_volatile;
    uint32_t array_len;
    int array_len_tparam_idx;
    const wasmicc_cx_type *owner_class;
    const wasmicc_cx_type **params;
    const char **param_names;
    wasmicc_span *param_spans;
    wasmicc_cx_expr **default_args;
    const wasmicc_cx_type *trailing_ret;
    size_t param_count;
    int is_variadic;
    int pack_param_idx;
    const char *pack_param_name;
    const char *ppack_name;
    size_t ppack_start;
    size_t ppack_count;
} cx_decl_wrap;

/* The parts of a declarator; the first few need no memory of their own. */
typedef struct cx_wrap_list {
    cx_decl_wrap *items;
    size_t count;
    size_t cap;
    cx_decl_wrap few[6];
} cx_wrap_list;

wasmicc_cx_expr *cx_parse_expr(cx_parser *p);
static const wasmicc_cx_type *parse_record_spec(cx_parser *p, int is_union, int is_class);
static wasmicc_cx_expr *parse_braced_list(cx_parser *p);
static int is_simple_type_kw(const wasmicc_tok *t);
static int peek_binop(const cx_parser *p, wasmicc_c_binop *out_op, int *out_prec);
static int peek_assignop(const cx_parser *p, wasmicc_c_binop *out_op);
static wasmicc_cx_expr *comma_expr(cx_parser *p, wasmicc_cx_expr *e, wasmicc_cx_expr *rhs, wasmicc_span sp);
static wasmicc_cx_expr *build_pm(cx_parser *p, int is_arrow, wasmicc_cx_expr *lhs, wasmicc_cx_expr *rhs, wasmicc_span sp);
static wasmicc_cx_expr *build_bin_node(
    cx_parser *p, wasmicc_c_binop op, wasmicc_cx_expr *l, wasmicc_cx_expr *r, wasmicc_span sp);
wasmicc_cx_expr *cx_parse_cast(cx_parser *p);
static void parse_decl_into(cx_parser *p, wasmicc_cx_stmt ***stmts, size_t *cnt, size_t *cap);
static void parse_static_assert(cx_parser *p);
static int report_no_type(cx_parser *p, size_t start);
static int ends_type_decl(cx_parser *p, const cx_decl_specs *ds);
static size_t find_closing(const cx_parser *p, size_t start, wasmicc_cpp_punct_id open_p, wasmicc_cpp_punct_id close_p);
static int at_conversion_fn(const cx_parser *p);

/* ---------- Token & Diagnostic Helpers ---------- */

const wasmicc_tok *cx_peek_n(const cx_parser *p, size_t off)
{
    static const wasmicc_tok eof_tok = { WASMICC_TOK_EOF, 0u, 0u, 0u, {0u, 0u, 0u}, {0u, 0u, 0u}, "", 0u };
    size_t eff_pos;
    if (p->pending_gt) {
        if (off == 0u) {
            static wasmicc_tok gt_tok;
            gt_tok.kind = WASMICC_TOK_PUNCT;
            gt_tok.subkind = (uint16_t)WASMICC_CPPPUNCT_GT;
            gt_tok.span = p->pending_gt_span;
            gt_tok.text = ">";
            gt_tok.text_len = 1u;
            return &gt_tok;
        }
        if (off < 1024u) off--;
    }
    eff_pos = p->pos + off;
    if (eff_pos >= p->count) {
        static wasmicc_tok end_tok;
        if (p->count == 0u) return &eof_tok;
        end_tok = eof_tok;
        end_tok.span = p->toks[p->count - 1u].span;
        return &end_tok;
    }
    return &p->toks[eff_pos];
}

const wasmicc_tok *cx_peek(const cx_parser *p) { return cx_peek_n(p, 0u); }

const wasmicc_tok *cx_advance(cx_parser *p)
{
    const wasmicc_tok *t;
    if (p->pending_gt) {
        static wasmicc_tok gt_tok;
        gt_tok.kind = WASMICC_TOK_PUNCT;
        gt_tok.subkind = (uint16_t)WASMICC_CPPPUNCT_GT;
        gt_tok.span = p->pending_gt_span;
        gt_tok.text = ">";
        gt_tok.text_len = 1u;
        p->pending_gt = 0;
        return &gt_tok;
    }
    t = cx_peek(p);
    if (p->pos < p->count && p->pos + 1u < p->total) p->pos++; /* count is less than total inside a pack expansion */
    return t;
}

int cx_at_eof(const cx_parser *p) { return !p->pending_gt && cx_peek(p)->kind == WASMICC_TOK_EOF; }

int cx_at_kw(const cx_parser *p, wasmicc_cpp_kw_id kw)
{
    const wasmicc_tok *t;
    if (p->pending_gt) return 0;
    t = cx_peek(p);
    return t->kind == WASMICC_TOK_KEYWORD && t->subkind == (uint16_t)kw;
}

int cx_match_kw(cx_parser *p, wasmicc_cpp_kw_id kw)
{
    if (cx_at_kw(p, kw)) {
        cx_advance(p);
        return 1;
    }
    return 0;
}

int cx_at_punct(const cx_parser *p, wasmicc_cpp_punct_id pu)
{
    const wasmicc_tok *t;
    if (p->pending_gt) return pu == WASMICC_CPPPUNCT_GT;
    t = cx_peek(p);
    return t->kind == WASMICC_TOK_PUNCT && t->subkind == (uint16_t)pu;
}

int cx_match_punct(cx_parser *p, wasmicc_cpp_punct_id pu)
{
    if (cx_at_punct(p, pu)) {
        cx_advance(p);
        return 1;
    }
    return 0;
}

int cx_at_tmpl_gt(const cx_parser *p)
{
    const wasmicc_tok *t;
    if (p->pending_gt) return 1;
    t = cx_peek(p);
    return t->kind == WASMICC_TOK_PUNCT &&
           (t->subkind == (uint16_t)WASMICC_CPPPUNCT_GT ||
            t->subkind == (uint16_t)WASMICC_CPPPUNCT_RSHIFT);
}

int cx_match_tmpl_gt(cx_parser *p)
{
    const wasmicc_tok *t;
    if (p->pending_gt) {
        p->pending_gt = 0;
        return 1;
    }
    t = cx_peek(p);
    if (t->kind == WASMICC_TOK_PUNCT && t->subkind == (uint16_t)WASMICC_CPPPUNCT_GT) {
        cx_advance(p);
        return 1;
    }
    if (t->kind == WASMICC_TOK_PUNCT && t->subkind == (uint16_t)WASMICC_CPPPUNCT_RSHIFT) {
        wasmicc_span sp = t->span;
        cx_advance(p);
        p->pending_gt = 1;
        p->pending_gt_span = sp;
        return 1;
    }
    return 0;
}

static int tok_is_ident_str(const wasmicc_tok *t, const char *s)
{
    size_t n = strlen(s);
    return t->kind == WASMICC_TOK_IDENT && t->text_len == (uint32_t)n && memcmp(t->text, s, n) == 0;
}

/* The place right behind the token before this one, where something is missing. */
static wasmicc_span gap_span(const cx_parser *p)
{
    wasmicc_span sp = cx_peek(p)->span;
    if (p->pos == 0u) return sp;
    sp = p->toks[p->pos - 1u].span;
    if ((p->toks[p->pos - 1u].flags & WASMICC_TOK_FROM_MACRO) != 0u) return sp;
    sp.offset += sp.length;
    sp.length = 1u;
    return sp;
}

/* Reports missing punctuation; the first time in a statement, parsing goes on as if it were there. */
static void miss_punct(cx_parser *p, wasmicc_span sp, int ends_stmt, const char *msg, const char *fix)
{
    const int had_error = p->is_quiet, was_lost = p->panic;
    cx_error_at(p, sp, msg, fix);
    if (p->soft_mode != CXSOFT_NONE || was_lost) return;
    if (ends_stmt ? (cx_peek(p)->flags & WASMICC_TOK_BOL) != 0u || cx_at_punct(p, WASMICC_CPPPUNCT_RBRACE) : !had_error) {
        p->panic = 0;
    }
}

void cx_expect_punct(cx_parser *p, wasmicc_cpp_punct_id pu, const char *msg, const char *fix)
{
    const int closes = pu == WASMICC_CPPPUNCT_SEMI || pu == WASMICC_CPPPUNCT_RPAREN || pu == WASMICC_CPPPUNCT_RBRACKET ||
                       pu == WASMICC_CPPPUNCT_RBRACE || pu == WASMICC_CPPPUNCT_COLON || pu == WASMICC_CPPPUNCT_GT;
    if (cx_match_punct(p, pu)) return;
    miss_punct(p, closes ? gap_span(p) : cx_peek(p)->span, pu == WASMICC_CPPPUNCT_SEMI, msg, fix);
}

/* Finds the '>' that ends a template list later in this declaration; 0 when there is none. */
size_t cx_later_tmpl_gt(const cx_parser *p)
{
    size_t k;
    int depth = 0;
    for (k = p->pos; k < p->count && p->toks[k].kind != WASMICC_TOK_EOF; ++k) {
        if (cx_punct_at(p, k, WASMICC_CPPPUNCT_LT)) depth++;
        else if (cx_punct_at(p, k, WASMICC_CPPPUNCT_GT) && depth-- == 0) return k;
        else if (cx_punct_at(p, k, WASMICC_CPPPUNCT_SEMI) || cx_punct_at(p, k, WASMICC_CPPPUNCT_LPAREN) ||
                 cx_punct_at(p, k, WASMICC_CPPPUNCT_RPAREN) || cx_punct_at(p, k, WASMICC_CPPPUNCT_LBRACE) ||
                 cx_punct_at(p, k, WASMICC_CPPPUNCT_RBRACE)) {
            break;
        }
    }
    return 0u;
}

void cx_expect_tmpl_gt(cx_parser *p, const char *msg, const char *fix)
{
    size_t later;
    if (cx_match_tmpl_gt(p)) return;
    miss_punct(p, gap_span(p), 0, msg, fix);
    later = p->soft_mode == CXSOFT_NONE ? cx_later_tmpl_gt(p) : 0u;
    if (later == 0u) return;
    p->pos = later + 1u;
    p->panic = 0;
}

/* Says whether the token at k can end a type, so that a name after it is being declared. */
static int may_end_type(const cx_parser *p, size_t k)
{
    const wasmicc_tok *t = &p->toks[k];
    if (t->kind == WASMICC_TOK_IDENT) return 1;
    if (t->kind == WASMICC_TOK_KEYWORD) {
        return t->subkind != WASMICC_CPPKW_RETURN && t->subkind != WASMICC_CPPKW_GOTO && t->subkind != WASMICC_CPPKW_ELSE &&
               t->subkind != WASMICC_CPPKW_CASE && t->subkind != WASMICC_CPPKW_NEW && t->subkind != WASMICC_CPPKW_DELETE;
    }
    return cx_punct_at(p, k, WASMICC_CPPPUNCT_STAR) || cx_punct_at(p, k, WASMICC_CPPPUNCT_AMP) ||
           cx_punct_at(p, k, WASMICC_CPPPUNCT_ANDAND) || cx_punct_at(p, k, WASMICC_CPPPUNCT_GT) ||
           cx_punct_at(p, k, WASMICC_CPPPUNCT_RSHIFT) ||
           cx_punct_at(p, k, WASMICC_CPPPUNCT_COMMA); /* the next name of the same declaration */
}

/* Declares the names that the broken declaration from start to end would, so that their uses are not errors too. */
static void declare_broken(cx_parser *p, size_t start, size_t end)
{
    size_t k;
    int depth = 0;
    if (p->soft_mode != CXSOFT_NONE) return;
    for (k = start; k + 1u < end; ++k) {
        const wasmicc_tok *t = &p->toks[k];
        if (cx_punct_at(p, k, WASMICC_CPPPUNCT_LBRACE) || cx_punct_at(p, k, WASMICC_CPPPUNCT_LPAREN)) depth++;
        else if (cx_punct_at(p, k, WASMICC_CPPPUNCT_RBRACE) || cx_punct_at(p, k, WASMICC_CPPPUNCT_RPAREN)) depth--;
        if (depth != 0 || k == start || t->kind != WASMICC_TOK_IDENT || !may_end_type(p, k - 1u)) continue;
        if (p->toks[k + 1u].kind == WASMICC_TOK_IDENT || cx_punct_at(p, k + 1u, WASMICC_CPPPUNCT_COLONCOLON) ||
            cx_punct_at(p, k + 1u, WASMICC_CPPPUNCT_LT) || cx_punct_at(p, k + 1u, WASMICC_CPPPUNCT_STAR) ||
            cx_punct_at(p, k + 1u, WASMICC_CPPPUNCT_AMP) || cx_punct_at(p, k + 1u, WASMICC_CPPPUNCT_ANDAND) ||
            cx_punct_at(p, k + 1u, WASMICC_CPPPUNCT_DOT) || cx_punct_at(p, k + 1u, WASMICC_CPPPUNCT_ARROW)) {
            continue; /* a type or a value */
        }
        if (cx_lookup_sym_in(p->scope, t->text) != NULL || cx_lookup_tag(p, t->text) != NULL ||
            cx_lookup_template(p, t->text) != NULL) {
            continue;
        }
        (void)cx_insert_sym(p, t->text, cx_unknown_type(p), WASMICC_CXSYM_LOCAL, t->span);
    }
}

/* Moves behind the statement or declaration that began at start, or to the '}' that ends its block. */
void cx_sync_stmt(cx_parser *p, size_t start)
{
    size_t k;
    int depth = 0;
    p->panic = 0;
    p->pending_gt = 0;
    for (k = start; k < p->count && p->toks[k].kind != WASMICC_TOK_EOF; ++k) {
        if (k == p->pos && k > start && depth == 0 && cx_punct_at(p, k - 1u, WASMICC_CPPPUNCT_SEMI)) break;
        if (p->toks[k].kind == WASMICC_TOK_KEYWORD && p->toks[k].subkind == WASMICC_CPPKW_FOR &&
            cx_punct_at(p, k + 1u, WASMICC_CPPPUNCT_LPAREN)) {
            const size_t close = find_closing(p, k + 2u, WASMICC_CPPPUNCT_LPAREN, WASMICC_CPPPUNCT_RPAREN);
            if (cx_punct_at(p, close, WASMICC_CPPPUNCT_RPAREN)) k = close; /* the ';' inside do not end it */
        }
        if (cx_punct_at(p, k, WASMICC_CPPPUNCT_LBRACE)) {
            depth++;
        } else if (cx_punct_at(p, k, WASMICC_CPPPUNCT_RBRACE)) {
            if (depth == 0 && k >= p->pos) break;
            if (depth > 0) depth--;
            if (depth == 0 && k >= p->pos && !cx_punct_at(p, k + 1u, WASMICC_CPPPUNCT_SEMI) &&
                !cx_punct_at(p, k + 1u, WASMICC_CPPPUNCT_COMMA) && !cx_punct_at(p, k + 1u, WASMICC_CPPPUNCT_RPAREN)) {
                k++;
                break;
            }
        } else if (depth == 0 && k >= p->pos && cx_punct_at(p, k, WASMICC_CPPPUNCT_SEMI)) {
            k++;
            break;
        }
    }
    if (k > p->pos) p->pos = k;
    declare_broken(p, start, k);
}

/* Recovers after an error in the statement or declaration that began at start. */
static void end_stmt(cx_parser *p, size_t start)
{
    if (p->panic) cx_sync_stmt(p, start);
    else if (p->is_quiet) declare_broken(p, start, p->pos);
}

/* ---------- AST Allocation ---------- */

wasmicc_cx_expr *cx_alloc_expr(cx_parser *p, wasmicc_cx_expr_kind kind, wasmicc_span sp)
{
    wasmicc_cx_expr *e = (wasmicc_cx_expr *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_expr));
    if (e != NULL) {
        e->kind = kind;
        e->span = sp;
        e->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
    }
    return e;
}

wasmicc_cx_stmt *cx_alloc_stmt(cx_parser *p, wasmicc_cx_stmt_kind kind, wasmicc_span sp)
{
    wasmicc_cx_stmt *s = (wasmicc_cx_stmt *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_stmt));
    if (s != NULL) {
        s->kind = kind;
        s->span = sp;
    }
    return s;
}

void cx_skip_balanced_parens(cx_parser *p)
{
    int depth = 1;
    cx_advance(p); /* '(' */
    while (!cx_at_eof(p) && depth > 0) {
        if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) depth++;
        else if (cx_at_punct(p, WASMICC_CPPPUNCT_RPAREN)) depth--;
        cx_advance(p);
    }
}

/* Keeps the text of name("text") when that is next and name is an attribute for the host. */
static void read_host_attribute(cx_parser *p, cx_attrs *attrs)
{
    const wasmicc_tok *name = cx_peek(p), *text = cx_peek_n(p, 2u);
    const char **to = tok_is_ident_str(name, "export_name") ? &attrs->export_name
        : tok_is_ident_str(name, "import_module") ? &attrs->import_module
        : tok_is_ident_str(name, "import_name") ? &attrs->import_name : NULL;
    if (to == NULL || cx_peek_n(p, 1u)->kind != WASMICC_TOK_PUNCT ||
        cx_peek_n(p, 1u)->subkind != WASMICC_CPPPUNCT_LPAREN ||
        text->kind != WASMICC_TOK_STR_LIT || text->text_len < 2u) return;
    *to = wasmicc_arena_strndup(p->arena, text->text + 1u, text->text_len - 2u);
}

static int attr_is(const wasmicc_tok *t, const char *name)
{
    size_t len = t->text_len;
    const char *text = t->text;
    if (t->kind != WASMICC_TOK_IDENT && t->kind != WASMICC_TOK_KEYWORD) return 0;
    if (len > 4u && strncmp(text, "__", 2u) == 0 && strncmp(text + len - 2u, "__", 2u) == 0) {
        text += 2;
        len -= 4u;
    }
    return strlen(name) == len && strncmp(text, name, len) == 0;
}

/* Reads one attribute that changes what the program means; returns 1 when that moved the parser. */
static int read_attribute(cx_parser *p, cx_attrs *attrs)
{
    static const char *const unsupported[] = {
        "vector_size", "ext_vector_type", "mode", "scalar_storage_order", "alias", "weakref", "ifunc",
        "cleanup", "destructor", "transparent_union", "naked", "init_priority"
    };
    const wasmicc_tok *t = cx_peek(p);
    size_t i;
    if (attrs != NULL) {
        read_host_attribute(p, attrs);
        if (attr_is(t, "noreturn")) attrs->is_noreturn = 1;
        if (attr_is(t, "packed")) attrs->is_packed = 1;
        if (attr_is(t, "constructor")) attrs->is_constructor = 1;
        if (attr_is(t, "aligned")) {
            int64_t want = 16;
            cx_advance(p);
            if (cx_match_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
                const wasmicc_cx_expr *e = cx_parse_cond(p);
                if (!cx_eval_const(p, e, &want)) {
                    cx_error_constant(p, e, t->span, "alignment is not an integer constant");
                    want = 1;
                }
                cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            }
            if (want <= 0 || (want & (want - 1)) != 0 || want > 0x10000000) {
                cx_error_always(p, t->span, "alignment is not a power of two", NULL);
                want = 1;
            }
            if ((uint32_t)want > attrs->align) attrs->align = (uint32_t)want;
            return 1;
        }
    } else if (attr_is(t, "aligned") || attr_is(t, "packed")) {
        cx_error_with(p, t->span, "the attribute '%1' has no effect here", "write it after the name", t->text, NULL, NULL);
    }
    for (i = 0u; i < sizeof(unsupported) / sizeof(unsupported[0]); ++i) {
        if (attr_is(t, unsupported[i])) {
            cx_error_with(p, t->span, "the attribute '%1' is not supported", NULL, unsupported[i], NULL, NULL);
        }
    }
    return 0;
}

/* Makes a declaration ask for the alignment of its attributes, when that is more than its type has. */
static void take_align(cx_decl_specs *ds, const cx_attrs *attrs, const wasmicc_cx_type *type)
{
    if (attrs->align > ds->explicit_align && type != NULL && type->c_type != NULL && attrs->align > type->c_type->align) {
        ds->explicit_align = attrs->align;
    }
}

/* Reads attributes; what they say goes to *attrs when it is not NULL. */
static void parse_attributes(cx_parser *p, cx_attrs *attrs)
{
    for (;;) {
        if (tok_is_ident_str(cx_peek(p), "__attribute__") || tok_is_ident_str(cx_peek(p), "__attribute")) {
            int depth = 0;
            cx_advance(p);
            if (!cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) continue;
            do {
                if (depth == 2 && read_attribute(p, attrs)) continue;
                if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) depth++;
                else if (cx_at_punct(p, WASMICC_CPPPUNCT_RPAREN)) depth--;
                cx_advance(p);
            } while (!cx_at_eof(p) && depth > 0);
        } else if (!p->pending_gt &&
                   cx_peek(p)->kind == WASMICC_TOK_PUNCT && cx_peek(p)->subkind == WASMICC_CPPPUNCT_LBRACKET &&
                   cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT && cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LBRACKET) {
            int bdepth = 0;
            cx_advance(p); /* '[' */
            cx_advance(p); /* '[' */
            bdepth = 2;
            while (!cx_at_eof(p) && bdepth > 0) {
                if (bdepth == 2 && read_attribute(p, attrs)) continue;
                if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACKET)) bdepth++;
                else if (cx_at_punct(p, WASMICC_CPPPUNCT_RBRACKET)) bdepth--;
                cx_advance(p);
            }
        } else {
            break;
        }
    }
}

static void skip_attributes(cx_parser *p)
{
    parse_attributes(p, NULL);
}

/* Moves past attributes that are read later. */
static void pass_attributes(cx_parser *p)
{
    for (;;) {
        if (tok_is_ident_str(cx_peek(p), "__attribute__") || tok_is_ident_str(cx_peek(p), "__attribute")) {
            cx_advance(p);
            if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) cx_skip_balanced_parens(p);
        } else if (!p->pending_gt && cx_at_punct(p, WASMICC_CPPPUNCT_LBRACKET) &&
                   cx_punct_at(p, p->pos + 1u, WASMICC_CPPPUNCT_LBRACKET)) {
            p->pos = find_closing(p, p->pos + 1u, WASMICC_CPPPUNCT_LBRACKET, WASMICC_CPPPUNCT_RBRACKET);
            if (!cx_at_eof(p)) cx_advance(p);
        } else {
            return;
        }
    }
}

/* Parses "alignas(...)" when it is next and raises *align to what it asks for. */
static int parse_alignas(cx_parser *p, uint32_t *align)
{
    int64_t want = 0;
    wasmicc_span sp = cx_peek(p)->span;
    if (!cx_match_kw(p, WASMICC_CPPKW_ALIGNAS)) {
        if (!tok_is_ident_str(cx_peek(p), "_Alignas")) return 0;
        cx_advance(p);
    }
    cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '(' after alignas", "insert '('");
    if (cx_is_type_start(p)) {
        const wasmicc_cx_type *ty = cx_parse_typename(p);
        if (ty != NULL && ty->c_type != NULL) want = ty->c_type->align;
    } else {
        const wasmicc_cx_expr *e = cx_parse_cond(p);
        if (!cx_eval_const(p, e, &want)) {
            cx_error_constant(p, e, sp, "alignment is not an integer constant");
            want = 0;
        }
    }
    if (want < 0 || (want & (want - 1)) != 0 || want > 0x10000000) {
        cx_error_always(p, sp, "alignment is not a power of two", NULL);
        want = 0;
    }
    if ((uint32_t)want > *align) *align = (uint32_t)want;
    cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
    return 1;
}

/* Moves past what may stand between "struct" and the name of the class. */
void cx_skip_class_head_attrs(cx_parser *p)
{
    for (;;) {
        pass_attributes(p);
        if (!cx_match_kw(p, WASMICC_CPPKW_ALIGNAS)) {
            if (!tok_is_ident_str(cx_peek(p), "_Alignas")) return;
            cx_advance(p);
        }
        cx_skip_balanced_parens(p);
    }
}

static void check_align(cx_parser *p, uint32_t align, const wasmicc_cx_type *type, wasmicc_span sp)
{
    if (align > 0u && type != NULL && type->c_type != NULL && align < type->c_type->align) {
        cx_error_always(p, sp, "alignment is less than the type needs", NULL);
    }
}

/* Gives a variable the alignment that its declaration asks for. */
void cx_set_align(cx_parser *p, wasmicc_cx_sym *sym, const cx_decl_specs *ds)
{
    if (ds->explicit_align == 0u) return;
    check_align(p, ds->explicit_align, sym->type, sym->span);
    sym->explicit_align = ds->explicit_align;
}

/* The array of characters that __func__ names. */
static wasmicc_cx_expr *parse_func_name(cx_parser *p, wasmicc_span sp)
{
    wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_STR_LIT, sp);
    const char *fn = p->cur_func_name != NULL ? p->cur_func_name : "";
    e->as.str_lit.bytes = fn;
    e->as.str_lit.len = strlen(fn);
    e->type = wasmicc_cx_type_array(
        p->arena, wasmicc_cx_type_qual(p->arena, wasmicc_cx_type_prim(WASMICC_CX_CHAR), 1, 0),
        (uint32_t)(strlen(fn) + 1u));
    return e;
}


/* Says whether an operand of type t may have user-defined operators. */
static int is_overloadable(const wasmicc_cx_type *t)
{
    return t != NULL && (t->kind == WASMICC_CX_STRUCT || t->kind == WASMICC_CX_UNION || t->kind == WASMICC_CX_ENUM);
}

/* Makes the class td<...> whose "<" is at lt, without moving the parser. */
static const wasmicc_cx_type *class_at(cx_parser *p, cx_template_def *td, size_t lt, wasmicc_span sp)
{
    size_t saved_pos = p->pos;
    int saved_pg = p->pending_gt;
    const wasmicc_cx_type *ty;
    p->pos = lt;
    p->pending_gt = 0;
    ty = cx_parse_and_instantiate_tmpl_type(p, td, sp);
    p->pos = saved_pos;
    p->pending_gt = saved_pg;
    return ty;
}

/* Says whether the names from k on, looked up in rec, end in a type. */
static int names_member_type(cx_parser *p, const wasmicc_cx_type *rec, size_t k)
{
    while (k < p->count) {
        const wasmicc_cx_member *m;
        size_t next = k + 1u;
        if (p->toks[k].kind == WASMICC_TOK_KEYWORD && p->toks[k].subkind == WASMICC_CPPKW_TEMPLATE) {
            k++;
            continue;
        }
        if (p->toks[k].kind != WASMICC_TOK_IDENT || rec == NULL || rec->cls == NULL) return 0;
        cx_complete_class(p, rec, p->toks[k].span);
        m = cx_find_member_in_hierarchy(rec, p->toks[k].text, -1, NULL, NULL);
        if (m != NULL) {
            if (m->kind != WASMICC_CXMEM_TYPEDEF) return 0;
            rec = m->type;
        } else {
            cx_template_def *td = cx_find_class_member_template(rec, p->toks[k].text);
            if (td == NULL || (td->kind != CXTMPL_CLASS && td->kind != CXTMPL_ALIAS) ||
                !cx_skip_tmpl_angle_pos(p, k + 1u, &next)) {
                return 0;
            }
            if (next < p->count && p->toks[next].kind == WASMICC_TOK_PUNCT &&
                p->toks[next].subkind == WASMICC_CPPPUNCT_COLONCOLON) {
                rec = class_at(p, td, k + 1u, p->toks[k].span);
            }
        }
        if (next >= p->count || p->toks[next].kind != WASMICC_TOK_PUNCT ||
            p->toks[next].subkind != WASMICC_CPPPUNCT_COLONCOLON) {
            return 1;
        }
        k = next + 1u;
    }
    return 0;
}

int cx_is_type_start_at(const cx_parser *p, size_t off)
{
    const wasmicc_tok *t = cx_peek_n(p, off);
    if (t->kind == WASMICC_TOK_KEYWORD) {
        switch ((wasmicc_cpp_kw_id)t->subkind) {
        case WASMICC_CPPKW_VOID:
        case WASMICC_CPPKW_BOOL:
        case WASMICC_CPPKW_CHAR:
        case WASMICC_CPPKW_CHAR16_T:
        case WASMICC_CPPKW_CHAR32_T:
        case WASMICC_CPPKW_WCHAR_T:
        case WASMICC_CPPKW_SHORT:
        case WASMICC_CPPKW_INT:
        case WASMICC_CPPKW_LONG:
        case WASMICC_CPPKW_SIGNED:
        case WASMICC_CPPKW_UNSIGNED:
        case WASMICC_CPPKW_FLOAT:
        case WASMICC_CPPKW_DOUBLE:
        case WASMICC_CPPKW_STRUCT:
        case WASMICC_CPPKW_CLASS:
        case WASMICC_CPPKW_UNION:
        case WASMICC_CPPKW_ENUM:
        case WASMICC_CPPKW_CONST:
        case WASMICC_CPPKW_VOLATILE:
        case WASMICC_CPPKW_STATIC:
        case WASMICC_CPPKW_EXTERN:
        case WASMICC_CPPKW_THREAD_LOCAL:
        case WASMICC_CPPKW_INLINE:
        case WASMICC_CPPKW_TYPEDEF:
        case WASMICC_CPPKW_CONSTEXPR:
        case WASMICC_CPPKW_AUTO:
        case WASMICC_CPPKW_ALIGNAS:
        case WASMICC_CPPKW_TYPENAME:
            return 1;
        case WASMICC_CPPKW_DECLTYPE:
            if (!cx_decltype_scope_at(p, p->pos + off, NULL)) return 1;
            break;
        default:
            return 0;
        }
    }
    if (t->kind == WASMICC_TOK_IDENT || t->kind == WASMICC_TOK_KEYWORD ||
        (t->kind == WASMICC_TOK_PUNCT && t->subkind == WASMICC_CPPPUNCT_COLONCOLON)) {
        size_t op;
        if (cx_operator_name_at(p, p->pos + off, &op)) return 0;
        if (t->kind == WASMICC_TOK_IDENT &&
            (tok_is_ident_str(t, "__builtin_va_list") ||
             tok_is_ident_str(t, "_Alignas") ||
             tok_is_ident_str(t, "__attribute__") ||
             tok_is_ident_str(t, "__underlying_type"))) {
            return 1;
        }
        {
            wasmicc_cx_sym *qsym = NULL;
            const wasmicc_cx_type *qet = NULL;
            int64_t qev = 0;
            int qiev = 0;
            size_t qend = 0u;
            if (cx_resolve_qualified_at(p, p->pos + off, &qend, &qsym, &qet, &qev, &qiev)) {
                return qsym != NULL && qsym->kind == WASMICC_CXSYM_TYPEDEF;
            }
        }
        if (t->kind == WASMICC_TOK_IDENT) {
            wasmicc_cx_sym *sym = cx_lookup_sym(p, t->text);
            if (sym != NULL && sym->kind == WASMICC_CXSYM_TYPEDEF) {
                const wasmicc_tok *next = cx_peek_n(p, off + 1u);
                if (next->kind == WASMICC_TOK_PUNCT && next->subkind == WASMICC_CPPPUNCT_COLONCOLON &&
                    cx_type_is_record(sym->type) && cx_peek_n(p, off + 2u)->kind == WASMICC_TOK_IDENT) {
                    return names_member_type((cx_parser *)p, sym->type, p->pos + off + 2u);
                }
                if (next->kind != WASMICC_TOK_PUNCT || next->subkind != WASMICC_CPPPUNCT_LT ||
                    cx_lookup_template(p, t->text) == NULL) {
                    return 1;
                }
            }
            {
                const cx_tpack_binding *pack = cx_lookup_tpack(p, t->text);
                if (pack != NULL) return pack->count == 0u || pack->elems[0].kind != 1; /* a pack of values is no type */
            }
            {
                cx_template_def *td = cx_lookup_template(p, t->text);
                size_t after_gt = 0u;
                int half = 0;
                if (td != NULL && (td->kind == CXTMPL_CLASS || td->kind == CXTMPL_ALIAS) &&
                    cx_skip_tmpl_angles(p, p->pos + off + 1u, &after_gt, &half)) {
                    if (half) return 1; /* the last argument of another template, as in f<X<int>>() */
                    if (after_gt < p->count && p->toks[after_gt].kind == WASMICC_TOK_PUNCT &&
                        p->toks[after_gt].subkind == WASMICC_CPPPUNCT_COLONCOLON) {
                        cx_parser *mp = (cx_parser *)p;
                        return names_member_type(mp, class_at(mp, td, p->pos + off + 1u, t->span), after_gt + 1u);
                    }
                    if (after_gt < p->count && p->toks[after_gt].kind == WASMICC_TOK_PUNCT &&
                        p->toks[after_gt].subkind == WASMICC_CPPPUNCT_LPAREN &&
                        after_gt + 1u < p->count &&
                        !(p->toks[after_gt + 1u].kind == WASMICC_TOK_PUNCT &&
                          (p->toks[after_gt + 1u].subkind == WASMICC_CPPPUNCT_STAR ||
                           p->toks[after_gt + 1u].subkind == WASMICC_CPPPUNCT_AMP))) {
                        return 0; /* Outer<int>(...) temporary expr, not decl */
                    }
                    return 1;
                }
                if (td != NULL && td->kind == CXTMPL_CLASS &&
                    cx_peek_n(p, off + 1u)->kind == WASMICC_TOK_IDENT) {
                    return 1;
                }
            }
        }
        /* Check ns::Tmpl<...> */
        {
            size_t qpos = p->pos + off;
            cx_namespace *cur = NULL;
            if (qpos < p->count && p->toks[qpos].kind == WASMICC_TOK_PUNCT &&
                p->toks[qpos].subkind == WASMICC_CPPPUNCT_COLONCOLON) {
                cur = p->global_ns;
                qpos++;
            }
            while (qpos + 1u < p->count && p->toks[qpos].kind == WASMICC_TOK_IDENT &&
                   p->toks[qpos + 1u].kind == WASMICC_TOK_PUNCT &&
                   p->toks[qpos + 1u].subkind == WASMICC_CPPPUNCT_COLONCOLON) {
                cx_namespace *nx = cur == NULL ? cx_lookup_ns_unqual(p, p->toks[qpos].text)
                                               : cx_find_child_ns(cur, p->toks[qpos].text, 1, 0);
                if (nx == NULL) break;
                cur = nx;
                qpos += 2u;
            }
            if (cur != NULL && qpos + 1u < p->count && p->toks[qpos].kind == WASMICC_TOK_IDENT &&
                p->toks[qpos + 1u].kind == WASMICC_TOK_PUNCT &&
                p->toks[qpos + 1u].subkind == WASMICC_CPPPUNCT_LT) {
                cx_template_def *td = cx_lookup_template_in_scope_rec(cur->scope, p->toks[qpos].text, 0);
                size_t after_gt = 0u;
                int half = 0;
                if (td != NULL && (td->kind == CXTMPL_CLASS || td->kind == CXTMPL_ALIAS) &&
                    cx_skip_tmpl_angles(p, qpos + 1u, &after_gt, &half)) {
                    if (half) return 1;
                    if (after_gt < p->count && p->toks[after_gt].kind == WASMICC_TOK_PUNCT &&
                        p->toks[after_gt].subkind == WASMICC_CPPPUNCT_LPAREN) {
                        return 0;
                    }
                    if (after_gt < p->count && p->toks[after_gt].kind == WASMICC_TOK_PUNCT &&
                        p->toks[after_gt].subkind == WASMICC_CPPPUNCT_COLONCOLON) {
                        cx_parser *mp = (cx_parser *)p;
                        return names_member_type(mp, class_at(mp, td, qpos + 1u, t->span), after_gt + 1u);
                    }
                    return 1;
                }
            }
            if (cur != NULL && qpos + 1u < p->count && p->toks[qpos].kind == WASMICC_TOK_IDENT &&
                p->toks[qpos + 1u].kind == WASMICC_TOK_IDENT) {
                cx_template_def *td = cx_lookup_template_in_scope_rec(cur->scope, p->toks[qpos].text, 0);
                if (td != NULL && td->kind == CXTMPL_CLASS) return 1;
            }
        }
    }
    return 0;
}

int cx_is_type_start(const cx_parser *p) { return cx_is_type_start_at(p, 0u); }

int cx_punct_at(const cx_parser *p, size_t k, wasmicc_cpp_punct_id id)
{
    return k < p->count && p->toks[k].kind == WASMICC_TOK_PUNCT && p->toks[k].subkind == (uint16_t)id;
}

static int is_kw_at(const cx_parser *p, size_t k, wasmicc_cpp_kw_id kw)
{
    return k < p->count && p->toks[k].kind == WASMICC_TOK_KEYWORD && p->toks[k].subkind == (uint16_t)kw;
}

/* Says whether the "..." at k belongs to sizeof.... */
static int after_sizeof(const cx_parser *p, size_t k)
{
    return k > 0u && p->toks[k - 1u].kind == WASMICC_TOK_KEYWORD && p->toks[k - 1u].subkind == WASMICC_CPPKW_SIZEOF;
}

/* Gives the position after the bracketed group that starts at k. */
static size_t skip_group(const cx_parser *p, size_t k)
{
    int depth = 0;
    for (; k < p->count && p->toks[k].kind != WASMICC_TOK_EOF; ++k) {
        if (cx_punct_at(p, k, WASMICC_CPPPUNCT_LPAREN) || cx_punct_at(p, k, WASMICC_CPPPUNCT_LBRACKET) ||
            cx_punct_at(p, k, WASMICC_CPPPUNCT_LBRACE)) {
            depth++;
        } else if (cx_punct_at(p, k, WASMICC_CPPPUNCT_RPAREN) || cx_punct_at(p, k, WASMICC_CPPPUNCT_RBRACKET) ||
                   cx_punct_at(p, k, WASMICC_CPPPUNCT_RBRACE)) {
            if (--depth <= 0) return k + 1u;
        }
    }
    return k;
}

/* Gives the position after the type name at k when a value of that type may follow it, else 0. */
static size_t skip_value_type(const cx_parser *p, size_t k)
{
    size_t after;
    if (p->toks[k].kind == WASMICC_TOK_KEYWORD) {
        wasmicc_cpp_kw_id kw = (wasmicc_cpp_kw_id)p->toks[k].subkind;
        if (kw == WASMICC_CPPKW_DECLTYPE && !cx_decltype_scope_at(p, k, NULL)) return skip_group(p, k + 1u);
        if (is_simple_type_kw(&p->toks[k])) {
            while (is_simple_type_kw(&p->toks[k])) k++;
            return k;
        }
        if (kw != WASMICC_CPPKW_TYPENAME && kw != WASMICC_CPPKW_DECLTYPE) return 0u;
        if (kw == WASMICC_CPPKW_TYPENAME) k++;
        (void)cx_decltype_scope_at(p, k, &k);
    }
    if (cx_punct_at(p, k, WASMICC_CPPPUNCT_COLONCOLON)) k++;
    for (;;) {
        if (k < p->count && p->toks[k].kind == WASMICC_TOK_KEYWORD && p->toks[k].subkind == WASMICC_CPPKW_TEMPLATE) k++;
        if (k >= p->count || p->toks[k].kind != WASMICC_TOK_IDENT) return 0u;
        k++;
        if (cx_skip_tmpl_angle_pos(p, k, &after)) k = after;
        if (!cx_punct_at(p, k, WASMICC_CPPPUNCT_COLONCOLON)) return k;
        k++;
    }
}

/* Says whether the parentheses at k hold a declarator, as in int (*f)(int) or T (x) = 1. */
static int holds_declarator(const cx_parser *p, size_t k)
{
    size_t end = skip_group(p, k), star;
    k++;
    if (cx_at_member_star(p, k, &star)) k = star;
    while (cx_punct_at(p, k, WASMICC_CPPPUNCT_STAR) || cx_punct_at(p, k, WASMICC_CPPPUNCT_AMP) ||
           cx_punct_at(p, k, WASMICC_CPPPUNCT_ANDAND) || cx_punct_at(p, k, WASMICC_CPPPUNCT_COLONCOLON) ||
           (k + 1u < end && p->toks[k].kind == WASMICC_TOK_IDENT && cx_punct_at(p, k + 1u, WASMICC_CPPPUNCT_COLONCOLON)) ||
           (p->toks[k].kind == WASMICC_TOK_KEYWORD &&
            (p->toks[k].subkind == WASMICC_CPPKW_CONST || p->toks[k].subkind == WASMICC_CPPKW_VOLATILE))) {
        k++;
    }
    if (cx_punct_at(p, k, WASMICC_CPPPUNCT_LPAREN)) {
        if (!holds_declarator(p, k)) return 0;
        k = skip_group(p, k);
    } else if (p->toks[k].kind == WASMICC_TOK_IDENT) {
        k++;
    } else {
        return 0;
    }
    while (cx_punct_at(p, k, WASMICC_CPPPUNCT_LBRACKET) ||
           (cx_punct_at(p, k, WASMICC_CPPPUNCT_LPAREN) &&
            (cx_punct_at(p, k + 1u, WASMICC_CPPPUNCT_RPAREN) || cx_is_type_start_at(p, k + 1u - p->pos)))) {
        k = skip_group(p, k);
    }
    return k + 1u == end &&
           (cx_punct_at(p, end, WASMICC_CPPPUNCT_SEMI) || cx_punct_at(p, end, WASMICC_CPPPUNCT_ASSIGN) ||
            cx_punct_at(p, end, WASMICC_CPPPUNCT_COMMA) || cx_punct_at(p, end, WASMICC_CPPPUNCT_LPAREN) ||
            cx_punct_at(p, end, WASMICC_CPPPUNCT_LBRACKET) || cx_punct_at(p, end, WASMICC_CPPPUNCT_LBRACE) ||
            cx_punct_at(p, end, WASMICC_CPPPUNCT_COLON) || cx_punct_at(p, end, WASMICC_CPPPUNCT_RPAREN));
}

/* Says whether a declaration starts here, and not a value such as T{1}.f() or T(1, 2). */
static int at_declaration(const cx_parser *p)
{
    size_t k;
    if (!cx_is_type_start(p)) return 0;
    k = skip_value_type(p, p->pos);
    if (k == 0u) return 1;
    if (cx_punct_at(p, k, WASMICC_CPPPUNCT_LBRACE)) return 0;
    return !cx_punct_at(p, k, WASMICC_CPPPUNCT_LPAREN) || holds_declarator(p, k);
}

static wasmicc_cx_expr *parse_full_expr(cx_parser *p)
{
    size_t mark = p->full_temp_count;
    wasmicc_span sp = cx_peek(p)->span;
    wasmicc_cx_expr *e = cx_parse_expr(p);
    return cx_wrap_full_expr_temps(p, e, mark, 1, sp);
}

/* Says whether one pair of parentheses holds all that was read since start. */
static int is_in_parens(const cx_parser *p, size_t start)
{
    size_t k = start, depth = 0u;
    if (!cx_punct_at(p, start, WASMICC_CPPPUNCT_LPAREN)) return 0;
    do {
        if (cx_punct_at(p, k, WASMICC_CPPPUNCT_LPAREN)) depth++;
        else if (cx_punct_at(p, k, WASMICC_CPPPUNCT_RPAREN)) depth--;
        k++;
    } while (depth > 0u && k < p->pos);
    return depth == 0u && k == p->pos;
}

/* Parses the condition of a statement. */
static wasmicc_cx_expr *parse_condition(cx_parser *p)
{
    size_t mark = p->full_temp_count, start = p->pos;
    wasmicc_span sp = cx_peek(p)->span;
    wasmicc_cx_expr *e = cx_parse_expr(p);
    if (e->kind == WASMICC_CXEXPR_BINARY && e->as.binary.op == WASMICC_CBIN_ASSIGN && !is_in_parens(p, start)) {
        cx_warn(p, e->span, "this condition assigns, it does not compare", "write '==' to compare, or put the assignment in '()'", NULL, NULL);
    }
    e = cx_decay(p, cx_coerce_contextual_bool(p, e, sp));
    return cx_wrap_full_expr_temps(p, e, mark, 0, sp);
}

void cx_skip_braced_range(cx_parser *p, size_t *out_start, size_t *out_end)
{
    int depth = 0;
    *out_start = p->pos;
    if (!cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        *out_end = p->pos;
        return;
    }
    while (!cx_at_eof(p)) {
        if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) depth++;
        else if (cx_at_punct(p, WASMICC_CPPPUNCT_RBRACE)) {
            depth--;
            if (depth == 0) {
                cx_advance(p);
                *out_end = p->pos;
                return;
            }
        }
        cx_advance(p);
    }
    *out_end = p->pos;
}

static void skip_balanced_any_parens(cx_parser *p, wasmicc_cpp_punct_id open_p, wasmicc_cpp_punct_id close_p)
{
    int depth = 0;
    if (!cx_at_punct(p, open_p)) return;
    while (!cx_at_eof(p)) {
        if (cx_at_punct(p, open_p)) depth++;
        else if (cx_at_punct(p, close_p)) {
            depth--;
            if (depth == 0) { cx_advance(p); return; }
        }
        cx_advance(p);
    }
}

static int is_pure_zero_tok(const wasmicc_tok *t)
{
    return t != NULL && t->kind == WASMICC_TOK_INT_LIT && t->text != NULL && strcmp(t->text, "0") == 0;
}

/* Keeps the declarator of a member function whose parameter pack needs a name in the body. */
void cx_keep_fn_pack(cx_parser *p, wasmicc_cx_member *m, const cx_declarator *decl)
{
    cx_declarator *copy;
    m->fn_decl = NULL;
    if (decl->ppack_name == NULL) return;
    copy = (cx_declarator *)wasmicc_arena_alloc(p->arena, sizeof(cx_declarator));
    *copy = *decl;
    m->fn_decl = copy;
}

/* Says whether e makes no objects, so that one tree can serve every use. */
static int is_shareable(const wasmicc_cx_expr *e)
{
    size_t i;
    switch (e->kind) {
    case WASMICC_CXEXPR_INT_LIT:
    case WASMICC_CXEXPR_FLOAT_LIT:
    case WASMICC_CXEXPR_STR_LIT:
    case WASMICC_CXEXPR_SIZEOF_TYPE:
    case WASMICC_CXEXPR_OVERLOAD_SET:
        return 1;
    case WASMICC_CXEXPR_IDENT:
        return e->as.ident.sym != NULL && e->as.ident.sym->kind != WASMICC_CXSYM_LOCAL;
    case WASMICC_CXEXPR_CAST:
        return is_shareable(e->as.cast.expr);
    case WASMICC_CXEXPR_UNARY:
        return is_shareable(e->as.unary.operand);
    case WASMICC_CXEXPR_BINARY:
        return is_shareable(e->as.binary.lhs) && is_shareable(e->as.binary.rhs);
    case WASMICC_CXEXPR_BRACED_INIT:
        for (i = 0u; i < e->as.braced_init.elem_count; ++i) {
            if (!is_shareable(e->as.braced_init.elems[i])) return 0;
        }
        return 1;
    default:
        return 0;
    }
}

static wasmicc_cx_expr *parse_init_value(cx_parser *p)
{
    return cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE) ? parse_braced_list(p) : cx_parse_assign(p);
}

/* Remembers where a default argument or default member initialiser starts, to parse it at each use. */
static wasmicc_cx_expr *defer_from(cx_parser *p, size_t pos)
{
    wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_DEFERRED, p->toks[pos].span);
    cx_deferred *d = (cx_deferred *)wasmicc_arena_calloc(p->arena, 1u, sizeof(cx_deferred));
    d->pos = pos;
    d->scope = p->scope;
    d->ns = p->cur_ns;
    d->cls = p->cur_class;
    e->as.deferred = d;
    return e;
}

wasmicc_cx_expr *cx_use_deferred(cx_parser *p, wasmicc_cx_expr *e, wasmicc_cx_sym *this_sym)
{
    cx_deferred *d;
    cx_inst_ctx ctx;
    wasmicc_span sp;
    if (e == NULL || e->kind != WASMICC_CXEXPR_DEFERRED) return e;
    d = (cx_deferred *)e->as.deferred;
    sp = e->span;
    if (d->is_open) {
        cx_error_always(p, sp, "this default value needs itself", NULL);
        return cx_int_lit(p, 0, cx_unknown_type(p), sp);
    }
    cx_inst_enter(p, &ctx, d->ns, d->cls, p->soft_mode);
    p->scope = d->scope;
    p->pos = d->pos;
    p->cur_this_sym = this_sym;
    p->in_unevaluated = ctx.in_unevaluated;
    d->is_open = 1;
    e = parse_init_value(p);
    d->is_open = 0;
    if (cx_inst_leave(p, &ctx)) cx_error_at(p, sp, "this default value cannot be used here", NULL);
    return e;
}

/* The end of a default member initialiser that starts at the current token. */
static size_t find_init_end(const cx_parser *p)
{
    size_t k = p->pos, after;
    int depth = 0;
    for (; k < p->count && p->toks[k].kind != WASMICC_TOK_EOF; ++k) {
        const wasmicc_tok *t = &p->toks[k];
        if (t->kind == WASMICC_TOK_IDENT && p->toks[k + 1u].kind == WASMICC_TOK_PUNCT &&
            p->toks[k + 1u].subkind == WASMICC_CPPPUNCT_LT && cx_skip_tmpl_angle_pos(p, k + 1u, &after)) {
            k = after - 1u;
            continue;
        }
        if (t->kind != WASMICC_TOK_PUNCT) continue;
        if (depth == 0 && (t->subkind == WASMICC_CPPPUNCT_COMMA || t->subkind == WASMICC_CPPPUNCT_SEMI)) break;
        if (t->subkind == WASMICC_CPPPUNCT_LPAREN || t->subkind == WASMICC_CPPPUNCT_LBRACE ||
            t->subkind == WASMICC_CPPPUNCT_LBRACKET) {
            depth++;
        } else if (t->subkind == WASMICC_CPPPUNCT_RPAREN || t->subkind == WASMICC_CPPPUNCT_RBRACE ||
                   t->subkind == WASMICC_CPPPUNCT_RBRACKET) {
            if (depth-- == 0) break;
        }
    }
    return k;
}

/* Parses a default member initialiser; it may name members that are declared later. */
static wasmicc_cx_expr *parse_member_default(cx_parser *p)
{
    cx_soft_ctx soft;
    size_t start = p->pos, end;
    wasmicc_cx_expr *e;
    cx_soft_enter(p, &soft, p->soft_mode == CXSOFT_NONE ? CXSOFT_SUBST : p->soft_mode);
    e = parse_init_value(p);
    end = p->pos;
    if (cx_soft_leave(p, &soft) || e == NULL) {
        p->pos = find_init_end(p);
        return defer_from(p, start);
    }
    p->pos = end;
    return is_shareable(e) ? e : defer_from(p, start);
}

/* Parses a default argument ending at end; one that cannot be substituted yet only fails when used. */
static wasmicc_cx_expr *parse_default_arg(cx_parser *p, size_t end)
{
    cx_soft_ctx soft;
    size_t start = p->pos, mark = p->full_temp_count;
    wasmicc_cx_expr *e;
    if (p->soft_mode == CXSOFT_PLACEHOLDER) {
        e = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, cx_peek(p)->span);
        e->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
        p->pos = end;
        return e;
    }
    if (p->inst_depth > 0u) { /* in a template it only has to be valid where it is used */
        p->pos = end;
        return defer_from(p, start);
    }
    if (p->soft_mode != CXSOFT_SUBST) {
        e = parse_init_value(p);
        p->full_temp_count = mark;
        return e == NULL || is_shareable(e) ? e : defer_from(p, start);
    }
    cx_soft_enter(p, &soft, CXSOFT_SUBST);
    e = parse_init_value(p);
    if (cx_soft_leave(p, &soft)) e = NULL;
    p->pos = end;
    p->full_temp_count = mark;
    return e == NULL || is_shareable(e) ? e : defer_from(p, start);
}

/* The position of the bracket that closes the one before start. */
static size_t find_closing(const cx_parser *p, size_t start, wasmicc_cpp_punct_id open_p, wasmicc_cpp_punct_id close_p)
{
    size_t k;
    int depth = 0;
    for (k = start; k < p->count && p->toks[k].kind != WASMICC_TOK_EOF; ++k) {
        if (p->toks[k].kind != WASMICC_TOK_PUNCT) continue;
        if (p->toks[k].subkind == open_p) depth++;
        else if (p->toks[k].subkind == close_p && depth-- == 0) break;
    }
    return k;
}
/* Tells T a(U(3)) from T a(U x): says whether what starts at k, with a type, is an expression. */
static int first_arg_is_expression(const cx_parser *p, size_t k)
{
    const wasmicc_tok *t = p->toks;
    size_t close;
    k = skip_value_type(p, k);
    if (k == 0u || t[k].kind != WASMICC_TOK_PUNCT) return 0;
    if (t[k].subkind == WASMICC_CPPPUNCT_LBRACE) return 1;
    if (t[k].subkind != WASMICC_CPPPUNCT_LPAREN) return 0;
    k++;
    close = find_closing(p, k, WASMICC_CPPPUNCT_LPAREN, WASMICC_CPPPUNCT_RPAREN);
    if (close + 1u >= p->count) return 0;
    if (t[close + 1u].kind != WASMICC_TOK_PUNCT) return 1;
    switch ((wasmicc_cpp_punct_id)t[close + 1u].subkind) {
    case WASMICC_CPPPUNCT_COMMA:
        if (!cx_punct_at(p, close + 2u, WASMICC_CPPPUNCT_ELLIPSIS) && !cx_is_type_start_at(p, close + 2u - p->pos)) return 1;
        break;
    case WASMICC_CPPPUNCT_RPAREN:
    case WASMICC_CPPPUNCT_ASSIGN:
    case WASMICC_CPPPUNCT_LBRACKET:
    case WASMICC_CPPPUNCT_LPAREN:
        break;
    default:
        return 1;
    }
    if (k == close || (t[k].kind == WASMICC_TOK_IDENT && k + 1u == close)) return 0;
    if (t[k].kind == WASMICC_TOK_PUNCT) {
        return t[k].subkind != WASMICC_CPPPUNCT_STAR && t[k].subkind != WASMICC_CPPPUNCT_AMP &&
               t[k].subkind != WASMICC_CPPPUNCT_ANDAND && t[k].subkind != WASMICC_CPPPUNCT_ELLIPSIS;
    }
    return !cx_is_type_start_at(p, k - p->pos);
}


/* Skips a dependent array bound; returns 0 when the bound can be evaluated now. */
static int skip_dependent_bound(cx_parser *p, int64_t *len, int *len_tp)
{
    size_t end;
    const wasmicc_cx_sym *sym;
    if (p->soft_mode != CXSOFT_PLACEHOLDER) return 0;
    end = find_closing(p, p->pos, WASMICC_CPPPUNCT_LBRACKET, WASMICC_CPPPUNCT_RBRACKET);
    if (!cx_range_is_dependent(p, p->pos, end)) return 0;
    sym = end == p->pos + 1u ? cx_lookup_sym(p, cx_peek(p)->text) : NULL;
    if (sym != NULL && sym->is_tparam_nontype && sym->tparam_idx >= 0) *len_tp = sym->tparam_idx;
    else *len = CX_DEPENDENT_LEN;
    p->pos = end;
    return 1;
}

/* Records where a member function's initialisers and body are, and moves past them. */
void cx_parse_member_body_range(cx_parser *p, wasmicc_cx_member *m)
{
    if (cx_match_punct(p, WASMICC_CPPPUNCT_COLON)) {
        m->init_start = p->pos;
        while (!cx_at_eof(p)) {
            while (!cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN) &&
                   !cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                cx_advance(p);
            }
            if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
                skip_balanced_any_parens(p, WASMICC_CPPPUNCT_LPAREN, WASMICC_CPPPUNCT_RPAREN);
            } else {
                skip_balanced_any_parens(p, WASMICC_CPPPUNCT_LBRACE, WASMICC_CPPPUNCT_RBRACE);
            }
            (void)cx_match_punct(p, WASMICC_CPPPUNCT_ELLIPSIS);
            if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
        }
        m->init_end = p->pos;
    }
    if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        cx_skip_braced_range(p, &m->body_start, &m->body_end);
    } else {
        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
    }
}

/* The name of a member function as __func__ gives it. */
static const char *method_own_name(const cx_parser *p, const wasmicc_cx_member *m)
{
    if (m->kind == WASMICC_CXMEM_DTOR) return cx_join(p, "~", m->name, "");
    if (m->is_conversion) return cx_join(p, "operator ", cx_full_type_text(p, m->type->ret), "");
    return m->name;
}

void cx_parse_method_body(
    cx_parser *p, wasmicc_cx_type *rec, wasmicc_cx_member *m, const cx_declarator *decl)
{
    wasmicc_cx_sym *sym = m->sym;
    const wasmicc_cx_type *fty = m->type;
    size_t saved_pos = p->pos;
    const wasmicc_cx_type *saved_cls = p->cur_class;
    wasmicc_cx_sym *saved_this = p->cur_this_sym;
    const char *saved_fn = p->cur_func_name;
    const wasmicc_cx_type *saved_ret = p->cur_ret_type;
    wasmicc_span saved_pg_span = p->pending_gt_span;
    int saved_pg = p->pending_gt;
    int saved_da = p->deduce_ret_auto;
    const int saved_holds = p->holds_access;
    const wasmicc_cx_type *saved_shape = p->deduce_ret_shape;
    const wasmicc_cx_type *saved_drt = p->deduced_ret_type;
    wasmicc_cx_decl *d;
    (void)saved_pg; (void)saved_pg_span;
    wasmicc_cx_sym **params = NULL;
    size_t pcnt = 0u, k;
    wasmicc_cx_stmt **pre_stmts = NULL;
    size_t pre_cnt = 0u, pre_cap = 0u;
    wasmicc_cx_stmt *body;

    if (sym == NULL || fty == NULL || m->body_end <= m->body_start) return;
    pcnt = m->is_static ? fty->param_count : (fty->param_count + 1u);
    if (pcnt > 0u) {
        params = (wasmicc_cx_sym **)wasmicc_arena_alloc(p->arena, pcnt * sizeof(wasmicc_cx_sym *));
    }

    p->cur_class = rec;
    p->holds_access = 0;
    p->cur_func_name = method_own_name(p, m);
    cx_push_scope_kind(p, CXSCOPE_FUNC);

    if (!m->is_static) {
        const wasmicc_cx_type *rt = m->is_const_method
            ? wasmicc_cx_type_qual(p->arena, rec, 1, 0) : rec;
        const wasmicc_cx_type *tpt = wasmicc_cx_type_ptr(p->arena, rt);
        wasmicc_cx_sym *ts = cx_insert_sym(p, "this", tpt, WASMICC_CXSYM_PARAM, sym->span);
        params[0] = ts;
        p->cur_this_sym = ts;
        for (k = 0u; k < fty->param_count; ++k) {
            const char *pn = (m->param_names != NULL && k < m->param_count) ? m->param_names[k] : NULL;
            if (pn == NULL) pn = cx_fmt_temp_name(p, "_arg", p->temp_counter++);
            params[k + 1u] = cx_insert_sym(p, pn, fty->params[k], WASMICC_CXSYM_PARAM, sym->span);
        }
    } else {
        p->cur_this_sym = NULL;
        for (k = 0u; k < fty->param_count; ++k) {
            const char *pn = (m->param_names != NULL && k < m->param_count) ? m->param_names[k] : NULL;
            if (pn == NULL) pn = cx_fmt_temp_name(p, "_arg", p->temp_counter++);
            params[k] = cx_insert_sym(p, pn, fty->params[k], WASMICC_CXSYM_PARAM, sym->span);
        }
    }

    cx_bind_fn_pack(p, decl != NULL ? decl : (const cx_declarator *)m->fn_decl, params != NULL && !m->is_static ? params + 1 : params);
    if (m->kind == WASMICC_CXMEM_CTOR && params != NULL) {
        cx_emit_ctor_prologue(p, rec, params[0], m->init_start, m->init_end, NULL,
                           &pre_stmts, &pre_cnt, &pre_cap, sym->span);
    }

    p->pos = m->body_start;
    cx_begin_result(p, m->kind == WASMICC_CXMEM_CTOR || m->kind == WASMICC_CXMEM_DTOR
                           ? wasmicc_cx_type_prim(WASMICC_CX_VOID) : fty->ret, m->is_auto_ret, m->is_decltype_auto);
    body = cx_parse_block(p);
    if (m->is_auto_ret) {
        const wasmicc_cx_type *rt = p->deduced_ret_type != NULL
            ? p->deduced_ret_type : wasmicc_cx_type_prim(WASMICC_CX_VOID);
        const wasmicc_cx_type *nu = wasmicc_cx_type_func(
            p->arena, rt, fty->params, fty->param_count, fty->is_variadic);
        const wasmicc_cx_type **cp = sym->type != NULL ? sym->type->params : NULL;
        size_t cpc = sym->type != NULL ? sym->type->param_count : 0u;
        m->type = nu;
        sym->type = wasmicc_cx_type_func(p->arena, rt, cp, cpc, sym->type != NULL ? sym->type->is_variadic : 0);
    }
    p->deduce_ret_auto = saved_da;
    p->deduce_ret_shape = saved_shape;
    p->deduced_ret_type = saved_drt;

    if (m->kind == WASMICC_CXMEM_CTOR && pre_cnt > 0u && body != NULL && body->kind == WASMICC_CXSTMT_BLOCK) {
        size_t tot = pre_cnt + body->as.block.count;
        wasmicc_cx_stmt **merged = (wasmicc_cx_stmt **)wasmicc_arena_alloc(p->arena, tot * sizeof(wasmicc_cx_stmt *));
        memcpy(merged, pre_stmts, pre_cnt * sizeof(wasmicc_cx_stmt *));
        if (body->as.block.count > 0u) {
            memcpy(merged + pre_cnt, body->as.block.stmts, body->as.block.count * sizeof(wasmicc_cx_stmt *));
        }
        body->as.block.stmts = merged;
        body->as.block.count = tot;
    }
    if (m->kind == WASMICC_CXMEM_DTOR && rec->cls != NULL && body != NULL && body->kind == WASMICC_CXSTMT_BLOCK) {
        size_t i;
        cx_check_parts_dtor(p, rec, sym->span);
        if (rec->cls->has_vtable && rec->cls->vtable_sym != NULL && params != NULL) {
            wasmicc_cx_expr *th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sym->span);
            wasmicc_cx_expr *vstore;
            th->as.ident.sym = params[0];
            th->type = params[0]->type;
            vstore = cx_emit_vptr_store_expr(p, th, rec, sym->span);
            if (vstore != NULL) {
                wasmicc_cx_stmt *vs = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sym->span);
                size_t nc = body->as.block.count + 1u;
                wasmicc_cx_stmt **ns = (wasmicc_cx_stmt **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_stmt *));
                vs->as.expr_stmt.expr = vstore;
                ns[0] = vs;
                if (body->as.block.count > 0u) {
                    memcpy(ns + 1, body->as.block.stmts, body->as.block.count * sizeof(wasmicc_cx_stmt *));
                }
                body->as.block.stmts = ns;
                body->as.block.count = nc;
            }
        }
        for (i = rec->cls->member_count; i > 0u; --i) {
            const wasmicc_cx_member *fm = &rec->cls->members[i - 1u];
            if (cx_lives_with(rec, fm) && wasmicc_cx_type_has_dtor(fm->type) && params != NULL) {
                wasmicc_cx_expr *th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sym->span);
                wasmicc_cx_expr *mem = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, sym->span);
                wasmicc_cx_stmt *fd;
                th->as.ident.sym = params[0];
                th->type = params[0]->type;
                mem->as.member.base = th;
                mem->as.member.field_name = fm->name;
                mem->as.member.field = wasmicc_c_type_find_field(rec->c_type, fm->name);
                mem->as.member.is_arrow = 1;
                mem->type = fm->type;
                fd = cx_emit_dtor_call_stmt(p, cx_make_addr_of(p, mem, sym->span), fm->type, sym->span);
                if (fd != NULL) {
                    size_t nc = body->as.block.count + 1u;
                    wasmicc_cx_stmt **ns = (wasmicc_cx_stmt **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_stmt *));
                    if (body->as.block.count > 0u) {
                        memcpy(ns, body->as.block.stmts, body->as.block.count * sizeof(wasmicc_cx_stmt *));
                    }
                    ns[body->as.block.count] = fd;
                    body->as.block.stmts = ns;
                    body->as.block.count = nc;
                }
            }
        }
        if (rec->cls->base_class != NULL && rec->cls->base_class->cls != NULL &&
            rec->cls->base_class->cls->dtor_sym != NULL && params != NULL) {
            wasmicc_cx_expr *th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sym->span);
            wasmicc_cx_expr *bptr;
            wasmicc_cx_expr **bargs = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_expr *));
            wasmicc_cx_stmt *bd = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sym->span);
            size_t nc = body->as.block.count + 1u;
            wasmicc_cx_stmt **ns = (wasmicc_cx_stmt **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_stmt *));
            th->as.ident.sym = params[0];
            th->type = params[0]->type;
            bptr = cx_adjust_ptr_offset(p, th, wasmicc_cx_type_ptr(p->arena, rec->cls->base_class),
                                     (int32_t)rec->cls->base_offset, sym->span);
            bargs[0] = bptr;
            bd->as.expr_stmt.expr = cx_make_call_expr(p, rec->cls->base_class->cls->dtor_sym, bargs, 1u, sym->span);
            if (body->as.block.count > 0u) {
                memcpy(ns, body->as.block.stmts, body->as.block.count * sizeof(wasmicc_cx_stmt *));
            }
            ns[body->as.block.count] = bd;
            body->as.block.stmts = ns;
            body->as.block.count = nc;
        }
    }

    cx_pop_scope(p);
    p->pos = saved_pos;
    p->cur_class = saved_cls;
    p->holds_access = saved_holds;
    p->cur_this_sym = saved_this;
    p->cur_func_name = saved_fn;
    p->cur_ret_type = saved_ret;

    d = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
    d->kind = WASMICC_CXDECL_FUNC;
    d->sym = sym;
    d->span = sym->span;
    d->params = params;
    d->param_count = pcnt;
    d->body = body;
    /* a lambda is constexpr when its body allows it */
    if (sym != NULL && (sym->is_constexpr || rec->cls->is_lambda)) sym->constexpr_decl = d;
    if (p->cur_tu != NULL && p->cur_tu_cap != NULL) cx_append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
}

/* ---------- Type & Declarator Parsing ---------- */


/* ---------- Friends ---------- */

/* Finds a function declared in this scope, also one that only a friend declaration has named so far. */
wasmicc_cx_sym *cx_find_declared_fn(cx_parser *p, const char *mname)
{
    wasmicc_cx_sym *sym = cx_lookup_func_by_mangled(p->scope, mname);
    size_t i;
    for (i = 0u; sym == NULL && i < p->hidden_friend_count; ++i) {
        if (strcmp(p->hidden_friends[i]->mangled_name, mname) == 0) {
            sym = p->hidden_friends[i];
            cx_insert_existing_sym(p, p->scope, sym);
        }
    }
    return sym;
}

void cx_add_friend_name(cx_parser *p, wasmicc_cx_class_info *ci, const char *name)
{
    size_t n = ci->friend_func_count;
    const char **nf = (const char **)wasmicc_arena_alloc(p->arena, (n + 1u) * sizeof(const char *));
    if (n > 0u) memcpy(nf, ci->friend_funcs, n * sizeof(const char *));
    nf[n] = name;
    ci->friend_funcs = nf;
    ci->friend_func_count = n + 1u;
}

void cx_add_friend_tmpl(cx_parser *p, wasmicc_cx_class_info *ci, cx_template_def *td)
{
    size_t n = ci->friend_tmpl_count;
    void **nf = (void **)wasmicc_arena_alloc(p->arena, (n + 1u) * sizeof(void *));
    if (n > 0u) memcpy(nf, ci->friend_tmpls, n * sizeof(void *));
    nf[n] = td;
    ci->friend_tmpls = nf;
    ci->friend_tmpl_count = n + 1u;
}

static void add_friend_class(cx_parser *p, wasmicc_cx_class_info *ci, const wasmicc_cx_type *ft)
{
    size_t n = ci->friend_class_count;
    const wasmicc_cx_type **nf = (const wasmicc_cx_type **)wasmicc_arena_alloc(
        p->arena, (n + 1u) * sizeof(const wasmicc_cx_type *));
    if (n > 0u) memcpy(nf, ci->friend_classes, n * sizeof(const wasmicc_cx_type *));
    nf[n] = ft;
    ci->friend_classes = nf;
    ci->friend_class_count = n + 1u;
}

static void add_friend_sym(cx_parser *p, wasmicc_cx_class_info *ci, wasmicc_cx_sym *sym)
{
    size_t n = ci->friend_sym_count;
    wasmicc_cx_sym **nf = (wasmicc_cx_sym **)wasmicc_arena_alloc(p->arena, (n + 1u) * sizeof(wasmicc_cx_sym *));
    if (n > 0u) memcpy(nf, ci->friend_syms, n * sizeof(wasmicc_cx_sym *));
    nf[n] = sym;
    ci->friend_syms = nf;
    ci->friend_sym_count = n + 1u;
}

/* Returns the function a friend declaration names, visible only through its arguments until redeclared. */
static wasmicc_cx_sym *declare_friend_fn(cx_parser *p, const cx_decl_specs *ds, const cx_declarator *decl)
{
    const char **parts;
    size_t cnt = 0u, i;
    const char *mname;
    wasmicc_cx_sym *sym;
    wasmicc_cx_sym **nh;
    parts = cx_collect_ns_parts(p, p->cur_ns, &cnt);
    mname = wasmicc_cx_mangle_func(p->arena, parts, cnt, decl->name, decl->type);
    sym = cx_lookup_func_by_mangled(p->cur_ns->scope, mname);
    for (i = 0u; sym == NULL && i < p->hidden_friend_count; ++i) {
        if (strcmp(p->hidden_friends[i]->mangled_name, mname) == 0) sym = p->hidden_friends[i];
    }
    if (sym != NULL) return sym;
    sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    sym->name = decl->name;
    sym->mangled_name = mname;
    sym->type = decl->type;
    sym->kind = WASMICC_CXSYM_FUNC;
    sym->span = decl->span;
    sym->is_constexpr = ds->is_constexpr;
    sym->is_inline = ds->is_inline || ds->is_constexpr;
    sym->default_args = decl->default_args;
    sym->default_arg_count = decl->param_count;
    nh = (wasmicc_cx_sym **)wasmicc_arena_alloc(p->arena, (p->hidden_friend_count + 1u) * sizeof(*nh));
    if (p->hidden_friend_count > 0u) memcpy(nh, p->hidden_friends, p->hidden_friend_count * sizeof(*nh));
    nh[p->hidden_friend_count++] = sym;
    p->hidden_friends = nh;
    return sym;
}

/* Finds a class of this name around the current place: a nested class, or an enclosing class itself. */
static const wasmicc_cx_type *find_class_around(const cx_parser *p, const char *name)
{
    const cx_scope *s;
    size_t i;
    for (s = p->scope; s != NULL && s->class_scope != NULL; s = s->parent) {
        const wasmicc_cx_type *c = s->class_scope;
        const cx_template_def *td = c->cls != NULL ? (const cx_template_def *)c->tmpl_def : NULL;
        for (i = s->tag_count; i > 0u; --i) {
            if (strcmp(s->tags[i - 1u].name, name) == 0) return s->tags[i - 1u].type;
        }
        if (strcmp(td != NULL ? td->name : c->tag != NULL ? c->tag : "", name) == 0) return c;
    }
    return NULL;
}

/* Parses what follows "friend" in a class: a class, a function or a function definition. */
static void parse_friend(cx_parser *p, wasmicc_cx_type *ty)
{
    cx_decl_specs ds;
    cx_declarator decl;
    wasmicc_cx_sym *sym;
    cx_place place;
    if ((cx_at_kw(p, WASMICC_CPPKW_CLASS) || cx_at_kw(p, WASMICC_CPPKW_STRUCT)) &&
        cx_peek_n(p, 2u)->kind == WASMICC_TOK_PUNCT && cx_peek_n(p, 2u)->subkind == WASMICC_CPPPUNCT_SEMI) {
        int is_class = cx_at_kw(p, WASMICC_CPPKW_CLASS);
        cx_scope *saved_sc = p->scope;
        const wasmicc_cx_type *ft;
        cx_advance(p);
        ft = cx_peek(p)->kind == WASMICC_TOK_IDENT ? find_class_around(p, cx_peek(p)->text) : NULL;
        if (ft != NULL) {
            cx_advance(p);
        } else {
            while (p->scope->class_scope != NULL && p->scope->parent != NULL) p->scope = p->scope->parent;
            ft = parse_record_spec(p, 0, is_class);
            p->scope = saved_sc;
        }
        if (ft != NULL) add_friend_class(p, ty->cls, ft);
        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
        return;
    }
    cx_parse_decl_specs(p, &ds);
    if (cx_match_punct(p, WASMICC_CPPPUNCT_SEMI)) {
        if (ds.type != NULL && ds.type->cls != NULL) add_friend_class(p, ty->cls, ds.type);
        return;
    }
    p->names_friend = 1;
    cx_parse_declarator(p, ds.type, 0, &decl);
    p->names_friend = 0;
    if (decl.name == NULL || decl.type == NULL || decl.type->kind != WASMICC_CX_FUNC) {
        cx_error_at(p, cx_peek(p)->span, "expected a class or function after 'friend'", NULL);
        return;
    }
    if (decl.targs_at != 0u) {
        cx_check_friend_spec(p, &decl);
        cx_add_friend_name(p, ty->cls, decl.name);
        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
        return;
    }
    if (ds.is_static || ds.is_virtual || ds.is_explicit) {
        cx_error_always(p, decl.span, "a friend cannot be static, virtual or explicit", "remove the word before the type");
    }
    if (decl.qual_rec == NULL) cx_check_operator(p, &ds, &decl, 0);
    cx_add_friend_name(p, ty->cls, decl.name);
    (void)cx_match_kw(p, WASMICC_CPPKW_CONST);
    if (decl.qual_rec != NULL) {
        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
        return; /* a member of another class, already declared there */
    }
    cx_save_place(p, &place);
    if (decl.qual_ns != NULL) cx_enter_place(p, decl.qual_ns, NULL);
    sym = declare_friend_fn(p, &ds, &decl);
    cx_restore_place(p, &place);
    add_friend_sym(p, ty->cls, sym);
    if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        size_t body_end = 0u;
        cx_fn_body *b = cx_new_fn_body(p);
        b->sym = sym;
        b->scope = p->scope;
        b->ns = p->cur_ns;
        b->decl = decl;
        b->is_auto = ds.is_auto && !decl.has_trailing_ret;
        b->is_decltype_auto = ds.is_decltype_auto;
        b->has_body = 1;
        b->span = decl.span;
        cx_skip_braced_range(p, &b->body_pos, &body_end);
        sym->is_inline = 1;
        sym->fn_body = b;
    } else {
        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
    }
}

/* Says whether member functions wait until they are used, as in a class made from a template. */
static int bodies_are_lazy(const cx_parser *p)
{
    return p->inst_depth > 0u && p->cur_func_name == NULL && p->in_outside != CXOUT_EXPLICIT;
}

/* Makes the record of what sym, a member of the template class rec, leaves at pos until it is used. */
static cx_fn_body *keep_for_use(cx_parser *p, wasmicc_cx_type *rec, wasmicc_cx_sym *sym, size_t pos)
{
    cx_fn_body *b = cx_new_fn_body(p);
    b->sym = sym;
    b->rec = rec;
    b->scope = p->scope;
    b->ns = p->cur_ns;
    b->has_body = 1;
    b->body_pos = pos;
    b->span = p->inst != NULL ? p->inst->span : sym->span;
    b->user = p->inst != NULL ? p->inst->outer : NULL;
    sym->fn_body = b;
    return b;
}

static int body_waits(const cx_parser *p, const wasmicc_cx_member *m)
{
    if (p->cur_class != NULL && p->cur_class->cls->keeps_bodies && p->in_outside != CXOUT_EXPLICIT) return 1;
    return bodies_are_lazy(p) && !m->is_virtual && !m->sym->is_virtual && !m->is_auto_ret;
}

/* Parses the body of a member function now, or keeps it until the function is used. */
void cx_finish_method_body(cx_parser *p, wasmicc_cx_type *rec, wasmicc_cx_member *m)
{
    cx_fn_body *b;
    if (m->sym == NULL || m->body_end <= m->body_start || m->sym->fn_body != NULL) return;
    if (!body_waits(p, m)) {
        cx_parse_method_body(p, rec, m, NULL);
        return;
    }
    b = keep_for_use(p, rec, m->sym, m->body_start);
    b->member = (wasmicc_cx_member *)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_member));
    *b->member = *m;
}

/* Lets the member functions declared so far be called while the template class rec is still being read. */
void cx_keep_bodies_so_far(cx_parser *p, wasmicc_cx_type *rec)
{
    size_t i;
    for (i = 0u; i < rec->cls->member_count; ++i) {
        wasmicc_cx_member *m = &rec->cls->members[i];
        if (m->sym != NULL && m->kind == WASMICC_CXMEM_METHOD && body_waits(p, m)) cx_finish_method_body(p, rec, m);
    }
}

/* Steps over the initialiser here, up to the ',' or ';' behind it. */
static void skip_initialiser(cx_parser *p)
{
    int depth = 0;
    size_t after;
    for (; p->pos < p->count && p->toks[p->pos].kind != WASMICC_TOK_EOF; ++p->pos) {
        const wasmicc_tok *t = &p->toks[p->pos];
        if (t->kind == WASMICC_TOK_IDENT && p->pos + 1u < p->count &&
            p->toks[p->pos + 1u].kind == WASMICC_TOK_PUNCT && p->toks[p->pos + 1u].subkind == WASMICC_CPPPUNCT_LT &&
            (cx_lookup_sym(p, t->text) == NULL || cx_lookup_template(p, t->text) != NULL) &&
            cx_skip_tmpl_angle_pos(p, p->pos + 1u, &after)) {
            p->pos = after - 1u;
            continue;
        }
        if (t->kind != WASMICC_TOK_PUNCT) continue;
        switch ((wasmicc_cpp_punct_id)t->subkind) {
        case WASMICC_CPPPUNCT_LPAREN:
        case WASMICC_CPPPUNCT_LBRACKET:
        case WASMICC_CPPPUNCT_LBRACE:
            depth++;
            break;
        case WASMICC_CPPPUNCT_RPAREN:
        case WASMICC_CPPPUNCT_RBRACKET:
        case WASMICC_CPPPUNCT_RBRACE:
            if (depth-- == 0) return;
            break;
        case WASMICC_CPPPUNCT_COMMA:
        case WASMICC_CPPPUNCT_SEMI:
            if (depth == 0) return;
            break;
        default:
            break;
        }
    }
}

/* Steps over the initialiser of a static member that waits until the member is used; returns 0 if it cannot wait. */
static int initialiser_waits(cx_parser *p, const cx_decl_specs *ds, const wasmicc_cx_type *ty)
{
    if (!bodies_are_lazy(p) || ds->is_auto || ds->ctad_td != NULL || ty == NULL) return 0;
    if (ty->kind == WASMICC_CX_ARRAY && ty->array_len == 0u) return 0;
    if (!cx_at_punct(p, WASMICC_CPPPUNCT_ASSIGN) && !cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) return 0;
    skip_initialiser(p);
    return 1;
}

/* Keeps the initialiser at pos of a static data member of rec until the member is used. */
static void keep_initialiser(cx_parser *p, wasmicc_cx_type *rec, wasmicc_cx_sym *sym, size_t pos)
{
    keep_for_use(p, rec, sym, pos)->is_var = 1;
}

/* Leaves the function bodies of rec to the class around it when that one is not complete yet. */
static int wait_for_outer_class(cx_parser *p, wasmicc_cx_type *rec)
{
    const cx_scope *around = p->scope->parent;
    const wasmicc_cx_type *outer = around != NULL ? around->class_scope : NULL;
    wasmicc_cx_class_info *ci;
    wasmicc_cx_type **list;
    if (outer == NULL || outer->is_complete) return 0;
    ci = outer->cls;
    list = (wasmicc_cx_type **)wasmicc_arena_alloc(p->arena, (ci->unread_count + 1u) * sizeof(wasmicc_cx_type *));
    if (ci->unread_count > 0u) memcpy(list, ci->unread, ci->unread_count * sizeof(wasmicc_cx_type *));
    list[ci->unread_count++] = rec;
    ci->unread = list;
    return 1;
}

/* Notes that the member pointer e = &rec::name must wait for the end of rec. */
static void open_offset(cx_parser *p, wasmicc_cx_expr *e, const wasmicc_cx_type *rec, const char *name)
{
    cx_open_offset *o = (cx_open_offset *)wasmicc_arena_alloc(p->arena, sizeof(cx_open_offset));
    e->as.int_lit.is_open = 1;
    o->expr = e;
    o->rec = rec;
    o->name = name;
    o->next = p->open_offsets;
    p->open_offsets = o;
    p->open_offset_count++;
}

/* Gives the member pointers that waited for the end of rec their offsets. */
static void settle_offsets(cx_parser *p, const wasmicc_cx_type *rec)
{
    cx_open_offset **at = &p->open_offsets;
    while (*at != NULL) {
        cx_open_offset *o = *at;
        if (o->rec->cls != rec->cls) {
            at = &o->next;
            continue;
        }
        o->expr->as.int_lit.val = (int64_t)cx_compute_member_offset_in_class(rec, o->name) + 1;
        o->expr->as.int_lit.is_open = 0;
        *at = o->next;
    }
}

/* Reads the function bodies and waiting values of the current class rec, after those of the classes nested in it. */
static void finish_class_bodies(cx_parser *p, wasmicc_cx_type *rec)
{
    cx_scope *scope = p->scope;
    size_t i;
    for (i = 0u; i < rec->cls->unread_count; ++i) {
        wasmicc_cx_type *nested = rec->cls->unread[i];
        p->scope = (cx_scope *)nested->cls->scope;
        p->cur_class = nested;
        finish_class_bodies(p, nested);
    }
    p->scope = scope;
    p->cur_class = rec;
    for (i = 0u; !rec->cls->keeps_bodies && p->inst_depth == 0u && i < rec->cls->member_count; ++i) {
        const wasmicc_cx_member *m = &rec->cls->members[i];
        if (m->kind == WASMICC_CXMEM_STATIC_VAR && m->sym != NULL && m->sym->fn_body != NULL) cx_complete_fn(p, m->sym);
    }
    for (i = 0u; i < rec->cls->member_count; ++i) {
        if (rec->cls->members[i].body_end > rec->cls->members[i].body_start) {
            cx_finish_method_body(p, rec, &rec->cls->members[i]);
        }
    }
    for (i = 0u; p->inst_depth == 0u && i < rec->cls->friend_sym_count; ++i) {
        cx_complete_fn(p, rec->cls->friend_syms[i]);
    }
}

/* Parses the type in "operator T", which ends before the parameter list. */
const wasmicc_cx_type *cx_parse_conversion_type(cx_parser *p)
{
    cx_decl_specs ds;
    const wasmicc_cx_type *ty;
    cx_parse_decl_specs(p, &ds);
    ty = ds.type;
    for (;;) {
        if (cx_match_punct(p, WASMICC_CPPPUNCT_AMP)) {
            ty = wasmicc_cx_type_lref(p->arena, ty);
        } else if (cx_match_punct(p, WASMICC_CPPPUNCT_ANDAND)) {
            ty = wasmicc_cx_type_rref(p->arena, ty);
        } else if (cx_match_punct(p, WASMICC_CPPPUNCT_STAR)) {
            int is_const = 0, is_volatile = 0;
            for (;;) {
                if (cx_match_kw(p, WASMICC_CPPKW_CONST)) is_const = 1;
                else if (cx_match_kw(p, WASMICC_CPPKW_VOLATILE)) is_volatile = 1;
                else break;
            }
            ty = wasmicc_cx_type_ptr(p->arena, ty);
            if (is_const || is_volatile) ty = wasmicc_cx_type_qual(p->arena, ty, is_const, is_volatile);
        } else {
            return ty;
        }
    }
}

/* Finds the type a class or enum head names; a declaration only looks in the current scope. */
static wasmicc_cx_type *lookup_head_tag(const cx_parser *p, const char *tag, int is_declaration)
{
    const cx_scope *s = p->scope;
    size_t i;
    if (!is_declaration) return cx_lookup_tag(p, tag);
    for (i = s->tag_count; i > 0u; --i) {
        if (strcmp(s->tags[i - 1u].name, tag) == 0) return s->tags[i - 1u].type;
    }
    return NULL;
}

/* Makes the classes and enums declared in this scope since from members of the class. */
static void add_nested_types(cx_parser *p, wasmicc_cx_type *rec, size_t from, size_t first_sym, wasmicc_cx_access access)
{
    for (; first_sym < p->scope->sym_count; ++first_sym) {
        if (p->scope->syms[first_sym]->kind == WASMICC_CXSYM_ENUM_CONST) p->scope->syms[first_sym]->access = access;
    }
    for (; from < p->scope->tag_count; ++from) {
        wasmicc_cx_member *cm = cx_add_class_member(p, rec->cls);
        cm->kind = WASMICC_CXMEM_TYPEDEF;
        cm->access = access;
        cm->name = p->scope->tags[from].name;
        cm->type = p->scope->tags[from].type;
        cm->sym = cx_lookup_sym_in(p->scope, cm->name);
    }
}

/* Adds copies of the members called name of class from to class ty; returns how many there are. */
static size_t use_members(
    cx_parser *p, wasmicc_cx_type *ty, const wasmicc_cx_type *from, const char *name,
    const wasmicc_cx_type *conv_to, wasmicc_cx_access access)
{
    size_t k, found = 0u;
    for (; from != NULL && from->cls != NULL && found == 0u; from = from->cls->base_class) {
        if (from->unqual_self != NULL) from = from->unqual_self;
        for (k = 0u; k < from->cls->member_count; ++k) {
            const wasmicc_cx_member *bm = &from->cls->members[k];
            wasmicc_cx_member *cm;
            if (bm->name == NULL || strcmp(bm->name, name) != 0 || bm->kind == WASMICC_CXMEM_CTOR ||
                bm->kind == WASMICC_CXMEM_DTOR ||
                (bm->tmpl_def != NULL && ((const cx_template_def *)bm->tmpl_def)->is_ctor) ||
                (conv_to != NULL && !cx_type_strict_equal(bm->type->ret, conv_to))) {
                continue;
            }
            cx_check_member_access_combined(p, from, from, bm, bm->access, cx_peek_n(p, -1)->span);
            cm = cx_add_class_member(p, ty->cls);
            *cm = *bm;
            cm->access = access;
            cm->body_start = 0u;
            cm->body_end = 0u;
            if (cm->owner_class == NULL) cm->owner_class = from;
            if (cm->kind == WASMICC_CXMEM_TYPEDEF) {
                cm->sym = cx_insert_sym(p, name, bm->type, WASMICC_CXSYM_TYPEDEF, cx_peek(p)->span);
            }
            found++;
        }
    }
    return found;
}

/* Gives the class being read the enumerator called name of class from; returns 0 when there is none. */
static int use_enumerator(cx_parser *p, const wasmicc_cx_type *from, const char *name, wasmicc_cx_access access)
{
    const wasmicc_cx_sym *es = name != NULL ? cx_find_class_enumerator(from, name) : NULL;
    wasmicc_cx_sym *copy;
    if (es == NULL) return 0;
    cx_check_enumerator_access(p, from, es, cx_peek_n(p, -1)->span);
    copy = (wasmicc_cx_sym *)wasmicc_arena_alloc(p->arena, sizeof(*copy));
    *copy = *es;
    copy->access = access;
    cx_insert_existing_sym(p, p->scope, copy);
    return 1;
}

/* Parses the rest of "using Base::name, ...;" in class ty; returns 1 when it names the base's constructors. */
static int parse_class_using(cx_parser *p, wasmicc_cx_type *ty, wasmicc_cx_access access)
{
    int takes_ctors = 0;
    do {
        const wasmicc_span sp = cx_peek(p)->span;
        const wasmicc_cx_type *from = NULL, *conv_to = NULL;
        const char *name;
        size_t end;
        int is_ctor;
        (void)cx_match_kw(p, WASMICC_CPPKW_TYPENAME);
        if (cx_at_outside_name(p, &end)) from = cx_qualifier_class(p, end);
        if (from == NULL || from->cls == NULL || !cx_is_derived(p, ty, from) || wasmicc_cx_type_equal_unqual(ty, from)) {
            if (ty->cls->lacks_base) p->is_quiet = 1;
            cx_error_at(p, sp, "a using-declaration in a class must name a member of a base class", NULL);
            return takes_ctors;
        }
        is_ctor = p->toks[end].kind == WASMICC_TOK_IDENT &&
                  (cx_repeats_qualifier(p, end) || strcmp(p->toks[end].text, cx_class_short_name(from)) == 0);
        p->pos = end;
        p->pending_gt = 0;
        if (is_ctor) {
            cx_advance(p);
            if (!wasmicc_cx_type_equal_unqual(from, ty->cls->base_class)) {
                cx_error_always(p, sp, "only the constructors of a direct base class can be inherited", NULL);
            }
            takes_ctors = 1;
            continue;
        }
        if (cx_match_kw(p, WASMICC_CPPKW_OPERATOR)) {
            if (cx_is_type_start(p)) {
                conv_to = cx_parse_typename(p);
                name = "operator$conv";
            } else {
                name = cx_parse_operator_name(p);
            }
        } else {
            name = cx_advance(p)->text;
        }
        if (use_members(p, ty, from, name, conv_to, access) == 0u && !use_enumerator(p, from, name, access) &&
            cx_find_class_member_template(from, name) == NULL) {
            if (name == NULL) cx_error_types(p, sp, "'%1' has no such member", NULL, from, NULL);
            else cx_error_no_member(p, from, name, sp);
        }
    } while (cx_match_punct(p, WASMICC_CPPPUNCT_COMMA));
    cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
    return takes_ctors;
}

/* The position of the "..." after the base class that starts here, or 0. */
static size_t base_pack_end(const cx_parser *p)
{
    size_t k = p->pos;
    int depth = 0;
    for (; k < p->count && p->toks[k].kind != WASMICC_TOK_EOF; ++k) {
        if (p->toks[k].kind != WASMICC_TOK_PUNCT) continue;
        switch (p->toks[k].subkind) {
        case WASMICC_CPPPUNCT_LT:
        case WASMICC_CPPPUNCT_LPAREN: depth++; break;
        case WASMICC_CPPPUNCT_GT:
        case WASMICC_CPPPUNCT_RPAREN: depth--; break;
        case WASMICC_CPPPUNCT_RSHIFT: depth -= 2; break;
        case WASMICC_CPPPUNCT_ELLIPSIS: if (depth == 0) return k; break;
        case WASMICC_CPPPUNCT_LBRACE:
        case WASMICC_CPPPUNCT_COMMA:
        case WASMICC_CPPPUNCT_SEMI: if (depth <= 0) return 0u; break;
        default: break;
        }
    }
    return 0u;
}

static void check_default_args(cx_parser *p, wasmicc_cx_expr *const *args, const cx_declarator *decl);
static void skip_unknown_type(cx_parser *p);
static void report_qualified(cx_parser *p, size_t start);
static int check_name_free(
    cx_parser *p, const char *name, wasmicc_cx_sym_kind kind, const wasmicc_cx_type *ty, wasmicc_span sp);

/* Moves to the next member of a class, past what is left of one with an error; 0 at the end of the class. */
static int next_member(cx_parser *p, size_t *io_start)
{
    if (p->is_quiet) p->cur_class->cls->is_broken = 1;
    end_stmt(p, *io_start);
    *io_start = p->pos;
    p->is_quiet = 0;
    return !cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_RBRACE);
}

/* Gives the place of the '~' when a member that starts here is a destructor, else 0. */
static size_t dtor_at(const cx_parser *p)
{
    size_t k = p->pos;
    while (p->toks[k].kind == WASMICC_TOK_KEYWORD && p->toks[k].subkind != WASMICC_CPPKW_OPERATOR) k++;
    return cx_punct_at(p, k, WASMICC_CPPPUNCT_TILDE) ? k : 0u;
}

const wasmicc_cx_type *cx_parse_record_spec_into(
    cx_parser *p, int is_union, int is_class, wasmicc_cx_type *pre_rec)
{
    wasmicc_span sp = cx_peek(p)->span;
    const char *tag = NULL;
    const char *short_tag = NULL;
    wasmicc_cx_type *ty = NULL;
    const wasmicc_cx_type *base_ty = NULL;
    wasmicc_cx_access base_acc = is_class ? WASMICC_CXACC_PRIVATE : WASMICC_CXACC_PUBLIC;
    int cls_final = 0, is_declaration = 0, is_broken = 0, lacks_base = 0;
    uint32_t align = 0u, pack;
    cx_attrs attrs;
    cx_place place;
    size_t qual_end, base_start;

    cx_save_place(p, &place);

    memset(&attrs, 0, sizeof(attrs));
    do {
        parse_attributes(p, &attrs);
    } while (parse_alignas(p, &align));

    if (pre_rec != NULL) {
        ty = pre_rec;
        tag = pre_rec->tag;
        short_tag = pre_rec->tmpl_def != NULL
            ? ((const cx_template_def *)pre_rec->tmpl_def)->name : tag;
        if (cx_at_outside_name(p, &qual_end)) p->pos = qual_end;
        if (cx_peek(p)->kind == WASMICC_TOK_IDENT) {
            size_t after;
            cx_advance(p);
            if (cx_at_punct(p, WASMICC_CPPPUNCT_LT) && cx_skip_tmpl_angle_pos(p, p->pos, &after)) p->pos = after;
        }
    } else if (cx_peek(p)->kind == WASMICC_TOK_IDENT || cx_at_punct(p, WASMICC_CPPPUNCT_COLONCOLON)) {
        if (cx_at_outside_name(p, &qual_end)) {
            cx_namespace *qual_ns = NULL;
            wasmicc_cx_type *qual_rec = NULL;
            if (cx_enter_qualifier(p, qual_end, &qual_ns, &qual_rec) &&
                cx_lookup_tag(p, cx_peek(p)->text) == NULL) {
                cx_error_with(p, cx_peek(p)->span, "no class '%1' was declared there", NULL, cx_peek(p)->text, NULL, NULL);
            }
        }
        tag = cx_advance(p)->text;
        short_tag = tag;
        is_declaration = cx_at_punct(p, WASMICC_CPPPUNCT_SEMI);
    }
    if (tok_is_ident_str(cx_peek(p), "final") &&
        (cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
         (cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_COLON ||
          cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LBRACE))) {
        cx_advance(p);
        cls_final = 1;
    }
    if (ty == NULL && tag != NULL) { /* the base clause may already name the class */
        ty = lookup_head_tag(p, tag, is_declaration || cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE) ||
                                     cx_at_punct(p, WASMICC_CPPPUNCT_COLON));
    }
    if (ty == NULL) {
        if (tag != NULL && cx_lookup_template_in(p->scope, tag) != NULL) {
            cx_error_with(p, sp, "'%1' is already declared here", NULL, tag, NULL, NULL);
        }
        ty = wasmicc_cx_type_record(p->arena, tag, is_union);
        if (tag != NULL) cx_insert_tag(p, tag, ty, sp);
    }
    base_start = p->pos;
    if (cx_at_punct(p, WASMICC_CPPPUNCT_COLON)) {
        cx_advance(p);
        if (ty->kind == WASMICC_CX_UNION) cx_error_always(p, cx_peek(p)->span, "a union cannot have a base class", NULL);
        {
            int base_cnt = 0;
            while (!cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE) && !cx_at_punct(p, WASMICC_CPPPUNCT_SEMI)) {
                if (cx_match_kw(p, WASMICC_CPPKW_PUBLIC)) {
                    if (base_cnt == 0) base_acc = WASMICC_CXACC_PUBLIC;
                    continue;
                }
                if (cx_match_kw(p, WASMICC_CPPKW_PROTECTED)) {
                    if (base_cnt == 0) base_acc = WASMICC_CXACC_PROTECTED;
                    continue;
                }
                if (cx_match_kw(p, WASMICC_CPPKW_PRIVATE)) {
                    if (base_cnt == 0) base_acc = WASMICC_CXACC_PRIVATE;
                    continue;
                }
                if (cx_at_kw(p, WASMICC_CPPKW_VIRTUAL)) {
                    cx_error_unsupported(p, CXFEAT_VIRTUAL_BASES, cx_advance(p)->span);
                    continue;
                }
                if (cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) {
                    base_cnt++;
                    continue;
                }
                if (cx_peek(p)->kind == WASMICC_TOK_IDENT || cx_at_punct(p, WASMICC_CPPPUNCT_COLONCOLON) ||
                    cx_at_kw(p, WASMICC_CPPKW_DECLTYPE)) {
                    wasmicc_cx_sym *qsym = NULL;
                    const wasmicc_cx_type *qet = NULL;
                    int64_t qev = 0;
                    int qiev = 0;
                    size_t qend = 0u;
                    int qgt = 0;
                    const wasmicc_cx_type *bt = NULL;
                    size_t b_start = p->pos, b_end = base_pack_end(p), n = 0u, ei;
                    if (b_end != 0u && cx_find_pack_len_in_range(p, b_start, b_end, &n)) {
                        const int saved_cur = p->pack_elem_cursor;
                        for (ei = 0u; ei < n; ++ei) {
                            p->pos = b_start;
                            p->pack_elem_cursor = (int)ei;
                            bt = cx_parse_typename(p);
                            if (bt != NULL && bt->unqual_self != NULL) bt = bt->unqual_self;
                            (void)cx_require_class(p, bt, sp);
                            if (base_cnt++ == 0) base_ty = bt;
                        }
                        p->pack_elem_cursor = saved_cur;
                        p->pos = b_end + 1u;
                        continue;
                    }
                    if (cx_at_kw(p, WASMICC_CPPKW_DECLTYPE)) {
                        bt = cx_parse_typename(p);
                    } else if (cx_resolve_qualified_mut(p, p->pos, &qend, &qgt, &qsym, &qet, &qev, &qiev) &&
                        qsym != NULL && qsym->kind == WASMICC_CXSYM_TYPEDEF) {
                        bt = qsym->type;
                        p->pos = qend;
                        p->pending_gt = qgt;
                    } else if (cx_peek(p)->kind == WASMICC_TOK_IDENT) {
                        cx_template_def *btd = cx_lookup_template(p, cx_peek(p)->text);
                        if (btd != NULL && (btd->kind == CXTMPL_CLASS || btd->kind == CXTMPL_ALIAS) &&
                            cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                            cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LT) {
                            wasmicc_span bsp = cx_advance(p)->span;
                            bt = cx_parse_and_instantiate_tmpl_type(p, btd, bsp);
                        } else {
                            const char *bname = cx_advance(p)->text;
                            bt = cx_lookup_tag(p, bname);
                            if (bt == NULL) {
                                wasmicc_cx_sym *bsym = cx_lookup_sym(p, bname);
                                if (bsym != NULL && bsym->kind == WASMICC_CXSYM_TYPEDEF) bt = bsym->type;
                            }
                        }
                    } else {
                        cx_advance(p);
                    }
                    if (bt != NULL && bt->unqual_self != NULL) bt = bt->unqual_self;
                    (void)cx_require_class(p, bt, p->toks[b_start].span);
                    if (base_cnt == 0) {
                        base_cnt = 1;
                        base_ty = bt;
                        if (base_ty != NULL && base_ty->cls != NULL && base_ty->cls->is_final) {
                            cx_error_types(p, p->toks[b_start].span, "'%1' is final, so it cannot be a base class", NULL, base_ty, NULL);
                        } else if (base_ty != NULL && base_ty->kind == WASMICC_CX_UNION) {
                            cx_error_types(p, p->toks[b_start].span, "'%1' is a union, so it cannot be a base class", NULL, base_ty, NULL);
                        } else if (base_ty == NULL) {
                            cx_error_with(p, p->toks[b_start].span, "'%1' is not a class", NULL, p->toks[b_start].text, NULL, NULL);
                        } else if (p->soft_mode == CXSOFT_NONE && (!cx_type_is_record(base_ty) || base_ty->cls == NULL)) {
                            if (base_ty->kind != WASMICC_CX_TPARAM) {
                                cx_error_types(p, p->toks[b_start].span, "'%1' is not a class", NULL, base_ty, NULL);
                            }
                            base_ty = NULL;
                            is_broken = 1;
                        }
                    }
                } else {
                    cx_error_at(p, cx_peek(p)->span, "expected a base class", NULL);
                    cx_advance(p);
                }
            }
            if (base_cnt > 1) {
                cx_error_unsupported(p, CXFEAT_MULTIPLE_BASES, sp);
                lacks_base = p->soft_mode == CXSOFT_NONE;
            }
        }
    }

    if (ty->cls == NULL) cx_init_class_info(p, ty, is_class);
    if (is_broken || lacks_base) ty->cls->is_broken = 1;
    ty->cls->lacks_base = lacks_base;
    if (cls_final) ty->cls->is_final = 1;
    if (base_ty != NULL) {
        ty->cls->base_class = base_ty;
        if (base_ty->cls != NULL) base_ty->cls->is_base = 1;
        ty->cls->base_access = base_acc;
        ty->cls->has_dependent_base = cx_range_names_tparam(p, base_start, p->pos);
    }

    if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE) && tag != NULL && pre_rec == NULL && ty->is_complete) {
        cx_error_with(p, sp, "'%1' is already defined", NULL, tag, NULL, NULL);
        ty = wasmicc_cx_type_record(p->arena, tag, is_union);
        cx_init_class_info(p, ty, is_class);
    }
    pack = cx_peek(p)->pack;
    if (cx_match_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        wasmicc_c_field *c_fields = NULL;
        const wasmicc_cx_type **f_cx = NULL;
        size_t fcnt = 0u, fcap = 0u;
        wasmicc_cx_access access = is_class ? WASMICC_CXACC_PRIVATE : WASMICC_CXACC_PUBLIC;
        const wasmicc_cx_type *saved_cls = p->cur_class;
        const int saved_quiet = p->is_quiet, saved_holds = p->holds_access;
        int takes_ctors = 0;
        size_t i, loop_start = p->pos;

        p->cur_class = ty;
        cx_push_scope(p);
        p->scope->class_scope = ty;
        ty->cls->scope = p->scope;
        ty->cls->def_ns = p->cur_ns;
        if (short_tag != NULL && ty->tmpl_def != NULL) {
            cx_insert_sym(p, short_tag, ty, WASMICC_CXSYM_TYPEDEF, sp);
        }

        p->is_quiet = 0;
        p->holds_access = 0;
        while (next_member(p, &loop_start)) {
            if (cx_match_punct(p, WASMICC_CPPPUNCT_SEMI)) continue;
            if (cx_match_kw(p, WASMICC_CPPKW_PUBLIC)) {
                cx_expect_punct(p, WASMICC_CPPPUNCT_COLON, "expected ':'", "insert ':'");
                access = WASMICC_CXACC_PUBLIC;
                continue;
            }
            if (cx_match_kw(p, WASMICC_CPPKW_PROTECTED)) {
                cx_expect_punct(p, WASMICC_CPPPUNCT_COLON, "expected ':'", "insert ':'");
                access = WASMICC_CXACC_PROTECTED;
                continue;
            }
            if (cx_match_kw(p, WASMICC_CPPKW_PRIVATE)) {
                cx_expect_punct(p, WASMICC_CPPPUNCT_COLON, "expected ':'", "insert ':'");
                access = WASMICC_CXACC_PRIVATE;
                continue;
            }
            if (cx_at_kw(p, WASMICC_CPPKW_TEMPLATE)) {
                cx_parse_template_in_class(p, ty, access);
                continue;
            }
            if (cx_match_kw(p, WASMICC_CPPKW_FRIEND)) {
                parse_friend(p, ty);
                continue;
            }
            if (cx_at_kw(p, WASMICC_CPPKW_STATIC_ASSERT)) {
                parse_static_assert(p);
                continue;
            }
            if (cx_match_kw(p, WASMICC_CPPKW_USING)) {
                if (cx_peek(p)->kind == WASMICC_TOK_IDENT && cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                    cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_ASSIGN) {
                    const char *aname = cx_advance(p)->text;
                    wasmicc_span asp = cx_peek_n(p, -1)->span;
                    const wasmicc_cx_type *aty;
                    wasmicc_cx_sym *asym;
                    wasmicc_cx_member *cm;
                    cx_advance(p); /* '=' */
                    aty = cx_parse_typename(p);
                    asym = cx_insert_sym(p, aname, aty, WASMICC_CXSYM_TYPEDEF, asp);
                    cm = cx_add_class_member(p, ty->cls);
                    if (cm != NULL) {
                        cm->kind = WASMICC_CXMEM_TYPEDEF;
                        cm->access = access;
                        cm->name = aname;
                        cm->type = aty;
                        cm->sym = asym;
                    }
                    cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                } else {
                    takes_ctors |= parse_class_using(p, ty, access);
                }
                continue;
            }

            /* Destructor: ~Tag() */
            if (dtor_at(p) != 0u) {
                wasmicc_span dsp = cx_peek(p)->span;
                wasmicc_cx_type *this_pt;
                const wasmicc_cx_type *c_fty, *u_fty;
                wasmicc_cx_sym *dsym;
                wasmicc_cx_member *cm;
                int dtor_virt = cx_read_dtor_start(p, ty, dtor_at(p));
                int dtor_ov = 0, dtor_fin = 0;
                cx_read_no_params(p, "a destructor has no parameters");
                if (cx_at_kw(p, WASMICC_CPPKW_CONST) || cx_at_kw(p, WASMICC_CPPKW_VOLATILE)) {
                    const wasmicc_tok *q = cx_advance(p);
                    cx_error_with(p, q->span, "a destructor cannot be %1", "remove '%1'", q->text, NULL, NULL);
                }
                if (cx_match_kw(p, WASMICC_CPPKW_NOEXCEPT)) {
                    if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) skip_balanced_any_parens(p, WASMICC_CPPPUNCT_LPAREN, WASMICC_CPPPUNCT_RPAREN);
                }
                while (tok_is_ident_str(cx_peek(p), "override") || tok_is_ident_str(cx_peek(p), "final")) {
                    if (tok_is_ident_str(cx_peek(p), "override")) dtor_ov = 1;
                    else dtor_fin = 1;
                    cx_advance(p);
                }
                this_pt = wasmicc_cx_type_ptr(p->arena, ty);
                u_fty = wasmicc_cx_type_func(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), NULL, 0u, 0);
                c_fty = wasmicc_cx_type_func(
                    p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), (const wasmicc_cx_type **)&this_pt, 1u, 0);
                dsym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
                dsym->name = short_tag != NULL ? short_tag : "~";
                dsym->mangled_name = wasmicc_cx_mangle_method(
                    p->arena, ty->cls->ns_parts, ty->cls->ns_count, 0, 2, dsym->name, NULL);
                dsym->type = c_fty;
                dsym->kind = WASMICC_CXSYM_FUNC;
                dsym->span = dsp;
                dsym->is_inline = 1;
                dsym->is_virtual = dtor_virt;
                ty->cls->dtor_sym = dsym;
                ty->cls->has_user_dtor = 1;
                cm = cx_add_class_member(p, ty->cls);
                cm->kind = WASMICC_CXMEM_DTOR;
                cm->access = access;
                cm->name = dsym->name;
                cm->type = u_fty;
                cm->sym = dsym;
                cm->is_virtual = dtor_virt;
                cm->is_override = dtor_ov;
                cm->is_final = dtor_fin;
                if (cx_match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
                    if (cx_match_kw(p, WASMICC_CPPKW_DEFAULT)) cm->is_defaulted = 1;
                    else if (cx_match_kw(p, WASMICC_CPPKW_DELETE)) { cm->is_deleted = 1; ty->cls->dtor_sym = NULL; }
                    else if (is_pure_zero_tok(cx_peek(p))) { cx_advance(p); cm->is_pure_virtual = 1; }
                    cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                } else if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                    cx_skip_braced_range(p, &cm->body_start, &cm->body_end);
                } else {
                    cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                }
                continue;
            }

            /* Conversion operator: [explicit|constexpr|virtual|inline] operator Type() [const] [&|&&] */
            if (at_conversion_fn(p)) {
                int saw_exp = 0, saw_ce = 0, saw_virt = 0;
                wasmicc_span osp;
                const wasmicc_cx_type *target_ty;
                while (!cx_at_kw(p, WASMICC_CPPKW_OPERATOR)) {
                    if (cx_at_kw(p, WASMICC_CPPKW_EXPLICIT)) saw_exp = 1;
                    else if (cx_at_kw(p, WASMICC_CPPKW_CONSTEXPR)) saw_ce = 1;
                    else if (cx_at_kw(p, WASMICC_CPPKW_VIRTUAL)) saw_virt = 1;
                    else if (cx_at_kw(p, WASMICC_CPPKW_STATIC)) {
                        cx_error_always(p, cx_peek(p)->span, "a conversion function cannot be static", "remove 'static'");
                    }
                    cx_advance(p);
                }
                osp = cx_advance(p)->span; /* 'operator' */
                target_ty = cx_parse_conversion_type(p);
                int is_const_m = 0, rq = 0;
                const wasmicc_cx_type *rt, *this_pt, *u_fty, *c_fty;
                wasmicc_cx_sym *msym;
                wasmicc_cx_member *cm;
                cx_read_no_params(p, "a conversion function has no parameters");
                is_const_m = cx_match_kw(p, WASMICC_CPPKW_CONST);
                if (cx_match_punct(p, WASMICC_CPPPUNCT_AMP)) rq = 1;
                else if (cx_match_punct(p, WASMICC_CPPPUNCT_ANDAND)) rq = 2;
                if (cx_match_kw(p, WASMICC_CPPKW_NOEXCEPT)) {
                    if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
                        skip_balanced_any_parens(p, WASMICC_CPPPUNCT_LPAREN, WASMICC_CPPPUNCT_RPAREN);
                    }
                }
                rt = is_const_m ? wasmicc_cx_type_qual(p->arena, ty, 1, 0) : ty;
                this_pt = wasmicc_cx_type_ptr(p->arena, rt);
                u_fty = wasmicc_cx_type_func(p->arena, target_ty, NULL, 0u, 0);
                c_fty = wasmicc_cx_type_func(p->arena, target_ty, &this_pt, 1u, 0);
                msym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
                msym->name = "operator$conv";
                msym->mangled_name = wasmicc_cx_mangle_method(
                    p->arena, ty->cls->ns_parts, ty->cls->ns_count,
                    is_const_m | (rq << 1), 0, "operator$conv", u_fty);
                msym->type = c_fty;
                msym->kind = WASMICC_CXSYM_FUNC;
                msym->span = osp;
                msym->is_inline = 1;
                msym->is_member_func = 1;
                msym->is_const_method = is_const_m;
                msym->ref_qual = rq;
                msym->is_explicit = saw_exp;
                msym->is_constexpr = saw_ce;
                msym->is_virtual = saw_virt;
                msym->vslot = -1;
                msym->is_conversion = 1;
                cm = cx_add_class_member(p, ty->cls);
                cm->kind = WASMICC_CXMEM_METHOD;
                cm->access = access;
                cm->name = "operator$conv";
                cm->type = u_fty;
                cm->sym = msym;
                cm->is_const_method = is_const_m;
                cm->ref_qual = rq;
                cm->is_explicit = saw_exp;
                cm->is_virtual = saw_virt;
                cm->is_conversion = 1;
                while (tok_is_ident_str(cx_peek(p), "override") || tok_is_ident_str(cx_peek(p), "final")) {
                    if (tok_is_ident_str(cx_peek(p), "override")) cm->is_override = 1;
                    else cm->is_final = 1;
                    cx_advance(p);
                }
                if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                    cx_skip_braced_range(p, &cm->body_start, &cm->body_end);
                } else {
                    if (cx_match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
                        if (cx_match_kw(p, WASMICC_CPPKW_DELETE)) { cm->is_deleted = 1; msym->is_deleted = 1; }
                        else if (is_pure_zero_tok(cx_peek(p))) { cx_advance(p); cm->is_pure_virtual = 1; }
                    }
                    cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                }
                continue;
            }

            /* Constructor: [constexpr] [explicit] Tag(params...) */
            {
                size_t ctor_off = 0u;
                int saw_exp = 0, saw_ce = 0;
                const char *misplaced = NULL;
                int is_ctor = 0;
                for (; cx_peek_n(p, ctor_off)->kind == WASMICC_TOK_KEYWORD; ++ctor_off) {
                    const int kw = cx_peek_n(p, ctor_off)->subkind;
                    if (kw == WASMICC_CPPKW_EXPLICIT) saw_exp = 1;
                    else if (kw == WASMICC_CPPKW_CONSTEXPR) saw_ce = 1;
                    else if (kw == WASMICC_CPPKW_VIRTUAL || kw == WASMICC_CPPKW_STATIC) misplaced = cx_peek_n(p, ctor_off)->text;
                    else if (kw != WASMICC_CPPKW_INLINE) break;
                }
                is_ctor = (short_tag != NULL &&
                           cx_peek_n(p, ctor_off)->kind == WASMICC_TOK_IDENT &&
                           strcmp(cx_peek_n(p, ctor_off)->text, short_tag) == 0 &&
                           cx_peek_n(p, ctor_off + 1u)->kind == WASMICC_TOK_PUNCT &&
                           cx_peek_n(p, ctor_off + 1u)->subkind == WASMICC_CPPPUNCT_LPAREN &&
                           !cx_punct_at(p, p->pos + ctor_off + 2u, WASMICC_CPPPUNCT_STAR));
                if (is_ctor) {
                    wasmicc_span csp = cx_peek(p)->span;
                    cx_declarator ctor_decl;
                    const wasmicc_cx_type *this_pt = wasmicc_cx_type_ptr(p->arena, ty);
                    const wasmicc_cx_type **c_ptys;
                    const wasmicc_cx_type *u_fty, *c_fty;
                    wasmicc_cx_sym *csym;
                    wasmicc_cx_member *cm;
                    size_t k, c_start;
                    for (k = 0u; k < ctor_off; ++k) cx_advance(p);
                    c_start = p->pos;
                    cx_parse_declarator(p, wasmicc_cx_type_prim(WASMICC_CX_VOID), 0, &ctor_decl);
                    u_fty = ctor_decl.type;
                    if (misplaced != NULL) {
                        cx_error_with(p, csp, "a constructor cannot be %1", "remove '%1'", misplaced, NULL, NULL);
                    } else if (cx_at_kw(p, WASMICC_CPPKW_CONST)) {
                        cx_error_always(p, cx_peek(p)->span, "a constructor cannot be const", "remove 'const'");
                        cx_advance(p);
                    }
                    check_default_args(p, ctor_decl.default_args, &ctor_decl);
                    if (u_fty->param_count > 0u && wasmicc_cx_type_equal_unqual(u_fty->params[0], ty) &&
                        (u_fty->param_count == 1u || (ctor_decl.default_args != NULL && ctor_decl.default_args[1] != NULL))) {
                        const wasmicc_cx_type **pts = (const wasmicc_cx_type **)wasmicc_arena_alloc(
                            p->arena, u_fty->param_count * sizeof(const wasmicc_cx_type *));
                        cx_error_with(p, p->toks[c_start + 2u].span, "copying '%1' must not itself need a copy",
                                      "write 'const %1 &'", short_tag, NULL, NULL);
                        memcpy(pts, u_fty->params, u_fty->param_count * sizeof(const wasmicc_cx_type *));
                        pts[0] = wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_qual(p->arena, ty, 1, 0));
                        u_fty = wasmicc_cx_type_func(p->arena, u_fty->ret, pts, u_fty->param_count, u_fty->is_variadic);
                    }
                    if (cx_match_class_ctor_decl(ty, u_fty) != NULL) {
                        cx_error_with(p, csp, "'%1' already has a constructor with these parameters", NULL, short_tag, NULL, NULL);
                    }
                    c_ptys = (const wasmicc_cx_type **)wasmicc_arena_alloc(
                        p->arena, (u_fty->param_count + 1u) * sizeof(const wasmicc_cx_type *));
                    c_ptys[0] = this_pt;
                    for (k = 0u; k < u_fty->param_count; ++k) c_ptys[k + 1u] = u_fty->params[k];
                    c_fty = wasmicc_cx_type_func(
                        p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), c_ptys,
                        u_fty->param_count + 1u, u_fty->is_variadic);
                    csym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
                    csym->name = short_tag;
                    csym->mangled_name = wasmicc_cx_mangle_method(
                        p->arena, ty->cls->ns_parts, ty->cls->ns_count, 0, 1, short_tag, u_fty);
                    csym->type = c_fty;
                    csym->kind = WASMICC_CXSYM_FUNC;
                    csym->span = csp;
                    csym->is_inline = 1;
                    csym->is_constexpr = saw_ce;
                    csym->default_args = ctor_decl.default_args;
                    csym->default_arg_count = ctor_decl.param_count;
                    ty->cls->has_user_ctor = 1;
                    cm = cx_add_class_member(p, ty->cls);
                    cm->kind = WASMICC_CXMEM_CTOR;
                    cm->access = access;
                    cm->name = short_tag;
                    cm->type = u_fty;
                    cm->sym = csym;
                    cm->is_explicit = saw_exp;
                    cm->param_names = ctor_decl.param_names;
                    cm->param_count = ctor_decl.param_count;
                    cx_keep_fn_pack(p, cm, &ctor_decl);
                    if (u_fty->param_count == 0u && ty->cls->def_ctor_sym == NULL) {
                        ty->cls->def_ctor_sym = csym;
                    }
                    if (cx_match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
                        if (cx_match_kw(p, WASMICC_CPPKW_DEFAULT)) cm->is_defaulted = 1;
                        else if (cx_match_kw(p, WASMICC_CPPKW_DELETE)) { cm->is_deleted = 1; csym->is_deleted = 1; }
                        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                    } else {
                        cx_parse_member_body_range(p, cm);
                    }
                    if (u_fty->param_count == 1u ||
                        (u_fty->param_count > 1u && ctor_decl.default_args != NULL && ctor_decl.default_args[1] != NULL)) {
                        const wasmicc_cx_type *p0 = u_fty->params[0];
                        if (p0 != NULL && p0->kind == WASMICC_CX_RREF && p0->pointee != NULL &&
                            !p0->pointee->is_const && wasmicc_cx_type_equal_unqual(p0->pointee, ty)) {
                            ty->cls->has_user_move_ctor = 1;
                            if (!cm->is_deleted && ty->cls->move_ctor_sym == NULL) ty->cls->move_ctor_sym = csym;
                        } else if (p0 != NULL && p0->kind == WASMICC_CX_LREF &&
                                   wasmicc_cx_type_equal_unqual(p0->pointee, ty)) {
                            ty->cls->has_user_copy_ctor = 1;
                            if (!cm->is_deleted && ty->cls->copy_ctor_sym == NULL) ty->cls->copy_ctor_sym = csym;
                        }
                    }
                    continue;
                }
            }

            {
                cx_decl_specs fds;
                size_t old_tags = p->scope->tag_count, old_syms = p->scope->sym_count;
                cx_parse_decl_specs(p, &fds);
                add_nested_types(p, ty, old_tags, old_syms, access);
                if (ends_type_decl(p, &fds)) {
                    /* Nested struct/union/enum or anonymous struct/union field */
                    if (fds.type != NULL && (fds.type->kind == WASMICC_CX_STRUCT || fds.type->kind == WASMICC_CX_UNION)) {
                        if (fds.type->tag == NULL) {
                            if (fcnt == fcap) {
                                size_t nc = fcap == 0u ? 8u : fcap * 2u;
                                wasmicc_c_field *nf = (wasmicc_c_field *)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_c_field));
                                const wasmicc_cx_type **nt = (const wasmicc_cx_type **)wasmicc_arena_alloc(p->arena, nc * sizeof(const wasmicc_cx_type *));
                                if (fcnt > 0u) { memcpy(nf, c_fields, fcnt * sizeof(wasmicc_c_field)); memcpy(nt, f_cx, fcnt * sizeof(const wasmicc_cx_type *)); }
                                c_fields = nf; f_cx = nt; fcap = nc;
                            }
                            memset(&c_fields[fcnt], 0, sizeof(wasmicc_c_field));
                            c_fields[fcnt].type = fds.type->c_type;
                            c_fields[fcnt].is_anon = 1;
                            c_fields[fcnt].explicit_align = fds.explicit_align;
                            f_cx[fcnt] = fds.type;
                            fcnt++;
                            for (i = 0u; fds.type->cls != NULL && i < fds.type->cls->member_count; ++i) {
                                wasmicc_cx_member *cm;
                                if (fds.type->cls->members[i].kind != WASMICC_CXMEM_FIELD) continue;
                                cm = cx_add_class_member(p, ty->cls);
                                *cm = fds.type->cls->members[i];
                                cm->access = access;
                                cm->owner_class = ty; /* reached through the unnamed field */
                            }
                        }
                    }
                    continue;
                }
                if (fds.has_no_type && report_no_type(p, p->pos)) continue;
                for (;;) {
                    cx_declarator mdecl;
                    const wasmicc_cx_member *same;
                    cx_parse_declarator(p, fds.type, 0, &mdecl);
                    same = mdecl.name != NULL && !fds.is_typedef && (mdecl.type == NULL || mdecl.type->kind != WASMICC_CX_FUNC)
                        ? cx_find_class_member(ty, mdecl.name, -1) : NULL;
                    if (mdecl.name == NULL && !cx_at_punct(p, WASMICC_CPPPUNCT_COLON)) {
                        cx_error_at(p, cx_peek(p)->span, "expected the name of a member", NULL);
                        break;
                    }
                    if (same != NULL && same->owner_class == NULL && same->kind != WASMICC_CXMEM_TYPEDEF) {
                        cx_error_with(p, mdecl.span, "'%1' is already declared in this class", NULL, mdecl.name, NULL, NULL);
                    }
                    if (mdecl.type != NULL && mdecl.type->kind == WASMICC_CX_VOID && !fds.is_typedef) {
                        cx_error_with(p, mdecl.span, "'%1' cannot have type 'void'", NULL, mdecl.name, NULL, NULL);
                    }
                    if (fds.is_mutable && mdecl.type != NULL && (mdecl.type->is_const || wasmicc_cx_type_is_ref(mdecl.type) || fds.is_static)) {
                        cx_error_with(p, mdecl.span, mdecl.type->is_const ? "'%1' cannot be both mutable and const"
                                      : fds.is_static ? "'%1' cannot be both mutable and static" : "'%1' is a reference, so it cannot be mutable",
                                      "remove 'mutable'", mdecl.name, NULL, NULL);
                    }
                    if (!fds.is_typedef && mdecl.name != NULL) cx_check_member_specs(p, ty, &fds, &mdecl);
                    if (cx_is_alloc_name(mdecl.name)) fds.is_static = 1;
                    if (fds.is_typedef) {
                        (void)check_name_free(p, mdecl.name, WASMICC_CXSYM_TYPEDEF, mdecl.type, mdecl.span);
                        wasmicc_cx_sym *tsym = cx_insert_sym(p, mdecl.name, mdecl.type, WASMICC_CXSYM_TYPEDEF, mdecl.span);
                        wasmicc_cx_member *cm = cx_add_class_member(p, ty->cls);
                        if (cm != NULL) {
                            cm->kind = WASMICC_CXMEM_TYPEDEF;
                            cm->access = access;
                            cm->name = mdecl.name;
                            cm->type = mdecl.type;
                            cm->sym = tsym;
                        }
                    } else if (mdecl.type != NULL && mdecl.type->kind == WASMICC_CX_FUNC) {
                        int is_const_m = (mdecl.type->is_const) || cx_match_kw(p, WASMICC_CPPKW_CONST);
                        int rq = mdecl.ref_qual, is_ov = 0, is_fin = 0;
                        wasmicc_cx_sym *msym;
                        wasmicc_cx_member *cm;
                        const wasmicc_cx_type *c_fty;
                        if (cx_match_punct(p, WASMICC_CPPPUNCT_AMP)) rq = 1;
                        else if (cx_match_punct(p, WASMICC_CPPPUNCT_ANDAND)) rq = 2;
                        if (cx_match_kw(p, WASMICC_CPPKW_NOEXCEPT)) {
                            if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) skip_balanced_any_parens(p, WASMICC_CPPPUNCT_LPAREN, WASMICC_CPPPUNCT_RPAREN);
                        }
                        while (tok_is_ident_str(cx_peek(p), "override") || tok_is_ident_str(cx_peek(p), "final")) {
                            if (tok_is_ident_str(cx_peek(p), "override")) is_ov = 1;
                            else is_fin = 1;
                            cx_advance(p);
                        }
                        cx_check_operator(p, &fds, &mdecl, 1);
                        if (fds.is_static && (is_const_m || rq != 0)) {
                            cx_error_with(p, mdecl.span, "'%1' is static, so it has no object that could be const", "remove 'const'", mdecl.name, NULL, NULL);
                        }
                        if (fds.is_static) {
                            c_fty = mdecl.type;
                        } else {
                            const wasmicc_cx_type *rt = is_const_m ? wasmicc_cx_type_qual(p->arena, ty, 1, 0) : ty;
                            const wasmicc_cx_type *this_pt = wasmicc_cx_type_ptr(p->arena, rt);
                            const wasmicc_cx_type **c_ptys = (const wasmicc_cx_type **)wasmicc_arena_alloc(
                                p->arena, (mdecl.type->param_count + 1u) * sizeof(const wasmicc_cx_type *));
                            size_t k;
                            c_ptys[0] = this_pt;
                            for (k = 0u; k < mdecl.type->param_count; ++k) c_ptys[k + 1u] = mdecl.type->params[k];
                            c_fty = wasmicc_cx_type_func(
                                p->arena, mdecl.type->ret, c_ptys, mdecl.type->param_count + 1u, mdecl.type->is_variadic);
                        }
                        msym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
                        msym->name = mdecl.name;
                        msym->mangled_name = wasmicc_cx_mangle_method(
                            p->arena, ty->cls->ns_parts, ty->cls->ns_count,
                            fds.is_static ? 0 : (is_const_m | (rq << 1)), 0, mdecl.name, mdecl.type);
                        msym->type = c_fty;
                        msym->kind = WASMICC_CXSYM_FUNC;
                        msym->span = mdecl.span;
                        msym->is_inline = 1;
                        msym->is_member_func = !fds.is_static;
                        msym->is_const_method = is_const_m;
                        msym->ref_qual = rq;
                        msym->is_explicit = fds.is_explicit;
                        msym->is_constexpr = fds.is_constexpr;
                        msym->is_noreturn = fds.attrs.is_noreturn;
                        msym->is_virtual = fds.is_virtual;
                        msym->vslot = -1;
                        msym->default_args = mdecl.default_args;
                        msym->default_arg_count = mdecl.param_count;
                        check_default_args(p, mdecl.default_args, &mdecl);
                        cm = cx_match_class_method_decl(ty, mdecl.name, mdecl.type, is_const_m, rq, 0);
                        if (cm != NULL && cm->owner_class == NULL) {
                            cx_error_with(p, mdecl.span, "'%1' is already declared with these parameters", NULL, mdecl.name, NULL, NULL);
                        }
                        cm = cx_add_class_member(p, ty->cls);
                        cm->kind = WASMICC_CXMEM_METHOD;
                        cm->access = access;
                        cm->name = mdecl.name;
                        cm->type = mdecl.type;
                        cm->sym = msym;
                        cm->is_const_method = is_const_m;
                        cm->ref_qual = rq;
                        cm->is_static = fds.is_static;
                        cm->is_virtual = fds.is_virtual;
                        cm->is_override = is_ov;
                        cm->is_final = is_fin;
                        cm->is_auto_ret = (fds.is_auto && !mdecl.has_trailing_ret);
                        cm->is_decltype_auto = fds.is_decltype_auto;
                        cm->param_names = mdecl.param_names;
                        cm->param_count = mdecl.param_count;
                        cx_keep_fn_pack(p, cm, &mdecl);
                        if (cx_match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
                            if (cx_match_kw(p, WASMICC_CPPKW_DELETE)) { cm->is_deleted = 1; msym->is_deleted = 1; }
                            else if (cx_match_kw(p, WASMICC_CPPKW_DEFAULT)) cm->is_defaulted = 1;
                            else if (is_pure_zero_tok(cx_peek(p))) { cx_advance(p); cm->is_pure_virtual = 1; }
                            cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                        } else if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                            cx_skip_braced_range(p, &cm->body_start, &cm->body_end);
                        } else {
                            cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                        }
                        if (!fds.is_static && mdecl.name != NULL && strcmp(mdecl.name, "operator=") == 0 &&
                            mdecl.type->param_count == 1u) {
                            const wasmicc_cx_type *p0 = mdecl.type->params[0];
                            if (p0 != NULL && p0->kind == WASMICC_CX_RREF && p0->pointee != NULL &&
                                !p0->pointee->is_const && wasmicc_cx_type_equal_unqual(p0->pointee, ty)) {
                                ty->cls->has_user_move_assign = 1;
                                if (!cm->is_deleted && ty->cls->move_assign_sym == NULL) ty->cls->move_assign_sym = msym;
                            } else if (p0 != NULL &&
                                       ((p0->kind == WASMICC_CX_LREF && wasmicc_cx_type_equal_unqual(p0->pointee, ty)) ||
                                        wasmicc_cx_type_equal_unqual(p0, ty))) {
                                ty->cls->has_user_copy_assign = 1;
                                if (!cm->is_deleted && ty->cls->copy_assign_sym == NULL) ty->cls->copy_assign_sym = msym;
                            }
                        }
                        goto next_class_member;
                    } else if (fds.is_static) {
                        wasmicc_cx_expr **sargs = NULL;
                        size_t sacnt = 0u, init_pos = p->pos;
                        const size_t open_before = p->open_offset_count;
                        cx_init_form sform = CXINIT_DEFAULT;
                        int waits = initialiser_waits(p, &fds, mdecl.type);
                        int has_init = waits || cx_parse_init_clause(p, &sargs, &sacnt, &sform);
                        const wasmicc_cx_type *sty = cx_complete_decl_type(
                            p, &fds, mdecl.type, &sargs, &sacnt, &sform, mdecl.span);
                        wasmicc_cx_sym *ssym = (wasmicc_cx_sym *)wasmicc_arena_calloc(
                            p->arena, 1u, sizeof(wasmicc_cx_sym));
                        wasmicc_cx_member *cm;
                        ssym->name = mdecl.name;
                        ssym->mangled_name = wasmicc_cx_mangle_var(
                            p->arena, ty->cls->ns_parts, ty->cls->ns_count, mdecl.name);
                        ssym->type = sty;
                        ssym->kind = WASMICC_CXSYM_GLOBAL;
                        ssym->span = mdecl.span;
                        cx_set_align(p, ssym, &fds);
                        if (has_init && !fds.is_inline && !fds.is_constexpr && !cx_type_is_dependent(sty) &&
                            !(sty->is_const && (wasmicc_cx_type_is_int(sty) || sty->kind == WASMICC_CX_ENUM))) {
                            cx_error_with(p, mdecl.span, "'%1' can only have its value here when it is inline", "write 'inline static'",
                                          mdecl.name, NULL, NULL);
                        }
                        ssym->is_inline = fds.is_inline || fds.is_constexpr || has_init;
                        ssym->is_constexpr = fds.is_constexpr;
                        if (waits || p->open_offset_count != open_before) keep_initialiser(p, ty, ssym, init_pos);
                        else if (ssym->is_inline) cx_define_global(p, ssym, sargs, sacnt, sform, mdecl.span);
                        cm = cx_add_class_member(p, ty->cls);
                        cm->kind = WASMICC_CXMEM_STATIC_VAR;
                        cm->access = access;
                        cm->name = mdecl.name;
                        cm->type = sty;
                        cm->sym = ssym;
                        cm->is_static = 1;
                    } else {
                        int is_bf = 0;
                        uint8_t bw = 0u;
                        wasmicc_cx_expr *dinit = NULL;
                        wasmicc_cx_member *cm;
                        cx_attrs fattrs = fds.attrs;
                        const uint32_t shared_align = fds.explicit_align;
                        if (cx_match_punct(p, WASMICC_CPPPUNCT_COLON)) {
                            int64_t bval = 0;
                            wasmicc_cx_expr *be = cx_parse_cond(p);
                            if (!cx_eval_const(p, be, &bval)) {
                                cx_error_constant(p, be, be->span, "the width of a bit-field must be a constant");
                            } else if (bval < 0 || (bval == 0 && mdecl.name != NULL)) {
                                cx_error_always(p, be->span, "the width of a bit-field must be more than 0", NULL);
                                bval = 1;
                            }
                            if (!wasmicc_cx_type_is_int(mdecl.type) && mdecl.type->kind != WASMICC_CX_ENUM && !cx_type_is_dependent(mdecl.type)) {
                                cx_error_types(p, mdecl.span, "a bit-field must be an integer or enum, not '%1'", NULL, mdecl.type, NULL);
                            }
                            is_bf = 1;
                            bw = (uint8_t)bval;
                        }
                        parse_attributes(p, &fattrs);
                        if (is_bf) {
                            /* no default value */
                        } else if (cx_match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
                            dinit = parse_member_default(p);
                        } else if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                            dinit = parse_member_default(p);
                        }
                        for (i = 0u; dinit != NULL && ty->kind == WASMICC_CX_UNION && i < ty->cls->member_count; ++i) {
                            if (ty->cls->members[i].default_init == NULL) continue;
                            cx_error_with(p, mdecl.span, "only one member of a union can have a default value, and '%1' has one", NULL,
                                          ty->cls->members[i].name, NULL, NULL);
                        }
                        if (!cx_require_class(p, mdecl.type, mdecl.span)) mdecl.type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                        if (fcnt == fcap) {
                            size_t nc = fcap == 0u ? 8u : fcap * 2u;
                            wasmicc_c_field *nf = (wasmicc_c_field *)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_c_field));
                            const wasmicc_cx_type **nt = (const wasmicc_cx_type **)wasmicc_arena_alloc(p->arena, nc * sizeof(const wasmicc_cx_type *));
                            if (fcnt > 0u) { memcpy(nf, c_fields, fcnt * sizeof(wasmicc_c_field)); memcpy(nt, f_cx, fcnt * sizeof(const wasmicc_cx_type *)); }
                            c_fields = nf; f_cx = nt; fcap = nc;
                        }
                        memset(&c_fields[fcnt], 0, sizeof(wasmicc_c_field));
                        c_fields[fcnt].name = mdecl.name;
                        c_fields[fcnt].type = mdecl.type != NULL ? mdecl.type->c_type : wasmicc_c_type_prim(WASMICC_CTYPE_INT);
                        take_align(&fds, &fattrs, mdecl.type);
                        c_fields[fcnt].explicit_align = fds.explicit_align;
                        fds.explicit_align = shared_align;
                        if (fattrs.is_packed) c_fields[fcnt].max_align = 1u;
                        c_fields[fcnt].is_bitfield = is_bf;
                        c_fields[fcnt].bit_width = bw;
                        f_cx[fcnt] = mdecl.type;
                        fcnt++;
                        cm = cx_add_class_member(p, ty->cls);
                        cm->kind = WASMICC_CXMEM_FIELD;
                        cm->access = access;
                        cm->name = mdecl.name;
                        cm->type = mdecl.type;
                        cm->is_mutable = fds.is_mutable;
                        cm->default_init = dinit;
                    }
                    if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
                }
                cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after member", "insert ';'");
            }
next_class_member:
            if (p->pos == loop_start && !p->panic && !cx_at_eof(p)) cx_advance(p);
        }
        p->is_quiet = saved_quiet;
        p->holds_access = saved_holds;
        cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACE, "expected '}' to close the class", "insert '}'");
        parse_attributes(p, &attrs);
        if (attrs.is_packed) pack = 1u;
        cx_drop_hidden_members(ty->cls);
        {
            int base_has_vt = (base_ty != NULL && base_ty->cls != NULL && base_ty->cls->has_vtable);
            int any_virt = base_has_vt;
            int need_vptr;
            size_t prefix, tot_cnt;
            wasmicc_c_field *all_fields;
            const wasmicc_cx_type **all_cx;
            if (!any_virt) {
                for (i = 0u; i < ty->cls->member_count; ++i) {
                    if (ty->cls->members[i].is_virtual) { any_virt = 1; break; }
                }
            }
            need_vptr = (any_virt && !base_has_vt);
            prefix = (size_t)(need_vptr ? 1 : 0) + (size_t)(base_ty != NULL ? 1 : 0);
            tot_cnt = prefix + fcnt;
            if (tot_cnt > 0u) {
                size_t wi = 0u;
                all_fields = (wasmicc_c_field *)wasmicc_arena_alloc(p->arena, tot_cnt * sizeof(wasmicc_c_field));
                all_cx = (const wasmicc_cx_type **)wasmicc_arena_alloc(p->arena, tot_cnt * sizeof(const wasmicc_cx_type *));
                if (need_vptr) {
                    const wasmicc_cx_type *vp = wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID));
                    const wasmicc_cx_type *vpp = wasmicc_cx_type_ptr(p->arena, vp);
                    memset(&all_fields[wi], 0, sizeof(wasmicc_c_field));
                    all_fields[wi].name = "__vptr";
                    all_fields[wi].type = vpp->c_type;
                    all_cx[wi] = vpp;
                    wi++;
                }
                if (base_ty != NULL) {
                    memset(&all_fields[wi], 0, sizeof(wasmicc_c_field));
                    all_fields[wi].name = "__base";
                    all_fields[wi].type = base_ty->c_type;
                    all_cx[wi] = base_ty;
                    wi++;
                }
                if (fcnt > 0u) {
                    memcpy(all_fields + wi, c_fields, fcnt * sizeof(wasmicc_c_field));
                    memcpy(all_cx + wi, f_cx, fcnt * sizeof(const wasmicc_cx_type *));
                }
            } else {
                all_fields = NULL;
                all_cx = NULL;
            }
            for (i = 0u; i < tot_cnt; ++i) {
                if (wasmicc_c_field_limit(&all_fields[i], pack)) continue;
                cx_error_always(p, sp, "bit-fields in a packed class are not supported", NULL);
                break;
            }
            if (ty->kind != WASMICC_CX_UNION && !wasmicc_c_fields_fit(all_fields, tot_cnt)) {
                cx_error_types(p, sp, "'%1' is too large", NULL, ty, NULL);
            }
            cx_layout_class(p, ty, all_fields, all_cx, tot_cnt);
            check_align(p, align, ty, sp);
            wasmicc_cx_type_raise_align(ty, align > attrs.align ? align : attrs.align);
            if (base_ty != NULL && ty->c_type != NULL) {
                const wasmicc_c_field *bf = wasmicc_c_type_find_field(ty->c_type, "__base");
                if (bf != NULL) ty->cls->base_offset = bf->offset;
            }
            cx_ensure_implicit_dtor(p, ty, sp);
            cx_build_class_vtable(p, ty, any_virt, sp);
            cx_ensure_implicit_ctor(p, ty, sp);
            cx_ensure_implicit_special_members(p, ty, sp);
            if (takes_ctors && ty->cls->base_class != NULL) cx_inherit_ctors(p, ty, sp);
            cx_populate_implicit_dtor_body(p, ty, sp);
            ty->cls->is_finished = 1;
            settle_offsets(p, ty);
            if (!wait_for_outer_class(p, ty)) finish_class_bodies(p, ty);
        }
        cx_pop_scope(p);
        p->cur_class = saved_cls;
    }
    cx_restore_place(p, &place);
    return ty;
}

/* Gives a new class its description, with the names around it. */
void cx_init_class_info(cx_parser *p, wasmicc_cx_type *ty, int is_class)
{
    wasmicc_cx_class_info *ci = (wasmicc_cx_class_info *)wasmicc_arena_calloc(
        p->arena, 1u, sizeof(wasmicc_cx_class_info));
    const char *const *outer;
    size_t ocnt = 0u, k;
    ci->is_class = is_class;
    if (p->cur_class != NULL && p->cur_class->cls != NULL) {
        outer = p->cur_class->cls->ns_parts;
        ocnt = p->cur_class->cls->ns_count;
    } else {
        outer = cx_collect_ns_parts(p, p->cur_ns, &ocnt);
    }
    ci->ns_parts = (const char **)wasmicc_arena_alloc(p->arena, (ocnt + 2u) * sizeof(const char *));
    for (k = 0u; k < ocnt; ++k) ci->ns_parts[k] = outer[k];
    if (p->cur_func_name != NULL && p->cur_class == NULL) {
        ci->ns_parts[ocnt++] = cx_fmt_temp_name(p, cx_join(p, p->cur_func_name, ".", ""), p->temp_counter++);
    }
    ci->ns_count = ocnt + 1u;
    ci->ns_parts[ocnt] = ty->mangled_tag != NULL ? ty->mangled_tag : (ty->tag != NULL ? ty->tag : "_anon");
    ty->cls = ci;
    if (ocnt > 0u) {
        ty->ns_parts = ci->ns_parts;
        ty->ns_count = ocnt;
    }
}

/* Says whether a conversion function such as "explicit operator bool()" starts here. */
static int at_conversion_fn(const cx_parser *p)
{
    size_t k = 0u;
    for (;; ++k) {
        const wasmicc_tok *t = cx_peek_n(p, (int)k);
        if (t->kind != WASMICC_TOK_KEYWORD) return 0;
        if (t->subkind == WASMICC_CPPKW_OPERATOR) return 1;
        if (t->subkind != WASMICC_CPPKW_EXPLICIT && t->subkind != WASMICC_CPPKW_CONSTEXPR &&
            t->subkind != WASMICC_CPPKW_VIRTUAL && t->subkind != WASMICC_CPPKW_INLINE &&
            t->subkind != WASMICC_CPPKW_STATIC) {
            return 0;
        }
    }
}

static const wasmicc_cx_type *parse_record_spec(cx_parser *p, int is_union, int is_class)
{
    return cx_parse_record_spec_into(p, is_union, is_class, NULL);
}

/* Says whether sym only makes the name of a class or enum usable; another name may hide it. */
static int is_class_name(const wasmicc_cx_sym *sym)
{
    return sym->kind == WASMICC_CXSYM_TYPEDEF && sym->type != NULL && sym->type->tag != NULL &&
           (cx_type_is_record(sym->type) || sym->type->kind == WASMICC_CX_ENUM) && strcmp(sym->type->tag, sym->name) == 0;
}

/* Reports a name that this scope has already for something else; ty is the type a typedef names. 0 after an error. */
static int check_name_free(
    cx_parser *p, const char *name, wasmicc_cx_sym_kind kind, const wasmicc_cx_type *ty, wasmicc_span sp)
{
    const cx_scope *s = p->scope;
    const cx_template_def *td;
    size_t i;
    if (name == NULL) return 1;
    td = cx_lookup_template_in(s, name);
    if (td != NULL && (td->kind != CXTMPL_FUNC || kind != WASMICC_CXSYM_FUNC)) {
        cx_error_with(p, sp, "'%1' is already declared here", NULL, name, NULL, NULL);
        return 0;
    }
    for (i = 0u; i < s->sym_count; ++i) {
        const wasmicc_cx_sym *o = s->syms[i];
        const int is_fn = o->kind == WASMICC_CXSYM_FUNC || (o->type != NULL && o->type->kind == WASMICC_CX_FUNC);
        if (o->name == NULL || strcmp(o->name, name) != 0 || cx_type_is_dependent(o->type)) continue;
        if (kind == WASMICC_CXSYM_FUNC && is_fn && o->kind != WASMICC_CXSYM_TYPEDEF) continue;
        if (is_class_name(o) && (kind != WASMICC_CXSYM_TYPEDEF || !wasmicc_cx_type_equal_unqual(ty, o->type))) {
            if (kind != WASMICC_CXSYM_TYPEDEF || cx_type_is_dependent(ty)) continue;
            cx_error_with(p, sp, "'%1' is already declared here", NULL, name, NULL, NULL);
            return 0;
        }
        if (kind == WASMICC_CXSYM_TYPEDEF && o->kind == WASMICC_CXSYM_TYPEDEF) {
            if (cx_type_is_dependent(ty) || (ty->is_const == o->type->is_const && wasmicc_cx_type_equal_unqual(ty, o->type))) continue;
            cx_error_with(p, sp, "'%1' is already a name for '%2'", NULL, name, cx_type_text(p, o->type), NULL);
            return 0;
        }
        cx_error_with(p, sp, "'%1' is already declared here", NULL, name, NULL, NULL);
        return 0;
    }
    return 1;
}

/* Gives an enum without a written type the one that holds its values; like Clang, unsigned if none is negative. */
static void settle_enum_type(wasmicc_cx_type *ty, uint64_t most, int has_negative, int is_wide)
{
    wasmicc_cx_type_kind own, sum;
    if (has_negative) {
        own = is_wide ? WASMICC_CX_LLONG : WASMICC_CX_INT;
        sum = own;
    } else if (most <= UINT32_MAX) {
        own = WASMICC_CX_UINT;
        sum = most <= INT32_MAX ? WASMICC_CX_INT : own;
    } else {
        own = WASMICC_CX_ULLONG;
        sum = most <= INT64_MAX ? WASMICC_CX_LLONG : own;
    }
    ty->enum_underlying = wasmicc_cx_type_prim(own);
    ty->enum_promoted = wasmicc_cx_type_prim(sum);
    ty->c_type = ty->enum_underlying->c_type;
}

static const wasmicc_cx_type *parse_enum_spec(cx_parser *p)
{
    wasmicc_span sp = cx_peek(p)->span;
    int is_scoped = 0, is_declaration = 0;
    const char *tag = NULL;
    wasmicc_cx_type *ty = NULL;
    const wasmicc_cx_type *underlying = wasmicc_cx_type_prim(WASMICC_CX_INT);
    cx_place place;
    size_t qual_end;

    cx_save_place(p, &place);

    if (cx_match_kw(p, WASMICC_CPPKW_CLASS) || cx_match_kw(p, WASMICC_CPPKW_STRUCT)) {
        is_scoped = 1;
    }
    if (cx_at_outside_name(p, &qual_end)) {
        cx_namespace *qual_ns = NULL;
        wasmicc_cx_type *qual_rec = NULL;
        (void)cx_enter_qualifier(p, qual_end, &qual_ns, &qual_rec);
    }
    if (cx_peek(p)->kind == WASMICC_TOK_IDENT) {
        tag = cx_advance(p)->text;
    }
    if (cx_match_punct(p, WASMICC_CPPPUNCT_COLON)) {
        underlying = cx_parse_typename(p);
        is_declaration = 1;
    }
    if (tag != NULL) {
        ty = lookup_head_tag(p, tag, is_declaration || cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE) ||
                                     cx_at_punct(p, WASMICC_CPPPUNCT_SEMI));
    }
    if (ty == NULL && tag != NULL && !is_scoped && !is_declaration && !cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        if (cx_at_punct(p, WASMICC_CPPPUNCT_SEMI)) {
            cx_error_with(p, sp, "an enum declared before its values needs a type", "write 'enum %1 : int'", tag, NULL, NULL);
        } else {
            cx_error_with(p, sp, "there is no enum '%1'", NULL, tag, NULL, NULL);
        }
    }
    if (ty != NULL && ty->kind == WASMICC_CX_ENUM && ty->enum_count > 0u && cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        cx_error_with(p, sp, "'%1' is already defined", NULL, tag, NULL, NULL);
    }
    if (ty == NULL || ty->kind != WASMICC_CX_ENUM) {
        size_t ns_c = 0u;
        const char **ns_p = cx_collect_ns_parts(p, p->cur_ns, &ns_c);
        ty = wasmicc_cx_type_enum(p->arena, tag, underlying, is_scoped);
        ty->is_fixed_enum = is_scoped || is_declaration;
        if (ns_c > 0u) {
            ty->ns_parts = ns_p;
            ty->ns_count = ns_c;
        }
        if (tag != NULL) cx_insert_tag(p, tag, ty, sp);
    }
    if (cx_match_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        int64_t next_val = 0;
        const char **enames = NULL;
        int64_t *evals = NULL;
        wasmicc_cx_sym **esyms = NULL;
        size_t ecnt = 0u, ecap = 0u, i;
        /* Inside the braces the names are plain numbers: of the written type, else of that of their value. */
        const wasmicc_cx_type *inner = underlying;
        uint64_t most = 0u;
        int has_negative = 0, is_wide = 0;
        if (is_scoped) cx_push_scope(p);
        while (!cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_RBRACE)) {
            const wasmicc_tok *et;
            wasmicc_cx_sym *esym;
            if (cx_peek(p)->kind != WASMICC_TOK_IDENT) {
                cx_error_at(p, cx_peek(p)->span, "expected the name of an enumerator", NULL);
                break;
            }
            et = cx_advance(p);
            (void)check_name_free(p, et->text, WASMICC_CXSYM_ENUM_CONST, ty, et->span);
            if (cx_match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
                wasmicc_cx_expr *ve = cx_parse_cond(p);
                if (!cx_eval_const(p, ve, &next_val)) cx_error_constant(p, ve, ve->span, "the value of an enumerator must be an integer constant");
                if (!ty->is_fixed_enum && ve->type != NULL && (wasmicc_cx_type_is_int(ve->type) || ve->type->kind == WASMICC_CX_ENUM)) {
                    inner = wasmicc_cx_type_promote(wasmicc_cx_type_unqual(p->arena, ve->type));
                }
            } else if (!ty->is_fixed_enum && inner->c_type->size == 4u &&
                       next_val > (wasmicc_cx_type_is_signed(inner) ? INT32_MAX : (int64_t)UINT32_MAX)) {
                inner = wasmicc_cx_type_prim(WASMICC_CX_LLONG);
            }
            if (next_val < 0 && wasmicc_cx_type_is_signed(inner)) {
                has_negative = 1;
                if (next_val < INT32_MIN) is_wide = 1;
            } else {
                if ((uint64_t)next_val > most) most = (uint64_t)next_val;
                if ((uint64_t)next_val > INT32_MAX) is_wide = 1;
            }
            esym = cx_insert_sym(p, et->text, inner, WASMICC_CXSYM_ENUM_CONST, et->span);
            if (esym != NULL) {
                esym->enum_val = next_val;
                esym->has_const_int = 1;
                esym->const_int_val = next_val;
            }
            if (ecnt == ecap) {
                size_t nc = ecap == 0u ? 8u : ecap * 2u;
                const char **nn = (const char **)wasmicc_arena_alloc(p->arena, nc * sizeof(const char *));
                int64_t *nv = (int64_t *)wasmicc_arena_alloc(p->arena, nc * sizeof(int64_t));
                wasmicc_cx_sym **ns = (wasmicc_cx_sym **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_sym *));
                if (ecnt > 0u) {
                    memcpy(nn, enames, ecnt * sizeof(const char *));
                    memcpy(nv, evals, ecnt * sizeof(int64_t));
                    memcpy(ns, esyms, ecnt * sizeof(wasmicc_cx_sym *));
                }
                enames = nn; evals = nv; esyms = ns; ecap = nc;
            }
            enames[ecnt] = et->text;
            evals[ecnt] = next_val;
            esyms[ecnt] = esym;
            ecnt++;
            next_val++;
            if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
        }
        if (!ty->is_fixed_enum) settle_enum_type(ty, most, has_negative, is_wide);
        for (i = 0u; i < ecnt; ++i) if (esyms[i] != NULL) esyms[i]->type = ty;
        if (is_scoped) cx_pop_scope(p);
        ty->enum_names = enames;
        ty->enum_vals = evals;
        ty->enum_count = ecnt;
        cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACE, "expected '}' to close the enum", "insert '}'");
    }
    cx_restore_place(p, &place);
    return ty;
}

/* The declared type of the variable or member that e names; NULL when e is any other expression. */
static const wasmicc_cx_type *declared_type(const wasmicc_cx_expr *e)
{
    const wasmicc_cx_expr *name = e;
    const wasmicc_cx_type *ty = NULL;
    if (e->in_parens) return NULL;
    if (e->name_type != NULL) return e->name_type;
    if (e->kind == WASMICC_CXEXPR_UNARY && e->as.unary.op == WASMICC_CUNOP_DEREF) name = e->as.unary.operand;
    if (name->kind == WASMICC_CXEXPR_IDENT && name->as.ident.sym != NULL) {
        ty = name->as.ident.sym->binding_type;
        if (ty == NULL) ty = name->as.ident.sym->type;
        else return ty;
    } else if (name->kind == WASMICC_CXEXPR_MEMBER) {
        ty = name->as.member.decl_type != NULL ? name->as.member.decl_type : name->type;
    }
    /* the name of a reference is a dereference in the tree, and *pointer is not a name */
    return name == e || (ty != NULL && wasmicc_cx_type_is_ref(ty)) ? ty : NULL;
}

/* The type decltype(e) gives. */
const wasmicc_cx_type *cx_decltype_of(cx_parser *p, const wasmicc_cx_expr *e)
{
    const wasmicc_cx_type *ty = declared_type(e);
    if (ty != NULL) return ty;
    if (e->type == NULL) return wasmicc_cx_type_prim(WASMICC_CX_INT);
    if (e->is_xvalue) return wasmicc_cx_type_rref(p->arena, e->type);
    return cx_is_lvalue_expr(e) ? wasmicc_cx_type_lref(p->arena, e->type) : e->type;
}

/* Parses "(e)" after decltype and gives its type. */
const wasmicc_cx_type *cx_parse_decltype(cx_parser *p)
{
    const wasmicc_cx_type *ty;
    const wasmicc_cx_expr *e;
    size_t end;
    cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '(' after 'decltype'", "insert '('");
    end = find_closing(p, p->pos, WASMICC_CPPPUNCT_LPAREN, WASMICC_CPPPUNCT_RPAREN);
    if (p->soft_mode == CXSOFT_PLACEHOLDER && cx_range_is_dependent(p, p->pos, end)) {
        p->pos = end;
        ty = wasmicc_cx_type_tparam(p->arena, -1, "decltype");
    } else {
        size_t mark = p->full_temp_count;
        int saved_args = p->in_tmpl_args;
        p->in_unevaluated++;
        p->in_tmpl_args = 0;
        e = cx_parse_expr(p);
        if (e->kind == WASMICC_CXEXPR_OVERLOAD_SET && !e->as.overload_set.is_addr_of_member &&
            e->as.overload_set.count == 1u && e->as.overload_set.syms[0]->is_member_func &&
            !e->as.overload_set.syms[0]->is_static) {
            cx_error_with(p, e->span, "'%1' is a member function, which can only be called", "write '&' and its class for a pointer to it",
                          e->as.overload_set.syms[0]->name, NULL, NULL);
        }
        ty = cx_decltype_of(p, e);
        p->in_tmpl_args = saved_args;
        p->in_unevaluated--;
        p->full_temp_count = mark;
    }
    cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')' closing 'decltype'", "insert ')'");
    return ty;
}

/* Says whether a use of an existing class such as "Box<int>" follows "struct" or "class", not a definition. */
static int names_template_class(const cx_parser *p)
{
    size_t at = p->pos, after;
    while (cx_punct_at(p, at, WASMICC_CPPPUNCT_COLONCOLON) ||
           (p->toks[at].kind == WASMICC_TOK_IDENT && cx_punct_at(p, at + 1u, WASMICC_CPPPUNCT_COLONCOLON))) {
        at++;
    }
    return p->toks[at].kind == WASMICC_TOK_IDENT && cx_punct_at(p, at + 1u, WASMICC_CPPPUNCT_LT) &&
           cx_skip_tmpl_angle_pos(p, at + 1u, &after) && !cx_punct_at(p, after, WASMICC_CPPPUNCT_COLONCOLON) &&
           !cx_punct_at(p, after, WASMICC_CPPPUNCT_LBRACE) && !cx_punct_at(p, after, WASMICC_CPPPUNCT_COLON);
}

/* Says whether a word comes next that names a whole type. */
static int at_whole_type(const cx_parser *p)
{
    const wasmicc_tok *t = cx_peek(p);
    if (t->kind != WASMICC_TOK_KEYWORD) return 0;
    switch (t->subkind) {
    case WASMICC_CPPKW_VOID:
    case WASMICC_CPPKW_BOOL:
    case WASMICC_CPPKW_CHAR:
    case WASMICC_CPPKW_WCHAR_T:
    case WASMICC_CPPKW_CHAR16_T:
    case WASMICC_CPPKW_CHAR32_T:
    case WASMICC_CPPKW_INT:
    case WASMICC_CPPKW_FLOAT:
    case WASMICC_CPPKW_DOUBLE:
    case WASMICC_CPPKW_STRUCT:
    case WASMICC_CPPKW_CLASS:
    case WASMICC_CPPKW_UNION:
    case WASMICC_CPPKW_ENUM:
        return 1;
    default:
        return 0;
    }
}

/* Says whether the '}' of a class or enum was just read and the next line starts another declaration. */
static int lacks_semi(const cx_parser *p)
{
    const wasmicc_tok *t = cx_peek(p), *next = cx_peek_n(p, 1u);
    if (p->pending_gt || p->pos == 0u || !cx_punct_at(p, p->pos - 1u, WASMICC_CPPPUNCT_RBRACE)) return 0;
    if (t->kind == WASMICC_TOK_EOF || cx_at_punct(p, WASMICC_CPPPUNCT_RBRACE)) return 1;
    if ((t->flags & WASMICC_TOK_BOL) == 0u) return 0;
    if (t->kind == WASMICC_TOK_KEYWORD) return t->subkind != WASMICC_CPPKW_CONST && t->subkind != WASMICC_CPPKW_VOLATILE;
    return t->kind == WASMICC_TOK_IDENT &&
           (next->kind == WASMICC_TOK_IDENT || cx_punct_at(p, p->pos + 1u, WASMICC_CPPPUNCT_COLONCOLON) ||
            cx_punct_at(p, p->pos + 1u, WASMICC_CPPPUNCT_LT));
}

/* Says whether a declaration ends after its specifiers; reports the ';' that a class or enum lacks. */
static int ends_type_decl(cx_parser *p, const cx_decl_specs *ds)
{
    if (cx_match_punct(p, WASMICC_CPPPUNCT_SEMI)) return 1;
    if (!ds->lacks_semi) return 0;
    miss_punct(p, gap_span(p), 1, ds->type != NULL && cx_type_is_record(ds->type) ? "expected ';' after the class"
                                                                                  : "expected ';' after the enum", "insert ';'");
    p->panic = 0;
    return 1;
}

/* Reads "T::name" after "typename" and reports that T, whose name is sym, has no such type; 0 when it is something else. */
static int lacks_member_type(cx_parser *p, const wasmicc_cx_sym *sym)
{
    const wasmicc_tok *name = cx_peek_n(p, 2u);
    if (sym == NULL || sym->kind != WASMICC_CXSYM_TYPEDEF || cx_type_is_dependent(sym->type) || name->kind != WASMICC_TOK_IDENT ||
        !cx_punct_at(p, p->pos + 1u, WASMICC_CPPPUNCT_COLONCOLON)) {
        return 0;
    }
    if (cx_type_is_record(sym->type)) {
        if (!cx_is_broken_type(sym->type)) {
            cx_error_with(p, name->span, "'%1' has no type named '%2'", NULL, cx_type_text(p, sym->type), name->text, NULL);
        }
    } else {
        cx_error_with(p, name->span, "'%1' is not a class, so it has no type named '%2'", NULL, cx_type_text(p, sym->type), name->text, NULL);
    }
    p->pos += 3u;
    return 1;
}

void cx_parse_decl_specs(cx_parser *p, cx_decl_specs *ds)
{
    int is_const = 0, is_vol = 0, has_typename = 0;
    int saw_void = 0, saw_bool = 0, saw_char = 0, saw_short = 0, saw_int = 0;
    int long_cnt = 0, saw_signed = 0, saw_unsigned = 0, saw_float = 0, saw_double = 0;
    const wasmicc_cx_type *base = NULL;

    memset(ds, 0, sizeof(*ds));
    for (;;) {
        parse_attributes(p, &ds->attrs);
        if (cx_at_kw(p, WASMICC_CPPKW_STATIC)) { ds->is_static = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_EXTERN)) { ds->is_extern = 1; cx_advance(p); }
        else if (cx_match_kw(p, WASMICC_CPPKW_THREAD_LOCAL)) ds->is_thread_local = 1;
        else if (cx_at_kw(p, WASMICC_CPPKW_INLINE)) { ds->is_inline = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_TYPEDEF)) { ds->is_typedef = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_CONSTEXPR)) { ds->is_constexpr = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_EXPLICIT)) { ds->is_explicit = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_VIRTUAL)) { ds->is_virtual = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_MUTABLE)) { ds->is_mutable = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_AUTO)) {
            ds->is_auto = 1;
            cx_advance(p);
        }
        else if (cx_at_kw(p, WASMICC_CPPKW_CONST)) { is_const = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_VOLATILE)) { is_vol = 1; cx_advance(p); }
        else if ((saw_int || saw_void || saw_bool || saw_char || saw_float || saw_double || base != NULL) && at_whole_type(p)) {
            break; /* a second type starts the next declaration */
        }
        else if (cx_at_kw(p, WASMICC_CPPKW_VOID)) { saw_void = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_BOOL)) { saw_bool = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_CHAR)) { saw_char = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_WCHAR_T)) { base = wasmicc_cx_type_prim(WASMICC_CX_WCHAR); cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_CHAR16_T)) { base = wasmicc_cx_type_prim(WASMICC_CX_CHAR16); cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_CHAR32_T)) { base = wasmicc_cx_type_prim(WASMICC_CX_CHAR32); cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_SHORT)) { saw_short = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_INT)) { saw_int = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_LONG)) { long_cnt++; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_SIGNED)) { saw_signed = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_UNSIGNED)) { saw_unsigned = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_FLOAT)) { saw_float = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_DOUBLE)) { saw_double = 1; cx_advance(p); }
        else if (parse_alignas(p, &ds->explicit_align)) continue;
        else if (cx_match_kw(p, WASMICC_CPPKW_STRUCT) || cx_match_kw(p, WASMICC_CPPKW_CLASS)) {
            int is_cls = (cx_peek_n(p, -1)->subkind == WASMICC_CPPKW_CLASS);
            if (names_template_class(p)) continue;
            base = parse_record_spec(p, 0, is_cls);
            if ((ds->lacks_semi = lacks_semi(p)) != 0) break;
        } else if (cx_match_kw(p, WASMICC_CPPKW_UNION)) {
            base = parse_record_spec(p, 1, 0);
            if ((ds->lacks_semi = lacks_semi(p)) != 0) break;
        } else if (cx_match_kw(p, WASMICC_CPPKW_ENUM)) {
            base = parse_enum_spec(p);
            if ((ds->lacks_semi = lacks_semi(p)) != 0) break;
        } else if (cx_match_kw(p, WASMICC_CPPKW_TYPENAME)) {
            has_typename = 1;
        } else if (cx_at_kw(p, WASMICC_CPPKW_DECLTYPE) && !cx_decltype_scope_at(p, p->pos, NULL)) {
            cx_advance(p);
            if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN) && cx_peek_n(p, 1u)->kind == WASMICC_TOK_KEYWORD &&
                cx_peek_n(p, 1u)->subkind == WASMICC_CPPKW_AUTO) {
                cx_advance(p);
                cx_advance(p);
                cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')' closing 'decltype'", "insert ')'");
                ds->is_auto = 1;
                ds->is_decltype_auto = 1;
            } else {
                base = cx_parse_decltype(p);
            }
        } else if (tok_is_ident_str(cx_peek(p), "__builtin_va_list")) {
            cx_advance(p);
            base = wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID));
        } else if (tok_is_ident_str(cx_peek(p), "__underlying_type")) {
            const wasmicc_cx_type *et;
            cx_advance(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
            et = cx_parse_typename(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            if (et != NULL && et->unqual_self != NULL) et = et->unqual_self;
            base = (et != NULL && et->kind == WASMICC_CX_ENUM && et->enum_underlying != NULL)
                ? et->enum_underlying : wasmicc_cx_type_prim(WASMICC_CX_INT);
        } else if (base == NULL && !ds->is_auto && !saw_void && !saw_bool && !saw_char && !saw_short &&
                   !saw_int && long_cnt == 0 && !saw_signed && !saw_unsigned &&
                   !saw_float && !saw_double &&
                   (cx_peek(p)->kind == WASMICC_TOK_IDENT || cx_at_kw(p, WASMICC_CPPKW_DECLTYPE) ||
                    (cx_peek(p)->kind == WASMICC_TOK_PUNCT && cx_peek(p)->subkind == WASMICC_CPPPUNCT_COLONCOLON))) {
            wasmicc_cx_sym *qsym = NULL;
            const wasmicc_cx_type *qet = NULL;
            int64_t qev = 0;
            int qiev = 0;
            size_t qend = 0u;
            int qgt = 0;
            if (cx_resolve_qualified_mut(p, p->pos, &qend, &qgt, &qsym, &qet, &qev, &qiev) &&
                qsym != NULL && qsym->kind == WASMICC_CXSYM_TYPEDEF) {
                base = qsym->type;
                p->pos = qend;
                p->pending_gt = qgt;
            } else {
                cx_template_def *ctad = NULL;
                size_t qpos = p->pos;
                cx_namespace *qcur = NULL;
                if (qpos < p->count && p->toks[qpos].kind == WASMICC_TOK_PUNCT &&
                    p->toks[qpos].subkind == WASMICC_CPPPUNCT_COLONCOLON) {
                    qcur = p->global_ns; qpos++;
                }
                while (qpos + 1u < p->count && p->toks[qpos].kind == WASMICC_TOK_IDENT &&
                       p->toks[qpos + 1u].kind == WASMICC_TOK_PUNCT &&
                       p->toks[qpos + 1u].subkind == WASMICC_CPPPUNCT_COLONCOLON) {
                    cx_namespace *nx = qcur == NULL ? cx_lookup_ns_unqual(p, p->toks[qpos].text)
                                                    : cx_find_child_ns(qcur, p->toks[qpos].text, 1, 0);
                    if (nx == NULL) { qcur = NULL; break; }
                    qcur = nx; qpos += 2u;
                }
                if (qcur != NULL && qpos < p->count && p->toks[qpos].kind == WASMICC_TOK_IDENT &&
                    !(qpos + 1u < p->count && p->toks[qpos + 1u].kind == WASMICC_TOK_PUNCT &&
                      p->toks[qpos + 1u].subkind == WASMICC_CPPPUNCT_LT)) {
                    cx_template_def *qtd = cx_lookup_template_in_scope_rec(qcur->scope, p->toks[qpos].text, 0);
                    if (qtd != NULL && qtd->kind == CXTMPL_CLASS) {
                        ctad = qtd;
                        p->pos = qpos + 1u;
                    }
                }
                if (ctad != NULL) {
                    ds->ctad_td = ctad;
                    ds->ctad_span = p->toks[p->pos - 1u].span;
                    base = wasmicc_cx_type_prim(WASMICC_CX_INT);
                } else if (cx_peek(p)->kind == WASMICC_TOK_IDENT) {
                    cx_template_def *td = cx_lookup_template(p, cx_peek(p)->text);
                    wasmicc_cx_sym *lsym = cx_lookup_sym(p, cx_peek(p)->text);
                    if (has_typename && lacks_member_type(p, lsym)) {
                        base = cx_unknown_type(p);
                    } else if (td != NULL && (td->kind == CXTMPL_CLASS || td->kind == CXTMPL_ALIAS) &&
                        cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                        cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LT) {
                        wasmicc_span tsp = cx_advance(p)->span;
                        base = cx_parse_and_instantiate_tmpl_type(p, td, tsp);
                    } else if (lsym != NULL && lsym->kind == WASMICC_CXSYM_TYPEDEF) {
                        base = lsym->type;
                        cx_check_type_name_access(p, lsym, cx_advance(p)->span);
                    } else if (td != NULL && td->kind == CXTMPL_CLASS &&
                               !(cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                                 cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LT)) {
                        ds->ctad_span = cx_advance(p)->span;
                        ds->ctad_td = td;
                        base = wasmicc_cx_type_prim(WASMICC_CX_INT);
                    } else {
                        break;
                    }
                } else {
                    break;
                }
            }
        } else {
            break;
        }
    }

    if (base == NULL) {
        if (ds->is_auto) {
            ds->auto_const = is_const;
            ds->auto_vol = is_vol;
        }
        if (saw_void) base = wasmicc_cx_type_prim(WASMICC_CX_VOID);
        else if (saw_bool) base = wasmicc_cx_type_prim(WASMICC_CX_BOOL);
        else if (saw_float) base = wasmicc_cx_type_prim(WASMICC_CX_FLOAT);
        else if (saw_double) base = wasmicc_cx_type_prim(long_cnt > 0 ? WASMICC_CX_LDOUBLE : WASMICC_CX_DOUBLE);
        else if (saw_char) {
            base = wasmicc_cx_type_prim(saw_unsigned ? WASMICC_CX_UCHAR :
                                        saw_signed ? WASMICC_CX_SCHAR : WASMICC_CX_CHAR);
        } else if (saw_short) {
            base = wasmicc_cx_type_prim(saw_unsigned ? WASMICC_CX_USHORT : WASMICC_CX_SHORT);
        } else if (long_cnt >= 2) {
            base = wasmicc_cx_type_prim(saw_unsigned ? WASMICC_CX_ULLONG : WASMICC_CX_LLONG);
        } else if (long_cnt == 1) {
            base = wasmicc_cx_type_prim(saw_unsigned ? WASMICC_CX_ULONG : WASMICC_CX_LONG);
        } else if (saw_unsigned) {
            base = wasmicc_cx_type_prim(WASMICC_CX_UINT);
        } else {
            ds->has_no_type = !saw_int && !saw_signed && !ds->is_auto;
            base = wasmicc_cx_type_prim(WASMICC_CX_INT);
        }
    }
    /* The size of an array is taken from a complete class; everything else asks for one when it needs it. */
    if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACKET) ||
        (cx_peek(p)->kind == WASMICC_TOK_IDENT && cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
         cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LBRACKET)) {
        cx_complete_class(p, base, cx_peek(p)->span);
    }
    if (is_const || is_vol) {
        base = wasmicc_cx_type_qual(p->arena, base, is_const, is_vol);
    }
    ds->type = base;
}

static double bits_to_double(uint64_t u)
{
    double d = 0.0;
    memcpy(&d, &u, sizeof(d));
    return d;
}

const char *cx_parse_operator_name(cx_parser *p)
{
    const wasmicc_tok *op = cx_advance(p);
    if (op->kind == WASMICC_TOK_PUNCT) {
        switch ((wasmicc_cpp_punct_id)op->subkind) {
        case WASMICC_CPPPUNCT_LBRACKET:
            cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACKET, "expected ']'", "insert ']'");
            return "operator[]";
        case WASMICC_CPPPUNCT_LPAREN:
            cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            return "operator()";
        case WASMICC_CPPPUNCT_ARROW:         return "operator->";
        case WASMICC_CPPPUNCT_ARROWSTAR:     return "operator->*";
        case WASMICC_CPPPUNCT_INC:           return "operator++";
        case WASMICC_CPPPUNCT_DEC:           return "operator--";
        case WASMICC_CPPPUNCT_PLUS:          return "operator+";
        case WASMICC_CPPPUNCT_MINUS:         return "operator-";
        case WASMICC_CPPPUNCT_STAR:          return "operator*";
        case WASMICC_CPPPUNCT_SLASH:         return "operator/";
        case WASMICC_CPPPUNCT_PERCENT:       return "operator%";
        case WASMICC_CPPPUNCT_CARET:         return "operator^";
        case WASMICC_CPPPUNCT_AMP:           return "operator&";
        case WASMICC_CPPPUNCT_PIPE:          return "operator|";
        case WASMICC_CPPPUNCT_TILDE:         return "operator~";
        case WASMICC_CPPPUNCT_BANG:          return "operator!";
        case WASMICC_CPPPUNCT_ASSIGN:        return "operator=";
        case WASMICC_CPPPUNCT_ADD_ASSIGN:    return "operator+=";
        case WASMICC_CPPPUNCT_SUB_ASSIGN:    return "operator-=";
        case WASMICC_CPPPUNCT_MUL_ASSIGN:    return "operator*=";
        case WASMICC_CPPPUNCT_DIV_ASSIGN:    return "operator/=";
        case WASMICC_CPPPUNCT_MOD_ASSIGN:    return "operator%=";
        case WASMICC_CPPPUNCT_XOR_ASSIGN:    return "operator^=";
        case WASMICC_CPPPUNCT_AND_ASSIGN:    return "operator&=";
        case WASMICC_CPPPUNCT_OR_ASSIGN:     return "operator|=";
        case WASMICC_CPPPUNCT_LSHIFT:        return "operator<<";
        case WASMICC_CPPPUNCT_RSHIFT:        return "operator>>";
        case WASMICC_CPPPUNCT_LSHIFT_ASSIGN: return "operator<<=";
        case WASMICC_CPPPUNCT_RSHIFT_ASSIGN: return "operator>>=";
        case WASMICC_CPPPUNCT_EQ:            return "operator==";
        case WASMICC_CPPPUNCT_NE:            return "operator!=";
        case WASMICC_CPPPUNCT_LT:            return "operator<";
        case WASMICC_CPPPUNCT_GT:            return "operator>";
        case WASMICC_CPPPUNCT_LE:            return "operator<=";
        case WASMICC_CPPPUNCT_GE:            return "operator>=";
        case WASMICC_CPPPUNCT_ANDAND:        return "operator&&";
        case WASMICC_CPPPUNCT_OROR:          return "operator||";
        case WASMICC_CPPPUNCT_COMMA:         return "operator,";
        default: break;
        }
    } else if (op->kind == WASMICC_TOK_KEYWORD) {
        if (op->subkind == WASMICC_CPPKW_NEW) {
            if (cx_match_punct(p, WASMICC_CPPPUNCT_LBRACKET)) {
                cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACKET, "expected ']'", "insert ']'");
                return "operator new[]";
            }
            return "operator new";
        }
        if (op->subkind == WASMICC_CPPKW_DELETE) {
            if (cx_match_punct(p, WASMICC_CPPPUNCT_LBRACKET)) {
                cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACKET, "expected ']'", "insert ']'");
                return "operator delete[]";
            }
            return "operator delete";
        }
    } else if (op->kind == WASMICC_TOK_STR_LIT) {
        const wasmicc_tok *t = cx_peek(p);
        if (strcmp(op->text, "\"\"") != 0) cx_error_always(p, op->span, "the string of a literal operator must be empty", NULL);
        if (t->kind != WASMICC_TOK_IDENT && t->kind != WASMICC_TOK_KEYWORD) {
            cx_error_always(p, t->span, "expected the suffix of a literal operator", NULL);
            return "operator\"\"";
        }
        return cx_literal_operator_name(p, cx_advance(p)->text);
    }
    return "operator";
}

/* Says whether the token at pos names an argument of the template being read. */
static int is_template_arg_name(const cx_parser *p, size_t pos)
{
    const cx_scope *s;
    if (p->toks[pos].kind != WASMICC_TOK_IDENT) return 0;
    for (s = p->scope; s != NULL; s = s->parent) if (cx_lookup_sym_in(s, p->toks[pos].text) != NULL) return s->is_tparams;
    return 0;
}

/* Reports parameters that no function can have; gives their number, 0 for a "(V)" where V means void. */
static size_t check_params(
    cx_parser *p, size_t start, const wasmicc_cx_type *const *types, const char *const *names,
    const wasmicc_span *spans, size_t count)
{
    size_t i, k;
    for (i = 0u; i < count; ++i) {
        const wasmicc_cx_type *t = types[i];
        if (t == NULL) continue;
        if (t->kind == WASMICC_CX_VOID) {
            if (count == 1u && names[0] == NULL && !is_template_arg_name(p, start)) return 0u;
            cx_error_always(p, spans[i], "a parameter cannot have type 'void'", NULL);
        } else if (cx_type_is_record(t) && t->cls != NULL && t->cls->is_abstract) {
            cx_error_types(p, spans[i], "'%1' is abstract, so it cannot be passed by value", "take a reference to it",
                           wasmicc_cx_type_unqual(p->arena, t), NULL);
        }
        for (k = 0u; k < i && names[i] != NULL; ++k) {
            if (names[k] == NULL || strcmp(names[k], names[i]) != 0) continue;
            cx_error_with(p, spans[i], "'%1' is already a parameter of this function", NULL, names[i], NULL, NULL);
            break;
        }
    }
    return count;
}

static void start_wraps(cx_wrap_list *list)
{
    list->items = list->few;
    list->count = 0u;
    list->cap = sizeof(list->few) / sizeof(list->few[0]);
}

/* Adds an empty part of this kind. */
static cx_decl_wrap *add_wrap(cx_parser *p, cx_wrap_list *list, int kind)
{
    cx_decl_wrap *w;
    list->items = (cx_decl_wrap *)wasmicc_arena_grow(p->arena, list->items, list->count, &list->cap, sizeof(*w), 6u);
    w = &list->items[list->count++];
    memset(w, 0, sizeof(*w));
    w->kind = kind;
    return w;
}

static void parse_decl_inner_v2(
    cx_parser *p, int allow_abstract, cx_wrap_list *wraps,
    const char **out_name, wasmicc_span *out_span, cx_declarator *out)
{
    cx_wrap_list ptrs;
    size_t k, qual_end, star;
    const int names_friend = p->names_friend;
    start_wraps(&ptrs);

    while (cx_at_punct(p, WASMICC_CPPPUNCT_STAR) || cx_at_punct(p, WASMICC_CPPPUNCT_AMP) ||
           cx_at_punct(p, WASMICC_CPPPUNCT_ANDAND) || cx_at_member_star(p, p->pos, &star)) {
        if (cx_match_punct(p, WASMICC_CPPPUNCT_AMP)) {
            (void)add_wrap(p, &ptrs, WRAP_LREF);
        } else if (cx_match_punct(p, WASMICC_CPPPUNCT_ANDAND)) {
            (void)add_wrap(p, &ptrs, WRAP_RREF);
        } else if (!cx_at_punct(p, WASMICC_CPPPUNCT_STAR)) {
            const wasmicc_cx_type *cty = cx_qualifier_class(p, star);
            int pc = 0, pv = 0;
            if (cty == NULL) cx_error_with(p, cx_peek(p)->span, "'%1' is not a class", NULL, cx_peek(p)->text, NULL, NULL);
            p->pos = star + 1u;
            p->pending_gt = 0;
            while (cx_at_kw(p, WASMICC_CPPKW_CONST) || cx_at_kw(p, WASMICC_CPPKW_VOLATILE)) {
                if (cx_match_kw(p, WASMICC_CPPKW_CONST)) pc = 1;
                if (cx_match_kw(p, WASMICC_CPPKW_VOLATILE)) pv = 1;
            }
            {
                cx_decl_wrap *w = add_wrap(p, &ptrs, WRAP_MEMPTR);
                w->owner_class = cty;
                w->is_const = pc;
                w->is_volatile = pv;
            }
        } else {
            int pc = 0, pv = 0;
            cx_advance(p); /* '*' */
            while (cx_at_kw(p, WASMICC_CPPKW_CONST) || cx_at_kw(p, WASMICC_CPPKW_VOLATILE)) {
                if (cx_match_kw(p, WASMICC_CPPKW_CONST)) pc = 1;
                if (cx_match_kw(p, WASMICC_CPPKW_VOLATILE)) pv = 1;
            }
            {
                cx_decl_wrap *w = add_wrap(p, &ptrs, WRAP_PTR);
                w->is_const = pc;
                w->is_volatile = pv;
            }
        }
    }

    p->names_friend = 0;
    if (!allow_abstract && cx_at_outside_name(p, &qual_end)) {
        (void)cx_enter_qualifier(p, qual_end, &out->qual_ns, &out->qual_rec);
    }
    if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN) &&
        (!allow_abstract ||
         (cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
          (cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_STAR ||
           cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_AMP ||
           cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_ANDAND ||
           cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LBRACKET ||
           cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LPAREN)) ||
         cx_at_member_star(p, p->pos + 1u, &star))) {
        cx_advance(p);
        parse_decl_inner_v2(p, allow_abstract, wraps, out_name, out_span, out);
        cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
    } else if (cx_match_kw(p, WASMICC_CPPKW_OPERATOR)) {
        *out_span = cx_peek_n(p, -1)->span;
        if (cx_is_type_start(p)) {
            cx_error_always(p, *out_span, "a conversion function has no return type", "remove the type in front of 'operator'");
            (void)cx_parse_conversion_type(p);
            *out_name = "operator$conv";
        } else {
            const wasmicc_tok *op = cx_peek(p);
            *out_name = cx_parse_operator_name(p);
            if (strcmp(*out_name, "operator") == 0) {
                cx_error_with(p, op->span, "'operator%1' cannot be overloaded", NULL, op->text, NULL, NULL);
            }
        }
    } else {
        if (cx_match_punct(p, WASMICC_CPPPUNCT_ELLIPSIS)) {}
        if (cx_peek(p)->kind == WASMICC_TOK_IDENT) {
            const wasmicc_tok *t = cx_advance(p);
            *out_name = t->text;
            *out_span = t->span;
        }
    }
    if (names_friend && cx_at_punct(p, WASMICC_CPPPUNCT_LT) && cx_skip_tmpl_angle_pos(p, p->pos, &qual_end)) {
        out->targs_at = p->pos;
        p->pos = qual_end;
    }

    for (;;) {
        if (cx_match_punct(p, WASMICC_CPPPUNCT_LBRACKET)) {
            int64_t len = 0;
            int len_tp = -1;
            int saved_ita = p->in_tmpl_args;
            p->in_tmpl_args = 0;
            if (!cx_at_punct(p, WASMICC_CPPPUNCT_RBRACKET) && !skip_dependent_bound(p, &len, &len_tp)) {
                const wasmicc_span bsp = cx_peek(p)->span;
                wasmicc_cx_expr *le = cx_parse_cond(p);
                if (le->kind == WASMICC_CXEXPR_IDENT && le->as.ident.sym != NULL &&
                    le->as.ident.sym->is_tparam_nontype) {
                    len_tp = le->as.ident.sym->tparam_idx;
                } else if (!cx_eval_const(p, le, &len) || len < 0) {
                    cx_error_constant(p, le, bsp, "an array size must be a constant that is not negative");
                    len = 1;
                }
            }
            p->in_tmpl_args = saved_ita;
            cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACKET, "expected ']'", "insert ']'");
            {
                cx_decl_wrap *w = add_wrap(p, wraps, WRAP_ARRAY);
                w->array_len = (uint32_t)len;
                w->array_len_tparam_idx = len_tp;
            }
        } else if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN) &&
                   (ptrs.count > 0u || wraps->count > 0u || *out_name == NULL ||
                    (cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                     (cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_RPAREN ||
                      cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_ELLIPSIS)) ||
                    (cx_is_type_start_at(p, 1u) && !first_arg_is_expression(p, p->pos + 1u)))) {
            const wasmicc_cx_type **ptys = NULL;
            const char **pnames = NULL;
            wasmicc_span *pspans = NULL;
            wasmicc_cx_expr **pdargs = NULL;
            size_t param_cnt = 0u, param_cap = 0u;
            int is_var = 0;
            int pk_idx = -1;
            const char *pk_name = NULL;
            const char *ppk_name = NULL;
            size_t ppk_start = 0u, ppk_count = 0u, params_pos;

            cx_advance(p); /* '(' */
            params_pos = p->pos;

            if (cx_at_kw(p, WASMICC_CPPKW_VOID) && cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_RPAREN) {
                cx_advance(p);
            } else {
                while (!cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_RPAREN)) {
                    cx_decl_specs pds;
                    cx_declarator pdecl;
                    const wasmicc_cx_type *pty;
                    wasmicc_cx_expr *darg = NULL;
                    size_t p_start = p->pos;
                    int scan_ell = 0, scan_pd = 0, scan_ad = 0;
                    size_t scan_p = p_start, scan_ell_pos = 0u, scan_end = p_start;
                    size_t pk_len = 0u;
                    if (cx_match_punct(p, WASMICC_CPPPUNCT_ELLIPSIS)) {
                        is_var = 1;
                        break;
                    }
                    while (scan_p < p->count && p->toks[scan_p].kind != WASMICC_TOK_EOF) {
                        const wasmicc_tok *stk = &p->toks[scan_p];
                        if (scan_pd == 0 && scan_ad == 0 && stk->kind == WASMICC_TOK_PUNCT &&
                            (stk->subkind == WASMICC_CPPPUNCT_COMMA || stk->subkind == WASMICC_CPPPUNCT_RPAREN)) {
                            break;
                        }
                        if (stk->kind == WASMICC_TOK_PUNCT) {
                            if (stk->subkind == WASMICC_CPPPUNCT_LPAREN || stk->subkind == WASMICC_CPPPUNCT_LBRACKET) scan_pd++;
                            else if ((stk->subkind == WASMICC_CPPPUNCT_RPAREN ||
                                      stk->subkind == WASMICC_CPPPUNCT_RBRACKET) && scan_pd > 0) scan_pd--;
                            else if (stk->subkind == WASMICC_CPPPUNCT_LT) scan_ad++;
                            else if (stk->subkind == WASMICC_CPPPUNCT_GT && scan_ad > 0) scan_ad--;
                            else if (stk->subkind == WASMICC_CPPPUNCT_RSHIFT && scan_ad > 0) scan_ad -= scan_ad > 1 ? 2 : 1;
                            else if (scan_pd == 0 && scan_ad == 0 && stk->subkind == WASMICC_CPPPUNCT_ELLIPSIS) {
                                scan_ell = 1;
                                scan_ell_pos = scan_p;
                            }
                        }
                        scan_p++;
                    }
                    scan_end = scan_p;
                    if (scan_ell && cx_find_pack_len_in_range(p, p_start, scan_ell_pos, &pk_len)) {
                        const int saved_cur = p->pack_elem_cursor;
                        size_t ei;
                        const char *bname = (scan_ell_pos + 1u < scan_end &&
                                             p->toks[scan_ell_pos + 1u].kind == WASMICC_TOK_IDENT)
                            ? p->toks[scan_ell_pos + 1u].text : NULL;
                        ppk_name = bname;
                        ppk_start = param_cnt;
                        ppk_count = pk_len;
                        for (ei = 0u; ei < pk_len; ++ei) {
                            const wasmicc_cx_type *e_pty;
                            p->pos = p_start;
                            p->pack_elem_cursor = (int)ei;
                            cx_parse_decl_specs(p, &pds);
                            e_pty = cx_parse_declarator(p, pds.type, 1, &pdecl);
                            p->pack_elem_cursor = saved_cur;
                            if (e_pty != NULL && e_pty->kind == WASMICC_CX_ARRAY) {
                                e_pty = wasmicc_cx_type_ptr(p->arena, e_pty->elem);
                            } else if (e_pty != NULL && e_pty->kind == WASMICC_CX_FUNC) {
                                e_pty = wasmicc_cx_type_ptr(p->arena, e_pty);
                            }
                            if (param_cnt == param_cap) {
                                size_t nc = param_cap == 0u ? 8u : param_cap * 2u;
                                const wasmicc_cx_type **nt = (const wasmicc_cx_type **)wasmicc_arena_alloc(p->arena, nc * sizeof(const wasmicc_cx_type *));
                                const char **nn = (const char **)wasmicc_arena_alloc(p->arena, nc * sizeof(const char *));
                                wasmicc_span *ns = (wasmicc_span *)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_span));
                                wasmicc_cx_expr **nd = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_expr *));
                                if (param_cnt > 0u) {
                                    memcpy(nt, ptys, param_cnt * sizeof(const wasmicc_cx_type *));
                                    memcpy(nn, pnames, param_cnt * sizeof(const char *));
                                    memcpy(ns, pspans, param_cnt * sizeof(wasmicc_span));
                                    memcpy(nd, pdargs, param_cnt * sizeof(wasmicc_cx_expr *));
                                }
                                ptys = nt; pnames = nn; pspans = ns; pdargs = nd; param_cap = nc;
                            }
                            ptys[param_cnt] = e_pty;
                            pnames[param_cnt] = cx_fmt_temp_name(p, "_pk", p->temp_counter++);
                            pspans[param_cnt] = pdecl.span;
                            pdargs[param_cnt] = NULL;
                            param_cnt++;
                        }
                        p->pos = scan_end;
                        if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
                        continue;
                    }

                    cx_parse_decl_specs(p, &pds);
                    if (pds.has_no_type && p->soft_mode == CXSOFT_NONE) {
                        pds.type = cx_unknown_type(p);
                        skip_unknown_type(p);
                    }
                    pty = cx_parse_declarator(p, pds.type, 1, &pdecl);
                    if (pds.has_no_type && pdecl.name != NULL) {
                        cx_error_with(p, pdecl.span, "'%1' needs a type", NULL, pdecl.name, NULL, NULL);
                    }
                    if (pty != NULL && pty->kind == WASMICC_CX_ARRAY) {
                        pty = wasmicc_cx_type_ptr(p->arena, pty->elem);
                    } else if (pty != NULL && pty->kind == WASMICC_CX_FUNC) {
                        pty = wasmicc_cx_type_ptr(p->arena, pty);
                    }
                    if (scan_ell && pk_idx < 0) {
                        pk_idx = (int)param_cnt;
                        pk_name = pdecl.name;
                    }
                    if (cx_match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
                        darg = parse_default_arg(p, scan_end);
                    }
                    if (param_cnt == param_cap) {
                        size_t nc = param_cap == 0u ? 8u : param_cap * 2u;
                        const wasmicc_cx_type **nt = (const wasmicc_cx_type **)wasmicc_arena_alloc(p->arena, nc * sizeof(const wasmicc_cx_type *));
                        const char **nn = (const char **)wasmicc_arena_alloc(p->arena, nc * sizeof(const char *));
                        wasmicc_span *ns = (wasmicc_span *)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_span));
                        wasmicc_cx_expr **nd = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_expr *));
                        if (param_cnt > 0u) {
                            memcpy(nt, ptys, param_cnt * sizeof(const wasmicc_cx_type *));
                            memcpy(nn, pnames, param_cnt * sizeof(const char *));
                            memcpy(ns, pspans, param_cnt * sizeof(wasmicc_span));
                            memcpy(nd, pdargs, param_cnt * sizeof(wasmicc_cx_expr *));
                        }
                        ptys = nt; pnames = nn; pspans = ns; pdargs = nd; param_cap = nc;
                    }
                    ptys[param_cnt] = pty;
                    pnames[param_cnt] = pdecl.name;
                    pspans[param_cnt] = pdecl.span;
                    pdargs[param_cnt] = darg;
                    param_cnt++;
                    if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
                }
            }
            cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            param_cnt = check_params(p, params_pos, ptys, pnames, pspans, param_cnt);
            if (cx_match_kw(p, WASMICC_CPPKW_NOEXCEPT)) {
                if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
                    skip_balanced_any_parens(p, WASMICC_CPPPUNCT_LPAREN, WASMICC_CPPPUNCT_RPAREN);
                }
            }
            {
                int fn_c = 0;
                size_t wi;
                int has_mp = 0;
                const wasmicc_cx_type *tret = NULL;
                for (wi = 0u; wi < wraps->count; ++wi) {
                    if (wraps->items[wi].kind == WRAP_MEMPTR) { has_mp = 1; break; }
                }
                if (has_mp) {
                    fn_c = cx_match_kw(p, WASMICC_CPPKW_CONST);
                    if (cx_match_punct(p, WASMICC_CPPPUNCT_ANDAND)) {}
                    else cx_match_punct(p, WASMICC_CPPPUNCT_AMP);
                } else if (cx_at_kw(p, WASMICC_CPPKW_CONST)) {
                    size_t lp = p->pos;
                    cx_advance(p);
                    if (cx_match_kw(p, WASMICC_CPPKW_NOEXCEPT) && cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
                        cx_skip_balanced_parens(p);
                    }
                    fn_c = cx_at_punct(p, WASMICC_CPPPUNCT_RPAREN); /* int (*f() const)(int) */
                    if (!fn_c) p->pos = lp;
                }
                /* Trailing return type: [const] [&|&&] [noexcept] -> Type */
                {
                    size_t lp = p->pos;
                    int lpg = p->pending_gt;
                    int maybe_tr = 0;
                    if (cx_at_punct(p, WASMICC_CPPPUNCT_ARROW)) {
                        maybe_tr = 1;
                    } else if (!has_mp && (cx_at_kw(p, WASMICC_CPPKW_CONST) || cx_at_punct(p, WASMICC_CPPPUNCT_AMP) ||
                                           cx_at_punct(p, WASMICC_CPPPUNCT_ANDAND) || cx_at_kw(p, WASMICC_CPPKW_NOEXCEPT))) {
                        while (cx_match_kw(p, WASMICC_CPPKW_CONST) || cx_match_punct(p, WASMICC_CPPPUNCT_AMP) ||
                               cx_match_punct(p, WASMICC_CPPPUNCT_ANDAND)) {}
                        if (cx_match_kw(p, WASMICC_CPPKW_NOEXCEPT) && cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
                            cx_skip_balanced_parens(p);
                        }
                        if (cx_at_punct(p, WASMICC_CPPPUNCT_ARROW)) maybe_tr = 1;
                        p->pos = lp;
                        p->pending_gt = lpg;
                    }
                    if (maybe_tr) {
                        if (!has_mp) {
                            while (cx_match_kw(p, WASMICC_CPPKW_CONST) || cx_match_punct(p, WASMICC_CPPPUNCT_AMP) ||
                                   cx_match_punct(p, WASMICC_CPPPUNCT_ANDAND)) {
                                if (cx_peek_n(p, -1)->kind == WASMICC_TOK_KEYWORD) fn_c = 1;
                                else out->ref_qual = cx_peek_n(p, -1)->subkind == WASMICC_CPPPUNCT_AMP ? 1 : 2;
                            }
                            if (cx_match_kw(p, WASMICC_CPPKW_NOEXCEPT)) {
                                if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
                                    skip_balanced_any_parens(p, WASMICC_CPPPUNCT_LPAREN, WASMICC_CPPPUNCT_RPAREN);
                                }
                            }
                        }
                        if (cx_match_punct(p, WASMICC_CPPPUNCT_ARROW)) {
                            size_t pi;
                            wasmicc_cx_sym **psyms = (wasmicc_cx_sym **)wasmicc_arena_calloc(
                                p->arena, param_cnt + 1u, sizeof(wasmicc_cx_sym *));
                            cx_push_scope(p);
                            for (pi = 0u; pi < param_cnt; ++pi) {
                                if (pnames != NULL && pnames[pi] != NULL) {
                                    psyms[pi] = cx_insert_sym(p, pnames[pi], ptys[pi], WASMICC_CXSYM_PARAM, pspans[pi]);
                                }
                            }
                            if (ppk_name != NULL) {
                                cx_scope_bind_ppack(p, p->scope, ppk_name, psyms + ppk_start, ppk_count);
                            }
                            tret = cx_parse_typename(p);
                            cx_pop_scope(p);
                        }
                    }
                }
                {
                    cx_decl_wrap *w = add_wrap(p, wraps, WRAP_FUNC);
                    w->is_const = fn_c;
                    w->params = ptys;
                    w->param_names = pnames;
                    w->param_spans = pspans;
                    w->default_args = pdargs;
                    w->trailing_ret = tret;
                    w->param_count = param_cnt;
                    w->is_variadic = is_var;
                    w->pack_param_idx = pk_idx;
                    w->pack_param_name = pk_name;
                    w->ppack_name = ppk_name;
                    w->ppack_start = ppk_start;
                    w->ppack_count = ppk_count;
                }
            }
        } else {
            break;
        }
    }

    for (k = ptrs.count; k > 0u; --k) *add_wrap(p, wraps, WRAP_PTR) = ptrs.items[k - 1u];
}

const wasmicc_cx_type *cx_parse_declarator(
    cx_parser *p, const wasmicc_cx_type *base, int allow_abstract, cx_declarator *out)
{
    cx_wrap_list wraps;
    size_t i;
    const char *name = NULL;
    wasmicc_span sp = cx_peek(p)->span;
    const wasmicc_cx_type *ty = base;
    cx_place place;

    memset(out, 0, sizeof(*out));
    out->pack_param_idx = -1;
    start_wraps(&wraps);
    cx_save_place(p, &place);
    parse_decl_inner_v2(p, allow_abstract, &wraps, &name, &sp, out);
    cx_restore_place(p, &place);
    for (i = wraps.count; i > 0u; --i) {
        const cx_decl_wrap *w = &wraps.items[i - 1u];
        if (w->kind == WRAP_PTR) {
            if (wasmicc_cx_type_is_ref(ty)) cx_error_always(p, sp, "there are no pointers to references", NULL);
            ty = wasmicc_cx_type_ptr(p->arena, ty);
            if (w->is_const || w->is_volatile) {
                ty = wasmicc_cx_type_qual(p->arena, ty, w->is_const, w->is_volatile);
            }
        } else if (w->kind == WRAP_MEMPTR) {
            ty = wasmicc_cx_type_memptr(p->arena, w->owner_class, ty);
            if (w->is_const || w->is_volatile) {
                ty = wasmicc_cx_type_qual(p->arena, ty, w->is_const, w->is_volatile);
            }
        } else if (w->kind == WRAP_LREF) {
            if (ty->kind == WASMICC_CX_VOID) cx_error_always(p, sp, "there are no references to void", NULL);
            ty = wasmicc_cx_type_lref(p->arena, ty);
        } else if (w->kind == WRAP_RREF) {
            ty = wasmicc_cx_type_rref(p->arena, ty);
        } else if (w->kind == WRAP_ARRAY) {
            if (wasmicc_cx_type_is_ref(ty)) cx_error_always(p, sp, "there are no arrays of references", "use an array of pointers");
            else if (ty->kind == WASMICC_CX_FUNC) cx_error_always(p, sp, "there are no arrays of functions", "use an array of pointers");
            ty = (w->array_len_tparam_idx >= 0)
                ? wasmicc_cx_type_array_tparam(p->arena, ty, w->array_len_tparam_idx)
                : wasmicc_cx_type_array(p->arena, ty, w->array_len);
        } else {
            const wasmicc_cx_type *ret_use = (w->trailing_ret != NULL) ? w->trailing_ret : ty;
            if (w->trailing_ret != NULL) out->has_trailing_ret = 1;
            if (ret_use->kind == WASMICC_CX_ARRAY) {
                cx_error_always(p, sp, "a function cannot return an array", "return a std::array or std::vector");
            } else if (ret_use->kind == WASMICC_CX_FUNC) {
                cx_error_always(p, sp, "a function cannot return a function", "return a pointer to it");
            }
            ty = wasmicc_cx_type_func(p->arena, ret_use, w->params, w->param_count, w->is_variadic);
            if (w->is_const) ty = wasmicc_cx_type_const_fn(p->arena, ty);
            out->param_names = w->param_names;
            out->param_spans = w->param_spans;
            out->default_args = w->default_args;
            out->param_count = w->param_count;
            out->pack_param_idx = w->pack_param_idx;
            out->pack_param_name = w->pack_param_name;
            out->ppack_name = w->ppack_name;
            out->ppack_start = w->ppack_start;
            out->ppack_count = w->ppack_count;
        }
    }
    out->name = name;
    out->span = sp;
    out->type = ty;
    return ty;
}

/* Moves past the operand of a throw, whose type may need headers that do not exist. */
static void skip_operand(cx_parser *p)
{
    int depth = 0;
    for (; !cx_at_eof(p) && (depth > 0 || !cx_at_punct(p, WASMICC_CPPPUNCT_SEMI)); cx_advance(p)) {
        if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN) || cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE) || cx_at_punct(p, WASMICC_CPPPUNCT_LBRACKET)) {
            depth++;
        } else if (cx_at_punct(p, WASMICC_CPPPUNCT_RPAREN) || cx_at_punct(p, WASMICC_CPPPUNCT_RBRACE) || cx_at_punct(p, WASMICC_CPPPUNCT_RBRACKET)) {
            if (depth-- == 0) break;
        } else if (depth == 0 && cx_at_punct(p, WASMICC_CPPPUNCT_COLON)) {
            break;
        }
    }
}

/* Reports what is here in place of a type, and skips it when it is a name that nothing declares. */
static void report_bad_type(cx_parser *p, wasmicc_span sp)
{
    const wasmicc_tok *t = cx_peek(p);
    const wasmicc_cx_sym *sym = t->kind == WASMICC_TOK_IDENT ? cx_lookup_sym(p, t->text) : NULL;
    size_t after;
    if (p->soft_mode != CXSOFT_NONE || t->kind != WASMICC_TOK_IDENT || (sym != NULL && !sym->is_missing) ||
        cx_lookup_template(p, t->text) != NULL) {
        cx_error_always(p, sp, "expected a type", NULL);
    } else if (cx_punct_at(p, p->pos + 1u, WASMICC_CPPPUNCT_COLONCOLON)) {
        report_qualified(p, p->pos);
    } else {
        cx_error_undeclared(p, t->text, t->span);
        cx_advance(p);
        if (cx_at_punct(p, WASMICC_CPPPUNCT_LT) && cx_skip_tmpl_angle_pos(p, p->pos, &after)) p->pos = after;
    }
}

const wasmicc_cx_type *cx_parse_typename(cx_parser *p)
{
    cx_decl_specs ds;
    cx_declarator decl;
    wasmicc_span sp = cx_peek(p)->span;
    cx_parse_decl_specs(p, &ds);
    if (ds.has_no_type) {
        report_bad_type(p, sp);
        if (p->soft_mode == CXSOFT_NONE) ds.type = cx_unknown_type(p);
    }
    return cx_parse_declarator(p, ds.type, 1, &decl);
}

/* Parses the type of a named cast; without a '>' after it, "(" starts the value and not parameters. */
static const wasmicc_cx_type *parse_cast_type(cx_parser *p)
{
    cx_decl_specs ds;
    cx_declarator decl;
    const wasmicc_span sp = cx_peek(p)->span;
    cx_parse_decl_specs(p, &ds);
    if (ds.has_no_type) {
        report_bad_type(p, sp);
        if (p->soft_mode == CXSOFT_NONE) ds.type = cx_unknown_type(p);
    }
    if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
        const size_t next = find_closing(p, p->pos + 1u, WASMICC_CPPPUNCT_LPAREN, WASMICC_CPPPUNCT_RPAREN) + 1u;
        if (next < p->count && p->toks[next].kind == WASMICC_TOK_PUNCT && !cx_punct_at(p, next, WASMICC_CPPPUNCT_GT) &&
            !cx_punct_at(p, next, WASMICC_CPPPUNCT_LPAREN) && !cx_punct_at(p, next, WASMICC_CPPPUNCT_LBRACKET)) {
            return ds.type;
        }
    }
    return cx_parse_declarator(p, ds.type, 1, &decl);
}

/* ---------- Expression Parsing ---------- */

static wasmicc_cx_expr *adjust_ptr_null_safe(
    cx_parser *p, wasmicc_cx_expr *ptr, const wasmicc_cx_type *target_ptr_ty,
    int32_t delta, wasmicc_span sp)
{
    wasmicc_cx_sym *tmp;
    wasmicc_cx_stmt *vd;
    wasmicc_cx_expr *tid, *zero, *cond, *adj, *null_v, *tern, *se;
    wasmicc_cx_stmt **bstmts;
    if (ptr == NULL) return NULL;
    if (ptr->is_null_const || delta == 0) {
        return cx_make_cast(p, target_ptr_ty, ptr, sp);
    }
    tmp = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    tmp->name = cx_fmt_temp_name(p, "_ap", p->temp_counter++);
    tmp->mangled_name = tmp->name;
    tmp->type = ptr->type;
    tmp->kind = WASMICC_CXSYM_LOCAL;
    vd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
    vd->as.var_decl.sym = tmp;
    vd->as.var_decl.init = ptr;
    tid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    tid->as.ident.sym = tmp;
    tid->type = ptr->type;
    zero = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
    zero->type = ptr->type;
    cond = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
    cond->as.binary.op = WASMICC_CBIN_NE;
    cond->as.binary.lhs = tid;
    cond->as.binary.rhs = zero;
    cond->type = wasmicc_cx_type_prim(WASMICC_CX_BOOL);
    adj = cx_adjust_ptr_offset(p, tid, target_ptr_ty, delta, sp);
    null_v = cx_make_cast(p, target_ptr_ty, cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp), sp);
    tern = cx_alloc_expr(p, WASMICC_CXEXPR_TERNARY, sp);
    tern->as.ternary.cond = cond;
    tern->as.ternary.then_expr = adj;
    tern->as.ternary.else_expr = null_v;
    tern->type = target_ptr_ty;
    bstmts = (wasmicc_cx_stmt **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_stmt *));
    bstmts[0] = vd;
    se = cx_alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
    se->as.stmt_expr.stmts = bstmts;
    se->as.stmt_expr.count = 1u;
    se->as.stmt_expr.value = tern;
    se->type = target_ptr_ty;
    return se;
}

wasmicc_cx_expr *cx_decay(cx_parser *p, wasmicc_cx_expr *e)
{
    if (e == NULL || e->kind == WASMICC_CXEXPR_INIT_LIST) return e;
    if (e->kind == WASMICC_CXEXPR_OVERLOAD_SET) {
        if (e->as.overload_set.count == 1u) {
            e = cx_coerce_overload_for_target(p, e, e->as.overload_set.is_addr_of_member ? e->type : NULL);
        } else {
            return e;
        }
    }
    if (e->type == NULL) return e;
    if (e->type->kind == WASMICC_CX_ARRAY || e->type->kind == WASMICC_CX_FUNC) {
        wasmicc_cx_expr *c = cx_alloc_expr(p, WASMICC_CXEXPR_CAST, e->span);
        c->as.cast.target_type = wasmicc_cx_type_decay(p->arena, e->type);
        c->as.cast.expr = e;
        c->type = c->as.cast.target_type;
        return c;
    }
    return e;
}

wasmicc_cx_expr *cx_make_cast(cx_parser *p, const wasmicc_cx_type *ty, wasmicc_cx_expr *e, wasmicc_span sp)
{
    wasmicc_cx_expr *c;
    if (e != NULL && e->kind == WASMICC_CXEXPR_OVERLOAD_SET) {
        e = cx_decay(p, cx_coerce_overload_for_target(p, e, ty));
    }
    if (e != NULL && e->type != NULL &&
        (e->type->kind == WASMICC_CX_STRUCT || e->type->kind == WASMICC_CX_UNION) &&
        ty != NULL && ty->kind != WASMICC_CX_STRUCT && ty->kind != WASMICC_CX_UNION) {
        wasmicc_cx_sym *cs = cx_find_conv_op_sym(e->type, ty, 1);
        if (cs != NULL) {
            e = cx_apply_conv_op(p, cs, e, sp);
            if (wasmicc_cx_type_equal_unqual(e->type, ty)) return e;
        }
    }
    if (e != NULL && e->type != NULL && ty != NULL) {
        if (ty->kind == WASMICC_CX_PTR && e->type->kind == WASMICC_CX_PTR &&
            cx_type_is_record(ty->pointee) && cx_type_is_record(e->type->pointee)) {
            if (cx_is_derived(p, e->type->pointee, ty->pointee)) {
                uint32_t off = cx_compute_base_offset(e->type->pointee, ty->pointee);
                if (off != 0u) return adjust_ptr_null_safe(p, e, ty, (int32_t)off, sp);
            } else if (cx_is_derived(p, ty->pointee, e->type->pointee)) {
                uint32_t off = cx_compute_base_offset(ty->pointee, e->type->pointee);
                if (off != 0u) return adjust_ptr_null_safe(p, e, ty, -(int32_t)off, sp);
            }
        }
        if (cx_type_is_record(ty) && cx_type_is_record(e->type) &&
            !wasmicc_cx_type_equal_unqual(e->type, ty) &&
            cx_is_derived(p, e->type, ty)) {
            return cx_step_to_owner_expr(p, e, 0, e->type, ty, sp);
        }
        if (ty->kind == WASMICC_CX_MEMPTR && e->type->kind == WASMICC_CX_MEMPTR &&
            ty->owner_class != NULL && e->type->owner_class != NULL &&
            !wasmicc_cx_type_equal_unqual(ty->owner_class, e->type->owner_class) &&
            cx_is_derived(p, ty->owner_class, e->type->owner_class) &&
            (ty->pointee == NULL || ty->pointee->kind != WASMICC_CX_FUNC)) {
            uint32_t off = cx_compute_base_offset(ty->owner_class, e->type->owner_class);
            if (off != 0u) {
                const wasmicc_cx_type *ul = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
                wasmicc_cx_sym *tmp = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
                wasmicc_cx_stmt *vd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
                wasmicc_cx_expr *tid, *z, *cond, *dv, *add, *res, *se;
                wasmicc_cx_stmt **bstmts = (wasmicc_cx_stmt **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_stmt *));
                tmp->name = cx_fmt_temp_name(p, "_mp", p->temp_counter++);
                tmp->mangled_name = tmp->name; tmp->type = ul; tmp->kind = WASMICC_CXSYM_LOCAL;
                vd->as.var_decl.sym = tmp;
                c = cx_alloc_expr(p, WASMICC_CXEXPR_CAST, sp);
                c->as.cast.target_type = ul; c->as.cast.expr = e; c->type = ul;
                vd->as.var_decl.init = c;
                tid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                tid->as.ident.sym = tmp; tid->type = ul;
                z = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp); z->type = ul;
                cond = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
                cond->as.binary.op = WASMICC_CBIN_NE; cond->as.binary.lhs = tid; cond->as.binary.rhs = z;
                cond->type = wasmicc_cx_type_prim(WASMICC_CX_BOOL);
                dv = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp); dv->as.int_lit.val = (int64_t)off; dv->type = ul;
                add = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
                add->as.binary.op = WASMICC_CBIN_ADD; add->as.binary.lhs = tid; add->as.binary.rhs = dv; add->type = ul;
                res = cx_alloc_expr(p, WASMICC_CXEXPR_TERNARY, sp);
                res->as.ternary.cond = cond;
                res->as.ternary.then_expr = cx_make_cast(p, ty, add, sp);
                res->as.ternary.else_expr = cx_make_cast(p, ty, z, sp);
                res->type = ty;
                bstmts[0] = vd;
                se = cx_alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
                se->as.stmt_expr.stmts = bstmts; se->as.stmt_expr.count = 1u; se->as.stmt_expr.value = res;
                se->type = ty;
                return se;
            }
        }
    }
    c = cx_alloc_expr(p, WASMICC_CXEXPR_CAST, sp);
    c->as.cast.target_type = ty;
    c->as.cast.expr = e;
    c->type = ty;
    return c;
}

/* Reports a value that has no implicit conversion to the scalar type dst. */
void cx_check_assign_types(
    cx_parser *p, const wasmicc_cx_type *dst, wasmicc_cx_expr *rhs, wasmicc_span sp)
{
    const wasmicc_cx_type *st;
    if (dst == NULL || rhs == NULL || rhs->type == NULL || !wasmicc_cx_type_is_scalar(dst)) return;
    if (dst->kind == WASMICC_CX_PTR && rhs->type->kind == WASMICC_CX_PTR && cx_type_is_record(dst->pointee) &&
        cx_type_is_record(rhs->type->pointee) && cx_is_derived(p, rhs->type->pointee, dst->pointee)) {
        cx_check_base_access(p, rhs->type->pointee, dst->pointee, sp);
    }
    if (rhs->kind == WASMICC_CXEXPR_OVERLOAD_SET || rhs->kind == WASMICC_CXEXPR_BRACED_INIT ||
        cx_type_is_dependent(rhs->type) || cx_type_is_dependent(dst) || cx_can_convert(p, rhs, dst)) {
        return;
    }
    st = wasmicc_cx_type_decay(p->arena, rhs->type);
    if (dst->kind == WASMICC_CX_PTR && rhs->kind == WASMICC_CXEXPR_STR_LIT &&
        wasmicc_cx_type_equal_unqual(wasmicc_cx_type_unqual(p->arena, st->pointee), dst->pointee)) {
        return; /* char *s = "text", which Clang accepts too */
    }
    cx_error_convert(p, dst, rhs, sp);
}

static int is_simple_type_kw(const wasmicc_tok *t)
{
    if (t == NULL || t->kind != WASMICC_TOK_KEYWORD) return 0;
    switch ((wasmicc_cpp_kw_id)t->subkind) {
    case WASMICC_CPPKW_VOID:
    case WASMICC_CPPKW_BOOL:
    case WASMICC_CPPKW_CHAR:
    case WASMICC_CPPKW_CHAR16_T:
    case WASMICC_CPPKW_CHAR32_T:
    case WASMICC_CPPKW_WCHAR_T:
    case WASMICC_CPPKW_SHORT:
    case WASMICC_CPPKW_INT:
    case WASMICC_CPPKW_LONG:
    case WASMICC_CPPKW_SIGNED:
    case WASMICC_CPPKW_UNSIGNED:
    case WASMICC_CPPKW_FLOAT:
    case WASMICC_CPPKW_DOUBLE:
        return 1;
    default:
        return 0;
    }
}

typedef enum ref_cast_kind { REFCAST_STATIC, REFCAST_REINTERPRET, REFCAST_CONST, REFCAST_C } ref_cast_kind;

/* Says whether a pointer to "from" turned into a pointer to "to" could change a const object. */
static int drops_const(const wasmicc_cx_type *from, const wasmicc_cx_type *to)
{
    while (from != NULL && to != NULL) {
        if ((from->is_const && !to->is_const) || (from->is_volatile && !to->is_volatile)) return 1;
        if (from->kind != WASMICC_CX_PTR || to->kind != WASMICC_CX_PTR) return 0;
        from = from->pointee;
        to = to->pointee;
    }
    return 0;
}

/* Says whether a and b differ only in const and volatile. */
static int is_same_but_const(const wasmicc_cx_type *a, const wasmicc_cx_type *b)
{
    while (a->kind == WASMICC_CX_PTR && b->kind == WASMICC_CX_PTR) {
        a = a->pointee;
        b = b->pointee;
    }
    return wasmicc_cx_type_equal_unqual(a, b);
}

static int is_number(const wasmicc_cx_type *t) { return wasmicc_cx_type_is_arith(t) || t->kind == WASMICC_CX_ENUM; }

/* Says whether static_cast may turn e of type s into the scalar type t. */
static int static_cast_fits(cx_parser *p, const wasmicc_cx_type *t, wasmicc_cx_expr *e, const wasmicc_cx_type *s)
{
    if (cx_type_is_record(s)) return cx_find_conv_op_sym(s, t, 1) != NULL;
    if (is_number(t) && is_number(s)) return 1;
    if (t->kind == WASMICC_CX_BOOL) return s->kind != WASMICC_CX_VOID;
    if (t->kind == WASMICC_CX_PTR && s->kind == WASMICC_CX_PTR) {
        const wasmicc_cx_type *a = s->pointee, *b = t->pointee;
        if (a->kind == WASMICC_CX_VOID && b->kind != WASMICC_CX_FUNC) return 1;
        if (cx_type_is_record(a) && cx_type_is_record(b) && (cx_is_derived(p, a, b) || cx_is_derived(p, b, a))) return 1;
    }
    if (t->kind == WASMICC_CX_MEMPTR && s->kind == WASMICC_CX_MEMPTR) return 1;
    return cx_can_convert(p, e, t);
}

/* Says whether reinterpret_cast may turn type s into the scalar type t. */
static int reinterpret_fits(const wasmicc_cx_type *t, const wasmicc_cx_type *s)
{
    const int from_ptr = s->kind == WASMICC_CX_PTR || s->kind == WASMICC_CX_NULLPTR;
    if (t->kind == WASMICC_CX_PTR) return s->kind == WASMICC_CX_PTR || wasmicc_cx_type_is_int(s) || s->kind == WASMICC_CX_ENUM;
    if (t->kind == WASMICC_CX_MEMPTR) return s->kind == WASMICC_CX_MEMPTR;
    if (from_ptr) return wasmicc_cx_type_is_int(t) && t->kind != WASMICC_CX_BOOL && t->c_type->size >= 4u;
    return wasmicc_cx_type_equal_unqual(t, s) && !cx_type_is_record(s);
}

/* Reports a cast of e to the scalar type t that the language does not allow; returns 0 then. */
static int check_cast(cx_parser *p, const wasmicc_cx_type *t, wasmicc_cx_expr *e, ref_cast_kind kind, wasmicc_span sp)
{
    const wasmicc_cx_type *s;
    int fits, drops;
    if (t == NULL || e->type == NULL || e->kind == WASMICC_CXEXPR_OVERLOAD_SET || e->kind == WASMICC_CXEXPR_BRACED_INIT ||
        p->soft_mode == CXSOFT_PLACEHOLDER || cx_type_is_dependent(t) || cx_type_is_dependent(e->type)) {
        return 1;
    }
    if (t->kind == WASMICC_CX_VOID && (kind == REFCAST_STATIC || kind == REFCAST_C)) return 1;
    s = wasmicc_cx_type_decay(p->arena, e->type);
    if (kind == REFCAST_CONST) {
        fits = (t->kind == WASMICC_CX_PTR || t->kind == WASMICC_CX_MEMPTR) && t->kind == s->kind && is_same_but_const(s, t);
        if (!fits) cx_error_types(p, sp, "const_cast cannot turn '%1' into '%2'; it only changes const", NULL, s, t);
        return fits;
    }
    if (s->kind == WASMICC_CX_VOID) {
        cx_error_types(p, sp, "a value of type 'void' cannot be cast to '%1'", NULL, t, NULL);
        return 0;
    }
    fits = kind == REFCAST_REINTERPRET ? reinterpret_fits(t, s)
        : static_cast_fits(p, t, e, s) || (kind == REFCAST_C && (reinterpret_fits(t, s) || (t->kind == WASMICC_CX_PTR && s->kind == WASMICC_CX_PTR)));
    drops = kind != REFCAST_C && t->kind == WASMICC_CX_PTR && s->kind == WASMICC_CX_PTR && drops_const(s->pointee, t->pointee);
    if (!fits && !(drops && is_same_but_const(s, t))) {
        const int is_static = kind == REFCAST_STATIC;
        cx_error_types(p, sp, is_static ? "static_cast cannot turn '%1' into '%2'"
                              : kind == REFCAST_REINTERPRET ? "reinterpret_cast cannot turn '%1' into '%2'" : "'%1' cannot be cast to '%2'",
                       is_static && reinterpret_fits(t, s) ? "use reinterpret_cast<%2>"
                       : kind == REFCAST_REINTERPRET && static_cast_fits(p, t, e, s) ? "use static_cast<%2>" : NULL, s, t);
        return 0;
    }
    if (drops) {
        cx_error_types(p, sp, "this cast would remove const from '%1'", "use const_cast", s, NULL);
        return 0;
    }
    if (kind == REFCAST_STATIC && t->kind == WASMICC_CX_PTR && s->kind == WASMICC_CX_PTR &&
        cx_type_is_record(t->pointee) && cx_type_is_record(s->pointee)) {
        if (cx_is_derived(p, s->pointee, t->pointee)) cx_check_base_access(p, s->pointee, t->pointee, sp);
        else if (cx_is_derived(p, t->pointee, s->pointee)) cx_check_base_access(p, t->pointee, s->pointee, sp);
    }
    return 1;
}

/* Casts e to ty, which is neither a reference nor a class. */
static wasmicc_cx_expr *cast_to_value(cx_parser *p, const wasmicc_cx_type *ty, wasmicc_cx_expr *e, ref_cast_kind kind, wasmicc_span sp)
{
    if (!check_cast(p, ty, e, kind, sp)) return cx_int_lit(p, 0, p->soft_mode == CXSOFT_NONE ? cx_unknown_type(p) : ty, sp);
    return cx_make_cast(p, ty, cx_decay(p, e), sp);
}

/* Makes the cast of e to reference type ty. */
static wasmicc_cx_expr *cast_to_ref(
    cx_parser *p, const wasmicc_cx_type *ty, wasmicc_cx_expr *e, ref_cast_kind kind, wasmicc_span sp)
{
    const wasmicc_cx_type *pt = ty->pointee, *ptr_ty = wasmicc_cx_type_ptr(p->arena, pt);
    const wasmicc_cx_type *from = e->type;
    wasmicc_cx_expr *addr = NULL, *d;
    int down = 0, up = 0, same;
    if (from == NULL || from->kind == WASMICC_CX_FUNC || pt->kind == WASMICC_CX_FUNC ||
        e->kind == WASMICC_CXEXPR_OVERLOAD_SET || e->kind == WASMICC_CXEXPR_BRACED_INIT ||
        cx_type_is_dependent(from) || cx_type_is_dependent(pt)) {
        kind = REFCAST_STATIC;
        same = 0;
    } else {
        same = wasmicc_cx_type_equal_unqual(from, pt);
        if (kind == REFCAST_CONST && !is_same_but_const(from, pt)) {
            cx_error_types(p, sp, "const_cast cannot turn '%1' into '%2'; it only changes const", NULL, from, ty);
        }
        if (!same && (kind == REFCAST_STATIC || kind == REFCAST_C) && cx_type_is_record(from)) {
            up = cx_type_is_record(pt) && cx_is_derived(p, from, pt);
            down = cx_type_is_record(pt) && cx_is_derived(p, pt, from);
            if (!up && !down) {
                wasmicc_cx_sym *conv = cx_find_conv_op_sym(from, ty->kind == WASMICC_CX_RREF ? ty : pt, 1);
                if (conv != NULL) {
                    e = cx_apply_conv_op(p, conv, e, sp);
                    from = e->type;
                    same = wasmicc_cx_type_equal_unqual(from, pt);
                }
            }
        }
        if (!same && !up && !down && kind == REFCAST_C && (ty->kind == WASMICC_CX_RREF || pt->is_const) &&
            cx_can_convert(p, e, wasmicc_cx_type_unqual(p->arena, pt))) {
            kind = REFCAST_STATIC; /* refers to a new value */
        }
        if (kind == REFCAST_STATIC && !same && !up && !down && ty->kind == WASMICC_CX_LREF && !pt->is_const) {
            cx_error_types(p, sp, "static_cast cannot turn '%1' into '%2'", NULL, from, ty);
            return cx_int_lit(p, 0, p->soft_mode == CXSOFT_NONE ? cx_unknown_type(p) : pt, sp);
        }
        if ((kind == REFCAST_STATIC || kind == REFCAST_REINTERPRET) && (same || up || down || kind == REFCAST_REINTERPRET) &&
            drops_const(from, pt) && cx_is_lvalue_expr(e)) {
            cx_error_types(p, sp, "this cast would remove const from '%1'", "use const_cast", from, NULL);
        }
        if (kind == REFCAST_STATIC && up) cx_check_base_access(p, from, pt, sp);
        if (kind == REFCAST_STATIC && down) cx_check_base_access(p, pt, from, sp);
        if ((same || up || down || kind != REFCAST_STATIC) && (cx_is_lvalue_expr(e) || e->is_xvalue)) {
            addr = e->is_xvalue && e->kind == WASMICC_CXEXPR_UNARY && e->as.unary.op == WASMICC_CUNOP_DEREF
                ? e->as.unary.operand : cx_make_addr_of(p, e, sp);
            if (up) addr = cx_adjust_ptr_offset(p, addr, ptr_ty, (int32_t)cx_compute_base_offset(from, pt), sp);
            if (down) addr = cx_adjust_ptr_offset(p, addr, ptr_ty, -(int32_t)cx_compute_base_offset(pt, from), sp);
        } else if (!same && !up && kind == REFCAST_STATIC && cx_type_is_record(pt)) {
            e = cx_make_object(p, wasmicc_cx_type_unqual(p->arena, pt), &e, 1u, CXINIT_DIRECT, sp);
        }
    }
    if (addr == NULL) addr = cx_bind_ref_arg(p, ty, e, sp);
    d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
    d->as.unary.op = WASMICC_CUNOP_DEREF;
    d->as.unary.operand = cx_make_cast(p, ptr_ty, addr, sp);
    d->type = pt;
    d->is_xvalue = ty->kind == WASMICC_CX_RREF && pt->kind != WASMICC_CX_FUNC;
    return d;
}

static wasmicc_cx_expr *parse_temp_or_cast(cx_parser *p, const wasmicc_cx_type *ty, wasmicc_span sp)
{
    int braced = cx_match_punct(p, WASMICC_CPPPUNCT_LBRACE);
    int whole = cx_require_class(p, ty, sp);
    wasmicc_cpp_punct_id close_p = braced ? WASMICC_CPPPUNCT_RBRACE : WASMICC_CPPPUNCT_RPAREN;
    if (!braced) cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
    if (ty != NULL && (cx_type_is_record(ty) || ty->kind == WASMICC_CX_ARRAY)) {
        wasmicc_cx_expr **args = NULL;
        size_t acnt = 0u;
        if (ty->cls != NULL && ty->cls->is_abstract) {
            cx_error_abstract(p, ty, sp);
        }
        cx_parse_arg_list(p, close_p, &args, &acnt);
        if (!whole) return cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        ty = cx_complete_array(p, ty, args, acnt);
        return cx_make_object(p, ty, args, acnt, braced ? CXINIT_LIST : CXINIT_DIRECT, sp);
    }
    {
        wasmicc_cx_expr *arg;
        wasmicc_cx_expr **args = NULL;
        size_t acnt = 0u;
        cx_parse_arg_list(p, close_p, &args, &acnt);
        if (acnt == 0u) {
            arg = cx_int_lit(p, 0, wasmicc_cx_type_prim(WASMICC_CX_INT), sp);
            arg->is_null_const = 1;
        } else {
            if (acnt > 1u) cx_error_types(p, args[1]->span, "too many values for '%1'", NULL, ty, NULL);
            arg = args[0];
            if (!braced && ty != NULL && wasmicc_cx_type_is_ref(ty)) return cast_to_ref(p, ty, arg, REFCAST_C, sp);
            if (arg->kind == WASMICC_CXEXPR_BRACED_INIT) arg = cx_materialize_braced_arg(p, arg, ty);
            if (braced) cx_check_narrowing(p, ty, arg);
            if (braced && !cx_can_convert(p, arg, ty) && !cx_type_is_dependent(ty) && !cx_type_is_dependent(arg->type) &&
                !(ty->kind == WASMICC_CX_BOOL && arg->type->kind == WASMICC_CX_NULLPTR) &&
                !(cx_type_is_record(arg->type) && cx_find_conv_op_sym(arg->type, ty, 1) != NULL) &&
                !(ty->kind == WASMICC_CX_ENUM && ty->is_fixed_enum && cx_can_convert(p, arg, ty->enum_underlying))) {
                cx_error_convert(p, ty, arg, arg->span);
            }
        }
        return cast_to_value(p, ty, arg, REFCAST_C, sp);
    }
}

/* Parses "(values)" or "{values}" after class template td, whose arguments follow from the values. */
static wasmicc_cx_expr *parse_deduced_object(cx_parser *p, cx_template_def *td, wasmicc_span sp)
{
    int braced = cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE);
    wasmicc_cx_expr **args = NULL;
    const wasmicc_cx_type *ty;
    size_t acnt = 0u, k;
    cx_advance(p);
    cx_parse_arg_list(p, braced ? WASMICC_CPPPUNCT_RBRACE : WASMICC_CPPPUNCT_RPAREN, &args, &acnt);
    for (k = 0u; k < acnt; ++k) {
        if (cx_type_is_dependent(args[k]->type)) return cx_int_lit(p, 0, args[k]->type, sp);
    }
    ty = cx_deduce_ctad_class(p, td, args, acnt, braced, sp);
    if (ty == NULL) {
        cx_error_with(p, sp, "the template arguments of '%1' do not follow from these values", "write '%1<...>'", td->name, NULL, NULL);
        return cx_int_lit(p, 0, cx_unknown_type(p), sp);
    }
    if (!cx_require_class(p, ty, sp)) return cx_int_lit(p, 0, wasmicc_cx_type_prim(WASMICC_CX_INT), sp);
    return cx_make_object(p, ty, args, acnt, braced ? CXINIT_LIST : CXINIT_DIRECT, sp);
}

/* Says whether a fold expression follows the "(" before start; gives its "..." and its ")". */
static int find_fold(const cx_parser *p, size_t start, size_t *out_ellipsis, size_t *out_close)
{
    size_t k;
    int depth = 0, found = 0;
    for (k = start; k < p->count && p->toks[k].kind != WASMICC_TOK_EOF; ++k) {
        if (p->toks[k].kind != WASMICC_TOK_PUNCT) continue;
        switch ((wasmicc_cpp_punct_id)p->toks[k].subkind) {
        case WASMICC_CPPPUNCT_LPAREN:
        case WASMICC_CPPPUNCT_LBRACKET:
        case WASMICC_CPPPUNCT_LBRACE:
            depth++;
            break;
        case WASMICC_CPPPUNCT_RPAREN:
        case WASMICC_CPPPUNCT_RBRACKET:
        case WASMICC_CPPPUNCT_RBRACE:
            if (depth-- == 0) {
                *out_close = k;
                return found && k > start;
            }
            break;
        case WASMICC_CPPPUNCT_ELLIPSIS:
            if (depth == 0 && !after_sizeof(p, k)) {
                *out_ellipsis = k;
                found = 1;
            }
            break;
        default:
            break;
        }
    }
    return 0;
}

/* The class around the current one whose member a plain name means, or NULL when something nearer has the name. */
static const wasmicc_cx_type *outer_class_with(const cx_parser *p, const char *name)
{
    const cx_scope *s;
    for (s = p->scope; s != NULL && s->parent != NULL; s = s->parent) {
        const wasmicc_cx_type *owner = NULL;
        const wasmicc_cx_member *m;
        if (cx_lookup_sym_in(s, name) != NULL) return NULL;
        if (s->class_scope == NULL || s->class_scope == p->cur_class) continue;
        m = cx_find_plain_member(s->class_scope, name, &owner, NULL);
        if (m != NULL) return m->kind == WASMICC_CXMEM_FIELD ? NULL : s->class_scope;
    }
    return NULL;
}

/* Reports the first part of the qualified name at start that names nothing, and moves behind the whole name. */
static void report_qualified(cx_parser *p, size_t start)
{
    cx_namespace *ns = NULL;
    const wasmicc_cx_type *rec = NULL;
    size_t k = start, after;
    int is_first = 1;
    for (;;) {
        const wasmicc_tok *t = &p->toks[k];
        cx_namespace *next_ns = NULL;
        const wasmicc_cx_type *next_rec = NULL;
        const int has_more = cx_punct_at(p, k + 1u, WASMICC_CPPPUNCT_COLONCOLON);
        if (t->kind != WASMICC_TOK_IDENT) {
            cx_error_at(p, t->span, "expected a name after '::'", NULL);
            break;
        }
        if (is_first && has_more) {
            wasmicc_cx_sym *sym = cx_lookup_sym(p, t->text);
            next_ns = cx_lookup_ns_unqual(p, t->text);
            next_rec = cx_lookup_tag(p, t->text);
            if (next_rec == NULL && sym != NULL && sym->kind == WASMICC_CXSYM_TYPEDEF) next_rec = sym->type;
            if (next_ns == NULL && next_rec == NULL &&
                !(strcmp(t->text, "std") == 0 && p->toks[k + 2u].kind == WASMICC_TOK_IDENT &&
                  cx_error_missing_header(p, p->toks[k + 2u].text, 1, p->toks[k + 2u].span))) {
                cx_error_with(p, t->span, "'%1' is not a class or namespace", NULL, t->text, NULL, NULL);
            }
        } else if (is_first) {
            cx_error_undeclared(p, t->text, t->span);
        } else if (rec != NULL) {
            const wasmicc_cx_member *m = has_more ? cx_find_member_in_hierarchy(rec, t->text, -1, NULL, NULL) : NULL;
            if (m != NULL && m->kind == WASMICC_CXMEM_TYPEDEF) next_rec = m->type;
            else cx_error_no_member(p, rec, t->text, t->span);
        } else if (ns != NULL) {
            if (has_more) {
                wasmicc_cx_sym *sym = cx_lookup_sym_in(ns->scope, t->text);
                size_t i;
                next_ns = cx_find_child_ns(ns, t->text, 1, 0);
                for (i = 0u; i < ns->scope->tag_count; ++i) {
                    if (ns->scope->tags[i].name != NULL && strcmp(ns->scope->tags[i].name, t->text) == 0) next_rec = ns->scope->tags[i].type;
                }
                if (next_rec == NULL && sym != NULL && sym->kind == WASMICC_CXSYM_TYPEDEF) next_rec = sym->type;
            }
            if (next_ns == NULL && next_rec == NULL && !(ns->name != NULL && strcmp(ns->name, "std") == 0 && cx_error_missing_header(p, t->text, 1, t->span))) {
                const char *near = cx_find_similar_in_ns(ns, t->text);
                cx_error_with(p, t->span, "'%1' has no member named '%2'", near != NULL ? "did you mean '%3'?" : NULL,
                              ns->name != NULL ? ns->name : "(global namespace)", t->text, near);
            }
        }
        is_first = 0;
        ns = next_ns;
        rec = next_rec;
        if (cx_punct_at(p, k + 1u, WASMICC_CPPPUNCT_LT) && cx_skip_tmpl_angle_pos(p, k + 1u, &after)) k = after - 1u;
        if (!cx_punct_at(p, k + 1u, WASMICC_CPPPUNCT_COLONCOLON)) {
            k++;
            break;
        }
        k += 2u;
    }
    p->pos = k;
    p->pending_gt = 0;
}

/* Reports and skips the unknown name in front of a parameter that is there in place of its type. */
static void skip_unknown_type(cx_parser *p)
{
    const size_t at = p->pos;
    size_t after;
    if (cx_peek(p)->kind != WASMICC_TOK_IDENT) return;
    if (cx_punct_at(p, at + 1u, WASMICC_CPPPUNCT_COLONCOLON)) {
        report_qualified(p, at);
    } else if (cx_peek_n(p, 1u)->kind == WASMICC_TOK_IDENT || cx_punct_at(p, at + 1u, WASMICC_CPPPUNCT_LT) ||
               cx_punct_at(p, at + 1u, WASMICC_CPPPUNCT_AMP) || cx_punct_at(p, at + 1u, WASMICC_CPPPUNCT_STAR)) {
        cx_error_undeclared(p, cx_peek(p)->text, cx_peek(p)->span);
        cx_advance(p);
        if (cx_at_punct(p, WASMICC_CPPPUNCT_LT) && cx_skip_tmpl_angle_pos(p, p->pos, &after)) p->pos = after;
    }
}

/* Reports the undeclared name that starts at start, whose value stays unknown, and a variable it would declare. */
static wasmicc_cx_expr *undeclared_expr(cx_parser *p, size_t start, wasmicc_span sp)
{
    const wasmicc_tok *next;
    const char *name = p->toks[start].text;
    wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    if (cx_punct_at(p, start + 1u, WASMICC_CPPPUNCT_COLONCOLON)) report_qualified(p, start);
    else cx_error_undeclared(p, name, sp);
    next = cx_peek(p);
    if (p->soft_mode == CXSOFT_NONE && next != &p->toks[start] && next->kind == WASMICC_TOK_IDENT && cx_lookup_sym_in(p->scope, next->text) == NULL) {
        (void)cx_insert_sym(p, next->text, cx_unknown_type(p), WASMICC_CXSYM_LOCAL, next->span);
        p->panic = 1;
    }
    e->type = p->soft_mode == CXSOFT_NONE ? cx_unknown_type(p) : wasmicc_cx_type_prim(WASMICC_CX_INT);
    e->as.ident.sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    e->as.ident.sym->name = name;
    e->as.ident.sym->mangled_name = name;
    e->as.ident.sym->kind = WASMICC_CXSYM_GLOBAL;
    e->as.ident.sym->type = e->type;
    e->as.ident.sym->is_missing = 1;
    if (p->soft_mode == CXSOFT_NONE && p->toks[start].kind == WASMICC_TOK_IDENT && !cx_punct_at(p, start + 1u, WASMICC_CPPPUNCT_COLONCOLON) &&
        cx_lookup_sym(p, name) == NULL && cx_lookup_template(p, name) == NULL) {
        cx_insert_existing_sym(p, p->global_scope, e->as.ident.sym); /* reported once */
    }
    return e;
}

/* Says whether sym is a variable of a function around the one being read. */
static int is_outer_variable(const cx_parser *p, const wasmicc_cx_sym *sym)
{
    const cx_scope *s;
    size_t i;
    if ((sym->kind != WASMICC_CXSYM_LOCAL && sym->kind != WASMICC_CXSYM_PARAM) || sym->is_static || sym->is_extern ||
        sym->is_tparam_nontype || p->in_unevaluated > 0) {
        return 0;
    }
    for (s = p->scope; s != NULL && s->kind != CXSCOPE_FUNC; s = s->parent) {
        for (i = 0u; i < s->sym_count; ++i) if (s->syms[i] == sym) return 0;
    }
    for (i = 0u; s != NULL && i < s->sym_count; ++i) if (s->syms[i] == sym) return 0;
    if (s == NULL) return 0;
    for (s = s->parent; s != NULL && s->kind != CXSCOPE_FUNC; s = s->parent) {}
    return s != NULL;
}

/* The value of this, also in a lambda that captures it. */
wasmicc_cx_expr *cx_this_expr(cx_parser *p, wasmicc_span sp)
{
    wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    if (p->cur_this_sym == NULL) {
        cx_error_always(p, sp, "'this' can only be used in a member function", NULL);
        e->type = cx_unknown_type(p);
        return e;
    }
    if (!cx_has_this(p)) {
        cx_error_always(p, sp, "'this' is not captured by this lambda", "write [this]");
        e->type = cx_unknown_type(p);
        return e;
    }
    if (p->cur_class != NULL && p->cur_class->cls != NULL) {
        const wasmicc_cx_member *tm = cx_find_class_member(p->cur_class, "__this", WASMICC_CXMEM_FIELD);
        if (tm != NULL) {
            wasmicc_cx_expr *th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
            wasmicc_cx_expr *me = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
            th->as.ident.sym = p->cur_this_sym; th->type = p->cur_this_sym->type;
            me->as.member.base = th; me->as.member.field_name = tm->name;
            me->as.member.field = wasmicc_c_type_find_field(p->cur_class->c_type, tm->name);
            me->as.member.is_arrow = 1; me->type = tm->type;
            return me;
        }
        tm = cx_find_class_member(p->cur_class, "__self", WASMICC_CXMEM_FIELD);
        if (tm != NULL) {
            wasmicc_cx_expr *th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
            wasmicc_cx_expr *me = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
            th->as.ident.sym = p->cur_this_sym; th->type = p->cur_this_sym->type;
            me->as.member.base = th; me->as.member.field_name = tm->name;
            me->as.member.field = wasmicc_c_type_find_field(p->cur_class->c_type, tm->name);
            me->as.member.is_arrow = 1; me->type = tm->type;
            return cx_make_addr_of(p, me, sp);
        }
    }
    e->as.ident.sym = p->cur_this_sym;
    e->type = p->cur_this_sym->type;
    return e;
}

/* Says whether one of the functions called name in the current class needs no object. */
static int has_static_method(cx_parser *p, const char *name)
{
    wasmicc_cx_sym **fns = NULL;
    size_t cnt = 0u, cap = 0u, i;
    cx_collect_hierarchy_methods(p->cur_class, name, &fns, &cnt, &cap, p->arena);
    for (i = 0u; i < cnt; ++i) if (!fns[i]->is_member_func) return 1;
    return 0;
}

/* Gives the expression that a plain name stands for; it may name a variable, a member or functions. */
wasmicc_cx_expr *cx_name_expr(cx_parser *p, const char *name, wasmicc_span sp)
{
    wasmicc_cx_sym *sym = NULL;
    name = cx_captured_element(p, name);
    if (p->cur_class != NULL) {
        sym = cx_lookup_local_above_class(p, name);
        if (sym == NULL && !cx_has_local_template(p, name)) {
            const wasmicc_cx_type *owner = NULL;
            wasmicc_cx_access comb_acc = WASMICC_CXACC_PUBLIC;
            const wasmicc_cx_member *cm = cx_find_plain_member(p->cur_class, name, &owner, &comb_acc);
            if (cm != NULL) {
                if (cm->kind == WASMICC_CXMEM_FIELD && p->cur_this_sym != NULL) {
                    wasmicc_cx_expr *th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                    wasmicc_cx_expr *base_obj;
                    wasmicc_cx_expr *me = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
                    int same_cls;
                    cx_check_member_access_combined(p, p->cur_class, owner, cm, comb_acc, sp);
                    th->as.ident.sym = p->cur_this_sym;
                    th->type = p->cur_this_sym->type;
                    base_obj = cx_step_to_owner_expr(p, th, 1, p->cur_class, owner, sp);
                    same_cls = (base_obj == th);
                    me->as.member.base = base_obj;
                    me->as.member.field_name = cm->name;
                    me->as.member.field = wasmicc_c_type_find_field(owner->c_type, cm->name);
                    me->as.member.is_arrow = same_cls ? 1 : 0;
                    me->as.member.decl_type = cm->type;
                    me->type = cx_member_type(p, p->cur_this_sym->type->pointee, owner, cm->name, cm->type);
                    if (wasmicc_cx_type_is_ref(cm->type)) {
                        wasmicc_cx_expr *d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
                        d->as.unary.op = WASMICC_CUNOP_DEREF;
                        d->as.unary.operand = me;
                        d->type = cm->type->pointee;
                        return d;
                    }
                    return me;
                }
                if (cm->kind == WASMICC_CXMEM_STATIC_VAR && cm->sym != NULL) {
                    cx_check_member_access_combined(p, p->cur_class, owner, cm, comb_acc, sp);
                    sym = cm->sym;
                } else if (((cm->kind == WASMICC_CXMEM_METHOD && cm->sym != NULL) ||
                            cm->kind == WASMICC_CXMEM_TEMPLATE) &&
                           p->cur_class->cls != NULL &&
                           (cm->is_static || p->cur_this_sym != NULL || p->in_unevaluated > 0 || has_static_method(p, name))) {
                    wasmicc_cx_sym **mc = NULL;
                    size_t mcnt = 0u, mcap = 0u;
                    cx_template_def *mtd = cx_find_class_member_template(p->cur_class, name);
                    cx_collect_hierarchy_methods(p->cur_class, name, &mc, &mcnt, &mcap, p->arena);
                    if (mtd != NULL && mtd->kind != CXTMPL_FUNC) mtd = NULL;
                    if (mcnt > 0u || mtd != NULL) {
                        wasmicc_cx_expr *th = NULL;
                        wasmicc_cx_expr *oe = cx_alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, sp);
                        if (p->cur_this_sym != NULL) {
                            th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                            th->as.ident.sym = p->cur_this_sym;
                            th->type = p->cur_this_sym->type;
                        }
                        oe->as.overload_set.syms = mc;
                        oe->as.overload_set.count = mcnt;
                        oe->as.overload_set.tmpl_cands = mtd;
                        oe->as.overload_set.bound_this = th;
                        oe->as.overload_set.obj_type = (th != NULL && th->type != NULL &&
                            th->type->kind == WASMICC_CX_PTR) ? th->type->pointee : p->cur_class;
                        oe->as.overload_set.obj_is_lval = 1;
                        oe->type = mcnt > 0u ? mc[0]->type : wasmicc_cx_type_prim(WASMICC_CX_INT);
                        return oe;
                    }
                } else if (cm->kind == WASMICC_CXMEM_TYPEDEF && cm->sym != NULL) {
                    sym = cm->sym;
                }
            }
            if (cm == NULL && sym == NULL && p->cur_this_sym != NULL) {
                const wasmicc_cx_member *tm = cx_find_class_member(p->cur_class, "__this", WASMICC_CXMEM_FIELD);
                const wasmicc_cx_member *sm = tm != NULL ? NULL : cx_find_class_member(p->cur_class, "__self", WASMICC_CXMEM_FIELD);
                const wasmicc_cx_type *outer_rec = NULL;
                wasmicc_cx_expr *outer_ptr = NULL;
                if (tm != NULL && tm->type != NULL && tm->type->kind == WASMICC_CX_PTR) {
                    outer_rec = tm->type->pointee;
                    wasmicc_cx_expr *th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                    wasmicc_cx_expr *me = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
                    th->as.ident.sym = p->cur_this_sym; th->type = p->cur_this_sym->type;
                    me->as.member.base = th; me->as.member.field_name = tm->name;
                    me->as.member.field = wasmicc_c_type_find_field(p->cur_class->c_type, tm->name);
                    me->as.member.is_arrow = 1; me->type = tm->type;
                    outer_ptr = me;
                } else if (sm != NULL) {
                    outer_rec = sm->type;
                    wasmicc_cx_expr *th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                    wasmicc_cx_expr *me = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
                    th->as.ident.sym = p->cur_this_sym; th->type = p->cur_this_sym->type;
                    me->as.member.base = th; me->as.member.field_name = sm->name;
                    me->as.member.field = wasmicc_c_type_find_field(p->cur_class->c_type, sm->name);
                    me->as.member.is_arrow = 1; me->type = sm->type;
                    outer_ptr = cx_make_addr_of(p, me, sp);
                }
                if (outer_rec != NULL && outer_ptr != NULL) {
                    const wasmicc_cx_type *o_owner = NULL;
                    const wasmicc_cx_member *om = cx_find_plain_member(outer_rec, name, &o_owner, NULL);
                    if (om != NULL && om->kind == WASMICC_CXMEM_FIELD) {
                        wasmicc_cx_expr *base_obj = cx_step_to_owner_expr(p, outer_ptr, 1, outer_rec, o_owner, sp);
                        wasmicc_cx_expr *fme = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
                        fme->as.member.base = base_obj; fme->as.member.field_name = om->name;
                        fme->as.member.field = wasmicc_c_type_find_field(o_owner->c_type, om->name);
                        fme->as.member.is_arrow = (base_obj == outer_ptr) ? 1 : 0;
                        fme->as.member.decl_type = om->type;
                        fme->type = cx_member_type(p, outer_rec, o_owner, om->name, om->type);
                        return fme;
                    }
                    if (om != NULL && om->kind == WASMICC_CXMEM_METHOD) {
                        wasmicc_cx_sym **mc = NULL;
                        size_t mcnt = 0u, mcap = 0u;
                        cx_collect_hierarchy_methods(outer_rec, name, &mc, &mcnt, &mcap, p->arena);
                        if (mcnt > 0u) {
                            wasmicc_cx_expr *oe = cx_alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, sp);
                            oe->as.overload_set.syms = mc; oe->as.overload_set.count = mcnt;
                            oe->as.overload_set.bound_this = om->is_static ? NULL : outer_ptr;
                            oe->as.overload_set.obj_type = outer_rec; oe->as.overload_set.obj_is_lval = 1;
                            oe->type = mc[0]->type;
                            return oe;
                        }
                    }
                }
            }
            if (cm == NULL && sym == NULL) {
                const wasmicc_cx_type *outer = outer_class_with(p, name);
                if (outer != NULL) {
                    const wasmicc_cx_type *saved_class = p->cur_class;
                    wasmicc_cx_sym *saved_this = p->cur_this_sym;
                    wasmicc_cx_expr *e;
                    p->cur_class = outer;
                    p->cur_this_sym = NULL;
                    e = cx_name_expr(p, name, sp);
                    p->cur_class = saved_class;
                    p->cur_this_sym = saved_this;
                    return e;
                }
            }
        }
    }
    if (sym == NULL) sym = cx_lookup_sym(p, name);
    if ((sym != NULL && sym->kind == WASMICC_CXSYM_FUNC) ||
        (sym == NULL && cx_lookup_template(p, name) != NULL)) {
        wasmicc_cx_sym **cands = NULL;
        size_t cnt = 0u, cap = 0u;
        wasmicc_cx_expr *oe = cx_alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, sp);
        cx_template_def *ftd = NULL;
        cx_collect_lexical_cands(p, name, &cands, &cnt, &cap, &ftd);
        if (sym != NULL && sym->kind == WASMICC_CXSYM_FUNC && cnt == 0u && sym->declared_at <= p->pos) {
            cx_add_cand_sym(&cands, &cnt, &cap, p->arena, sym);
        }
        oe->as.overload_set.syms = cands;
        oe->as.overload_set.count = cnt;
        oe->as.overload_set.fn_name = name;
        if (ftd != NULL && ftd->kind == CXTMPL_FUNC) {
            oe->as.overload_set.tmpl_cands = ftd;
        }
        oe->type = sym != NULL ? sym->type : wasmicc_cx_type_prim(WASMICC_CX_INT);
        return oe;
    }
    if (sym == NULL || (sym->is_missing && (cx_peek(p)->kind == WASMICC_TOK_IDENT || cx_at_punct(p, WASMICC_CPPPUNCT_LT)))) {
        if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
            /* Defer undeclared error until ADL is checked in call parsing */
            wasmicc_cx_expr *oe = cx_alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, sp);
            oe->as.overload_set.fn_name = name;
            return oe;
        }
        return undeclared_expr(p, p->pos - 1u, sp);
    }
    if (is_outer_variable(p, sym)) {
        wasmicc_cx_expr *known = cx_outer_constant(p, sym, sp);
        if (known != NULL) return known;
        if (p->cur_class != NULL && p->cur_class->cls != NULL && p->cur_class->cls->is_lambda) {
            cx_error_with(p, sp, "'%1' is not captured by this lambda", "write [%1] or [&%1]", name, NULL, NULL);
        } else {
            cx_error_with(p, sp, "'%1' belongs to the function around this class, so it cannot be used here", NULL, name, NULL, NULL);
        }
    }
    if (sym != NULL && sym->kind == WASMICC_CXSYM_TYPEDEF &&
        (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN) || cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE))) {
        return parse_temp_or_cast(p, sym->type, sp);
    }
    if (sym != NULL && sym->kind == WASMICC_CXSYM_ENUM_CONST && !sym->is_tparam_nontype) {
        wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        if (p->cur_class != NULL) cx_check_enumerator_access(p, p->cur_class, sym, sp);
        e->as.int_lit.val = sym->enum_val;
        e->type = sym->type;
        return e;
    }
    {
        wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        e->as.ident.sym = sym;
        cx_use_fn(p, sym, sp);
        e->type = sym != NULL ? sym->type : wasmicc_cx_type_prim(WASMICC_CX_INT);
        if (sym != NULL && sym->type != NULL && wasmicc_cx_type_is_ref(sym->type)) {
            wasmicc_cx_expr *d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            d->as.unary.op = WASMICC_CUNOP_DEREF;
            d->as.unary.operand = e;
            d->type = sym->type->pointee;
            return d;
        }
        return e;
    }
}

/* Gives the member function for "operator T", called on the object that this_ptr points to. */
static wasmicc_cx_expr *parse_conversion_ref(
    cx_parser *p, wasmicc_cx_expr *this_ptr, const wasmicc_cx_type *rec, int is_qualified, wasmicc_span sp)
{
    wasmicc_cx_expr *oe = cx_alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, sp);
    const wasmicc_cx_type *ty = cx_parse_conversion_type(p);
    wasmicc_cx_sym *sym = rec != NULL ? cx_find_conv_op_sym(rec, ty, 1) : NULL;
    size_t cap = 0u;
    if (sym == NULL || this_ptr == NULL || !wasmicc_cx_type_equal_unqual(sym->type->ret, ty)) {
        cx_error_types(p, sp, "there is no conversion function to '%1'", NULL, ty, NULL);
        return cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
    }
    cx_add_cand_sym(&oe->as.overload_set.syms, &oe->as.overload_set.count, &cap, p->arena, sym);
    oe->as.overload_set.bound_this = this_ptr;
    oe->as.overload_set.obj_type = this_ptr->type->pointee;
    oe->as.overload_set.obj_is_lval = 1;
    oe->as.overload_set.is_qualified = is_qualified;
    oe->type = sym->type;
    return oe;
}

/* The place of the name just read, or sp when something else was read last. */
static wasmicc_span last_name_span(const cx_parser *p, wasmicc_span sp)
{
    return p->pos > 0u && p->toks[p->pos - 1u].kind == WASMICC_TOK_IDENT ? p->toks[p->pos - 1u].span : sp;
}

/* The functions called name in rec, or in ns when rec is NULL; this_ptr is the object they may use. */
static wasmicc_cx_expr *qualified_fn_set(
    cx_parser *p, const cx_namespace *ns, const wasmicc_cx_type *rec, const char *name,
    wasmicc_cx_expr *this_ptr, wasmicc_span sp)
{
    wasmicc_cx_expr *oe = cx_alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, last_name_span(p, sp));
    size_t cap = 0u;
    oe->as.overload_set.fn_name = name;
    oe->as.overload_set.is_qualified = 1;
    if (rec == NULL) {
        cx_collect_scope_cands_rec(
            ns->scope, name, &oe->as.overload_set.syms, &oe->as.overload_set.count, &cap, p->arena, 0);
        oe->as.overload_set.tmpl_cands = cx_lookup_template_in_scope_rec(ns->scope, name, 0);
    } else {
        cx_collect_hierarchy_methods(
            rec, name, &oe->as.overload_set.syms, &oe->as.overload_set.count, &cap, p->arena);
        oe->as.overload_set.tmpl_cands = cx_find_class_member_template(rec, name);
        oe->as.overload_set.bound_this = this_ptr;
        oe->as.overload_set.obj_type = this_ptr != NULL ? this_ptr->type->pointee : rec;
        oe->as.overload_set.obj_is_lval = 1;
    }
    oe->type = oe->as.overload_set.count > 0u ? oe->as.overload_set.syms[0]->type : NULL;
    return oe;
}

/* The object of the current member function when it has the members of rec, else NULL. */
static wasmicc_cx_expr *this_as_member_of(cx_parser *p, const wasmicc_cx_type *rec, wasmicc_span sp)
{
    if (p->cur_this_sym == NULL || p->cur_class == NULL) return NULL;
    if (rec != NULL && !wasmicc_cx_type_equal_unqual(p->cur_class, rec) && !cx_is_derived(p, p->cur_class, rec)) {
        return NULL;
    }
    return cx_ident_of(p, p->cur_this_sym, sp);
}

static wasmicc_cx_expr *variable_expr(cx_parser *p, wasmicc_cx_sym *sym, wasmicc_span sp);

/* Gives field cm of class owner, named through class rec, in the object that this points to. */
static wasmicc_cx_expr *field_of_this(
    cx_parser *p, const wasmicc_cx_type *rec, const wasmicc_cx_type *owner, const wasmicc_cx_member *cm, wasmicc_span sp)
{
    const wasmicc_cx_type *from = p->cur_class;
    wasmicc_cx_expr *self = this_as_member_of(p, rec, sp);
    wasmicc_cx_expr *base, *me, *d;
    if (self == NULL) {
        if (p->in_unevaluated == 0) cx_error_with(p, sp, "'%1' needs an object, because it is not static", NULL, cm->name, NULL, NULL);
        from = rec;
        self = cx_make_cast(p, wasmicc_cx_type_ptr(p->arena, rec),
                            cx_int_lit(p, 0, wasmicc_cx_type_prim(WASMICC_CX_INT), sp), sp);
    }
    base = cx_step_to_owner_expr(p, self, 1, from, owner, sp);
    me = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
    me->as.member.base = base;
    me->as.member.field_name = cm->name;
    me->as.member.field = wasmicc_c_type_find_field(owner->c_type, cm->name);
    me->as.member.is_arrow = base == self;
    me->as.member.decl_type = cm->type;
    me->type = cx_member_type(p, self->type->pointee, owner, cm->name, cm->type);
    if (!wasmicc_cx_type_is_ref(me->type)) return me;
    d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
    d->as.unary.op = WASMICC_CUNOP_DEREF;
    d->as.unary.operand = me;
    d->type = me->type->pointee;
    return d;
}

/* Gives the field, static member or enumerator of rec whose name is at end, and moves behind it; else NULL. */
static wasmicc_cx_expr *class_value(cx_parser *p, const wasmicc_cx_type *rec, size_t end, wasmicc_span sp)
{
    const char *name = p->toks[end].text;
    const wasmicc_cx_type *owner = NULL;
    wasmicc_cx_access acc = WASMICC_CXACC_PUBLIC;
    const wasmicc_cx_member *cm = cx_find_member_in_hierarchy(rec, name, -1, &owner, &acc);
    const wasmicc_cx_sym *es = cm == NULL ? cx_find_class_enumerator(rec, name) : NULL;
    if (es == NULL && (cm == NULL || (cm->kind != WASMICC_CXMEM_FIELD &&
                                      (cm->kind != WASMICC_CXMEM_STATIC_VAR || cm->sym == NULL)))) {
        return NULL;
    }
    p->pos = end + 1u;
    p->pending_gt = 0;
    if (es != NULL) {
        cx_check_enumerator_access(p, rec, es, p->toks[end].span);
        return cx_int_lit(p, es->enum_val, es->type, sp);
    }
    cx_check_member_access_combined(p, rec, owner, cm, acc, sp);
    if (cm->kind == WASMICC_CXMEM_STATIC_VAR) return variable_expr(p, cm->sym, sp);
    return field_of_this(p, rec, owner, cm, sp);
}

/* Parses a member named through its class, as in C::f or C<T>::f<U>; NULL when that is not here. */
static wasmicc_cx_expr *parse_class_member_ref(cx_parser *p)
{
    wasmicc_span sp = cx_peek(p)->span;
    cx_namespace *ns = NULL;
    const wasmicc_cx_type *rec = NULL;
    const wasmicc_cx_member *cm;
    cx_template_def *td;
    size_t start = p->pos, end;
    int saved_gt = p->pending_gt, ok;
    const char *name;
    wasmicc_cx_expr *oe;
    if (cx_decltype_scope_at(p, start, &end)) {
        rec = cx_decltype_scope(p, start);
        ok = cx_type_is_record(rec) && p->toks[end].kind == WASMICC_TOK_IDENT;
        if (ok) cx_complete_class(p, rec, sp);
    } else {
        if (!cx_at_outside_name(p, &end) || p->toks[end].kind != WASMICC_TOK_IDENT) return NULL;
        ok = cx_resolve_operator_scope(p, end, &ns, &rec);
    }
    p->pos = start;
    p->pending_gt = saved_gt;
    if (!ok || rec == NULL) return NULL;
    oe = class_value(p, rec, end, sp);
    if (oe != NULL) return oe;
    name = p->toks[end].text;
    cm = cx_find_member_in_hierarchy(rec, name, -1, NULL, NULL);
    td = cx_find_class_member_template(rec, name);
    if (cm == NULL || (cm->kind != WASMICC_CXMEM_METHOD && cm->kind != WASMICC_CXMEM_TEMPLATE)) return NULL;
    if (cm->kind == WASMICC_CXMEM_TEMPLATE && (td == NULL || td->kind != CXTMPL_FUNC)) return NULL;
    p->pos = end + 1u;
    p->pending_gt = 0;
    oe = qualified_fn_set(p, NULL, rec, name, this_as_member_of(p, rec, sp), sp);
    if (td != NULL && cx_at_punct(p, WASMICC_CPPPUNCT_LT)) {
        wasmicc_cx_targ_desc *ea = NULL;
        size_t ecnt = 0u;
        (void)cx_parse_tmpl_arg_list(p, td->next_overload == NULL ? td : NULL, &ea, &ecnt, sp);
        oe->as.overload_set.explicit_targs = ea;
        oe->as.overload_set.explicit_targ_count = ecnt;
    }
    return oe;
}

/* Parses the name of an operator function whose keyword is at op. */
static wasmicc_cx_expr *parse_operator_ref(cx_parser *p, size_t op)
{
    wasmicc_span sp = cx_peek(p)->span;
    cx_namespace *ns = NULL;
    const wasmicc_cx_type *rec = NULL;
    wasmicc_cx_expr *this_ptr;
    const char *name;
    int qualified = op != p->pos;
    if (qualified && !cx_resolve_operator_scope(p, op, &ns, &rec)) {
        report_qualified(p, p->pos);
        qualified = 0;
    }
    p->pos = op + 1u;
    this_ptr = this_as_member_of(p, rec, sp);
    if (cx_is_type_start(p)) return parse_conversion_ref(p, this_ptr, rec != NULL ? rec : p->cur_class, qualified, sp);
    name = cx_parse_operator_name(p);
    if (cx_is_alloc_name(name)) cx_declare_alloc_fns(p);
    cx_need_named_assign(p, qualified ? rec : p->cur_class, name, sp);
    if (!qualified) return cx_name_expr(p, name, sp);
    return qualified_fn_set(p, ns, rec, name, this_ptr, sp);
}

/* Gives the object that a variable stands for; a reference stands for what it refers to. */
static wasmicc_cx_expr *variable_expr(cx_parser *p, wasmicc_cx_sym *sym, wasmicc_span sp)
{
    wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    wasmicc_cx_expr *d;
    cx_use_fn(p, sym, sp);
    e->as.ident.sym = sym;
    e->type = sym->type;
    if (sym->type == NULL || !wasmicc_cx_type_is_ref(sym->type)) return e;
    d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
    d->as.unary.op = WASMICC_CUNOP_DEREF;
    d->as.unary.operand = e;
    d->type = sym->type->pointee;
    return d;
}

/* Reports a qualified name here, as in C::count, that names a static member the program may not use. */
static void check_static_access(cx_parser *p, wasmicc_span sp)
{
    size_t end;
    const wasmicc_cx_type *rec, *owner = NULL;
    const wasmicc_cx_member *cm;
    wasmicc_cx_access acc = WASMICC_CXACC_PUBLIC;
    if (!cx_at_outside_name(p, &end)) return;
    rec = cx_qualifier_class(p, end);
    if (!cx_type_is_record(rec) || rec->cls == NULL) return;
    cm = cx_find_member_in_hierarchy(rec, p->toks[end].text, WASMICC_CXMEM_STATIC_VAR, &owner, &acc);
    if (cm != NULL) cx_check_member_access_combined(p, rec, owner, cm, acc, sp);
}

/* Turns each "auto" among the lambda parameters at lparen into the name of a template parameter. */
static size_t name_auto_params(cx_parser *p, size_t lparen, cx_tparam **out)
{
    cx_tparam *params = NULL;
    size_t cnt = 0u, cap = 0u, k;
    int depth = 0, in_this = 0;
    for (k = lparen + 1u; k < p->count && p->toks[k].kind != WASMICC_TOK_EOF; ++k) {
        wasmicc_tok *t = &p->toks[k];
        if (t->kind == WASMICC_TOK_PUNCT) {
            switch ((wasmicc_cpp_punct_id)t->subkind) {
            case WASMICC_CPPPUNCT_LPAREN:
            case WASMICC_CPPPUNCT_LBRACKET:
            case WASMICC_CPPPUNCT_LBRACE:
            case WASMICC_CPPPUNCT_LT:
                depth++;
                break;
            case WASMICC_CPPPUNCT_RPAREN:
                if (depth == 0) {
                    *out = params;
                    return cnt;
                }
                depth--;
                break;
            case WASMICC_CPPPUNCT_RBRACKET:
            case WASMICC_CPPPUNCT_RBRACE:
            case WASMICC_CPPPUNCT_GT:
                if (depth > 0) depth--;
                break;
            case WASMICC_CPPPUNCT_RSHIFT:
                depth = depth > 2 ? depth - 2 : 0;
                break;
            case WASMICC_CPPPUNCT_COMMA:
                if (depth == 0) in_this = 0;
                break;
            case WASMICC_CPPPUNCT_ELLIPSIS:
                if (depth == 0 && in_this) params[cnt - 1u].is_pack = 1;
                break;
            default:
                break;
            }
            continue;
        }
        if (depth != 0) continue;
        if (t->kind == WASMICC_TOK_KEYWORD && t->subkind == WASMICC_CPPKW_AUTO) {
            t->kind = WASMICC_TOK_IDENT;
            t->text = cx_fmt_temp_name(p, "auto:", (uint32_t)k); /* no written name can be the same */
        } else if (t->kind != WASMICC_TOK_IDENT || strncmp(t->text, "auto:", 5u) != 0) {
            continue;
        }
        if (cnt == cap) {
            size_t nc = cap == 0u ? 4u : cap * 2u;
            cx_tparam *grown = (cx_tparam *)wasmicc_arena_calloc(p->arena, nc, sizeof(cx_tparam));
            if (cnt > 0u) memcpy(grown, params, cnt * sizeof(cx_tparam));
            params = grown;
            cap = nc;
        }
        params[cnt].kind = CXTP_TYPE;
        params[cnt++].name = t->text;
        in_this = 1;
    }
    *out = params;
    return cnt;
}

/* Joins two parts of a fold expression with the operator at op_pos. */
static wasmicc_cx_expr *fold_two(cx_parser *p, size_t op_pos, wasmicc_cx_expr *l, wasmicc_cx_expr *r, wasmicc_span sp)
{
    size_t saved = p->pos;
    wasmicc_c_binop op;
    int prec, is_assign, is_bin;
    p->pos = op_pos;
    is_assign = peek_assignop(p, &op);
    is_bin = !is_assign && peek_binop(p, &op, &prec);
    p->pos = saved;
    if (is_assign) return cx_build_assign(p, op, l, r, sp);
    if (is_bin) return build_bin_node(p, op, l, r, sp);
    if (cx_punct_at(p, op_pos, WASMICC_CPPPUNCT_COMMA)) return comma_expr(p, l, r, sp);
    if (cx_punct_at(p, op_pos, WASMICC_CPPPUNCT_DOTSTAR)) return build_pm(p, 0, l, cx_decay(p, r), sp);
    if (cx_punct_at(p, op_pos, WASMICC_CPPPUNCT_ARROWSTAR)) return build_pm(p, 1, l, cx_decay(p, r), sp);
    cx_error_at(p, p->toks[op_pos].span, "expected an operator next to '...'", NULL);
    return l;
}

/* Says whether the qualified name at k starts with something whose members are not known yet. */
static int names_dependent(const cx_parser *p, size_t k)
{
    const wasmicc_cx_sym *sym = cx_lookup_sym(p, p->toks[k].text);
    return cx_lookup_template(p, p->toks[k].text) != NULL ||
           (sym != NULL && sym->kind == WASMICC_CXSYM_TYPEDEF && cx_type_is_dependent(sym->type));
}

/* Reads the arguments of variable template td, if it is one and they stand here; NULL when they do not. */
static wasmicc_cx_expr *parse_var_template_id(cx_parser *p, cx_template_def *td, wasmicc_span sp)
{
    wasmicc_cx_targ_desc *args = NULL;
    size_t cnt = 0u;
    wasmicc_cx_sym *sym;
    if (td == NULL || td->kind != CXTMPL_VAR || !cx_at_punct(p, WASMICC_CPPPUNCT_LT)) return NULL;
    if (!cx_parse_tmpl_arg_list(p, td, &args, &cnt, sp)) return NULL;
    sym = cx_instantiate_var_template(p, td, args, cnt, sp);
    return sym != NULL ? variable_expr(p, sym, sp) : NULL;
}

static wasmicc_cx_expr *parse_primary(cx_parser *p)
{
    size_t op;
    const wasmicc_tok *t = cx_peek(p);
    if (t->kind == WASMICC_TOK_INT_LIT || t->kind == WASMICC_TOK_FLOAT_LIT ||
        t->kind == WASMICC_TOK_CHAR_LIT || t->kind == WASMICC_TOK_STR_LIT) {
        return cx_parse_literal(p);
    }
    if (cx_match_kw(p, WASMICC_CPPKW_TRUE)) {
        wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
        e->as.int_lit.val = 1;
        e->type = wasmicc_cx_type_prim(WASMICC_CX_BOOL);
        return e;
    }
    if (cx_match_kw(p, WASMICC_CPPKW_FALSE)) {
        wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
        e->as.int_lit.val = 0;
        e->type = wasmicc_cx_type_prim(WASMICC_CX_BOOL);
        return e;
    }
    if (cx_match_kw(p, WASMICC_CPPKW_NULLPTR)) {
        wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
        e->as.int_lit.val = 0;
        e->is_null_const = 1;
        e->type = wasmicc_cx_type_prim(WASMICC_CX_NULLPTR);
        return e;
    }
    if (cx_match_kw(p, WASMICC_CPPKW_THIS)) {
        return cx_this_expr(p, t->span);
    }
    if (cx_at_kw(p, WASMICC_CPPKW_THROW)) {
        cx_advance(p);
        cx_error_unsupported(p, CXFEAT_EXCEPTIONS, t->span);
        skip_operand(p);
        return cx_int_lit(p, 0, cx_unknown_type(p), t->span);
    }
    if (cx_at_kw(p, WASMICC_CPPKW_TYPEID) || cx_at_kw(p, WASMICC_CPPKW_DYNAMIC_CAST) || cx_at_kw(p, WASMICC_CPPKW_NOEXCEPT)) {
        const cx_feature feature = cx_at_kw(p, WASMICC_CPPKW_NOEXCEPT) ? CXFEAT_NOEXCEPT : CXFEAT_RTTI;
        size_t after;
        cx_advance(p);
        cx_error_unsupported(p, feature, t->span);
        if (cx_at_punct(p, WASMICC_CPPPUNCT_LT) && cx_skip_tmpl_angle_pos(p, p->pos, &after)) p->pos = after;
        if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) cx_skip_balanced_parens(p);
        return cx_int_lit(p, 0, cx_unknown_type(p), t->span);
    }
    if (cx_match_kw(p, WASMICC_CPPKW_STATIC_CAST) ||
        cx_match_kw(p, WASMICC_CPPKW_CONST_CAST) ||
        cx_match_kw(p, WASMICC_CPPKW_REINTERPRET_CAST)) {
        const wasmicc_cx_type *ty;
        wasmicc_cx_expr *arg;
        const ref_cast_kind kind = t->subkind == WASMICC_CPPKW_STATIC_CAST ? REFCAST_STATIC
            : t->subkind == WASMICC_CPPKW_CONST_CAST ? REFCAST_CONST : REFCAST_REINTERPRET;
        cx_expect_punct(p, WASMICC_CPPPUNCT_LT, "expected '<' before the type of the cast", "insert '<'");
        ty = parse_cast_type(p);
        cx_expect_punct(p, WASMICC_CPPPUNCT_GT, "expected '>' after the type of the cast", "insert '>'");
        cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '(' after '>'", "insert '('");
        arg = cx_parse_expr(p);
        cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
        if (ty != NULL && wasmicc_cx_type_is_ref(ty)) {
            return cast_to_ref(p, ty, arg, kind, t->span);
        }
        if (ty != NULL && cx_type_is_record(ty)) return cx_make_object(p, ty, &arg, 1u, CXINIT_DIRECT, t->span);
        return cast_to_value(p, ty, arg, kind, t->span);
    }
    if (cx_at_kw(p, WASMICC_CPPKW_TYPENAME) ||
        (cx_at_kw(p, WASMICC_CPPKW_DECLTYPE) && !cx_decltype_scope_at(p, p->pos, NULL))) {
        cx_decl_specs ds;
        cx_parse_decl_specs(p, &ds);
        return parse_temp_or_cast(p, ds.type, t->span);
    }
    if (is_simple_type_kw(t)) {
        cx_decl_specs ds;
        const size_t start = p->pos;
        cx_parse_decl_specs(p, &ds);
        if (p->pos > start + 1u) {
            cx_error_types(p, t->span, "only a type of one word can stand before '('", "write (%1)value or static_cast<%1>(value)", ds.type, NULL);
        }
        return parse_temp_or_cast(p, ds.type, t->span);
    }
    if (cx_match_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
        int saved_ita = p->in_tmpl_args;
        size_t expr_start = p->pos;
        size_t ell_pos = 0u, rparen_pos = 0u;
        if (find_fold(p, expr_start, &ell_pos, &rparen_pos)) {
            int is_unary_left = (ell_pos == expr_start);
            int is_unary_right = (ell_pos + 1u == rparen_pos);
            size_t op_pos = is_unary_left ? (ell_pos + 1u) : (ell_pos - 1u);
            size_t pat_start = 0u, pat_end = 0u, init_start = 0u, n = 0u;
            int has_init = (!is_unary_left && !is_unary_right);
            int fold_right = is_unary_right;
            int known = 1; /* the length of the pack */
            p->pending_gt = 0;
            if (is_unary_left) {
                pat_start = ell_pos + 2u; pat_end = rparen_pos; fold_right = 0;
                known = cx_find_pack_len_in_range(p, pat_start, pat_end, &n);
            } else if (is_unary_right) {
                pat_start = expr_start; pat_end = ell_pos - 1u; fold_right = 1;
                known = cx_find_pack_len_in_range(p, pat_start, pat_end, &n);
            } else {
                if (cx_find_pack_len_in_range(p, expr_start, ell_pos - 1u, &n)) {
                    fold_right = 1;
                    pat_start = expr_start; pat_end = ell_pos - 1u;
                    init_start = ell_pos + 2u;
                } else {
                    fold_right = 0;
                    init_start = expr_start;
                    pat_start = ell_pos + 2u; pat_end = rparen_pos;
                    (void)cx_find_pack_len_in_range(p, pat_start, pat_end, &n);
                }
            }
            p->in_tmpl_args = 0;
            if (n == 0u) {
                wasmicc_cx_expr *res;
                if (has_init) {
                    size_t init_end = (fold_right ? rparen_pos : (ell_pos - 1u));
                    size_t sc = p->count;
                    p->pos = init_start;
                    p->count = init_end;
                    res = cx_parse_assign(p);
                    p->count = sc;
                } else {
                    res = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
                    if (cx_punct_at(p, op_pos, WASMICC_CPPPUNCT_ANDAND) || is_kw_at(p, op_pos, WASMICC_CPPKW_ALT_AND)) {
                        res->as.int_lit.val = 1; res->type = wasmicc_cx_type_prim(WASMICC_CX_BOOL);
                    } else if (cx_punct_at(p, op_pos, WASMICC_CPPPUNCT_OROR) || is_kw_at(p, op_pos, WASMICC_CPPKW_ALT_OR)) {
                        res->as.int_lit.val = 0; res->type = wasmicc_cx_type_prim(WASMICC_CX_BOOL);
                    } else {
                        if (known && !cx_punct_at(p, op_pos, WASMICC_CPPPUNCT_COMMA)) {
                            cx_error_at(p, t->span, "a fold over an empty pack needs a first value for this operator", NULL);
                        }
                        res->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                        res = cx_make_cast(p, wasmicc_cx_type_prim(WASMICC_CX_VOID), res, t->span);
                    }
                }
                p->in_tmpl_args = saved_ita;
                p->pos = rparen_pos + 1u;
                return res;
            } else {
                wasmicc_cx_expr *acc = NULL, **elems;
                int saved_cur = p->pack_elem_cursor;
                size_t sc = p->count;
                size_t ei;
                if (has_init) {
                    size_t init_end = (fold_right ? rparen_pos : (ell_pos - 1u));
                    p->pos = init_start;
                    p->count = init_end;
                    acc = cx_parse_assign(p);
                    p->count = sc;
                }
                elems = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, n * sizeof(wasmicc_cx_expr *));
                for (ei = 0u; ei < n; ++ei) { /* in order, so that temporaries end in reverse order */
                    p->pack_elem_cursor = (int)ei;
                    p->pos = pat_start;
                    p->count = pat_end;
                    elems[ei] = cx_parse_assign(p);
                    p->count = sc;
                }
                for (ei = 0u; ei < n; ++ei) {
                    wasmicc_cx_expr *elem = elems[fold_right ? n - 1u - ei : ei];
                    if (acc == NULL) acc = elem;
                    else if (fold_right) acc = fold_two(p, op_pos, elem, acc, t->span);
                    else acc = fold_two(p, op_pos, acc, elem, t->span);
                }
                p->pack_elem_cursor = saved_cur;
                p->in_tmpl_args = saved_ita;
                p->pos = rparen_pos + 1u;
                return acc;
            }
        }
        p->pos = expr_start;
        p->in_tmpl_args = 0;
        {
            wasmicc_cx_expr *e = cx_parse_expr(p);
            p->in_tmpl_args = saved_ita;
            cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            e->in_parens = 1;
            return e;
        }
    }
    if (cx_operator_name_at(p, p->pos, &op)) return parse_operator_ref(p, op);
    {
        wasmicc_cx_expr *member = parse_class_member_ref(p);
        if (member != NULL) return member;
    }
    if (cx_at_punct(p, WASMICC_CPPPUNCT_COLONCOLON) || cx_at_kw(p, WASMICC_CPPKW_DECLTYPE) ||
        (t->kind == WASMICC_TOK_IDENT && cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
         cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_COLONCOLON)) {
        wasmicc_cx_sym *qsym = NULL;
        const wasmicc_cx_type *qet = NULL;
        int64_t qev = 0;
        int qiev = 0;
        size_t qend = 0u;
        int qgt = 0;
        cx_namespace *qns = NULL;
        cx_template_def *qftd = NULL;
        wasmicc_cx_targ_desc *qea = NULL;
        size_t qecnt = 0u;
        if (cx_resolve_qualified_mut_ex(p, p->pos, &qend, &qgt, &qsym, &qet, &qev, &qiev,
                                     &qns, &qftd, &qea, &qecnt)) {
            if (qsym != NULL && qsym->kind == WASMICC_CXSYM_GLOBAL) check_static_access(p, t->span);
            p->pos = qend;
            p->pending_gt = qgt;
            if (qiev) {
                wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
                e->as.int_lit.val = qev;
                e->type = qet;
                return e;
            }
            if (qsym != NULL && qsym->kind == WASMICC_CXSYM_TYPEDEF &&
                (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN) || cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE))) {
                return parse_temp_or_cast(p, qsym->type, t->span);
            }
            if (qsym != NULL && qsym->kind == WASMICC_CXSYM_ENUM_CONST && !qsym->is_tparam_nontype) {
                wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
                e->as.int_lit.val = qsym->enum_val;
                e->type = qsym->type;
                return e;
            }
            if (qsym == NULL && qftd != NULL && qftd->kind == CXTMPL_CLASS &&
                (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN) || cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE))) {
                return parse_deduced_object(p, qftd, t->span);
            }
            if ((qsym != NULL && qsym->kind == WASMICC_CXSYM_FUNC) || qftd != NULL) {
                const char *fn_name = qftd != NULL ? qftd->name : qsym->name;
                wasmicc_cx_sym **cands = NULL;
                size_t cnt = 0u, cap = 0u;
                wasmicc_cx_expr *oe = cx_alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, last_name_span(p, t->span));
                if (qns != NULL && qns->scope != NULL && fn_name != NULL) {
                    cx_collect_scope_cands_rec(qns->scope, fn_name, &cands, &cnt, &cap, p->arena, 0);
                }
                if (cnt == 0u && qsym != NULL && qsym->kind == WASMICC_CXSYM_FUNC) {
                    cx_add_cand_sym(&cands, &cnt, &cap, p->arena, qsym);
                }
                oe->as.overload_set.syms = cands;
                oe->as.overload_set.count = cnt;
                oe->as.overload_set.tmpl_cands = qftd;
                oe->as.overload_set.explicit_targs = qea;
                oe->as.overload_set.explicit_targ_count = qecnt;
                oe->as.overload_set.fn_name = fn_name;
                oe->as.overload_set.is_qualified = 1;
                oe->type = cnt > 0u ? cands[0]->type : NULL;
                return oe;
            }
            if (qsym != NULL) return variable_expr(p, qsym, t->span);
            p->pos = (size_t)(t - p->toks);
            p->pending_gt = 0;
        }
        if (t->kind == WASMICC_TOK_IDENT && cx_punct_at(p, p->pos + 1u, WASMICC_CPPPUNCT_COLONCOLON) &&
            !names_dependent(p, p->pos)) {
            return undeclared_expr(p, p->pos, t->span);
        }
    }
    if (t->kind == WASMICC_TOK_IDENT) {
        if (strcmp(t->text, "__builtin_va_start") == 0) {
            wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_VA_START, t->span);
            cx_advance(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
            e->as.va_op.ap = cx_parse_assign(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_COMMA, "expected ','", "insert ','");
            e->as.va_op.arg2 = cx_parse_assign(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            e->type = wasmicc_cx_type_prim(WASMICC_CX_VOID);
            return e;
        }
        if (strcmp(t->text, "__builtin_va_arg") == 0) {
            wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_VA_ARG, t->span);
            cx_advance(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
            e->as.va_op.ap = cx_parse_assign(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_COMMA, "expected ','", "insert ','");
            e->as.va_op.arg_type = cx_parse_typename(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            e->type = e->as.va_op.arg_type;
            return e;
        }
        if (strcmp(t->text, "__builtin_va_end") == 0) {
            wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_VA_END, t->span);
            cx_advance(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
            e->as.va_op.ap = cx_parse_assign(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            e->type = wasmicc_cx_type_prim(WASMICC_CX_VOID);
            return e;
        }
        if (strcmp(t->text, "__builtin_va_copy") == 0) {
            wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_VA_COPY, t->span);
            cx_advance(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
            e->as.va_op.ap = cx_parse_assign(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_COMMA, "expected ','", "insert ','");
            e->as.va_op.arg2 = cx_parse_assign(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            e->type = wasmicc_cx_type_prim(WASMICC_CX_VOID);
            return e;
        }
        if (strcmp(t->text, "__builtin_trap") == 0) {
            wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_BUILTIN_TRAP, t->span);
            cx_advance(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
            cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            e->type = wasmicc_cx_type_prim(WASMICC_CX_VOID);
            return e;
        }
        if (strcmp(t->text, "__builtin_wasm_memory_size") == 0 || strcmp(t->text, "__builtin_wasm_memory_grow") == 0) {
            const int grows = strcmp(t->text, "__builtin_wasm_memory_grow") == 0;
            wasmicc_cx_expr *e = cx_alloc_expr(
                p, grows ? WASMICC_CXEXPR_BUILTIN_MEM_GROW : WASMICC_CXEXPR_BUILTIN_MEM_SIZE, t->span);
            e->type = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
            cx_advance(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
            (void)cx_parse_assign(p); /* the memory, always 0 */
            if (grows) {
                cx_expect_punct(p, WASMICC_CPPPUNCT_COMMA, "expected ','", "insert ','");
                e->as.mem_op.len = cx_convert_arg(p, e->type, cx_parse_assign(p));
            }
            cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            return e;
        }
        if (strcmp(t->text, "__builtin_addressof") == 0) { /* & without an overloaded operator */
            wasmicc_cx_expr *obj;
            cx_advance(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
            obj = cx_parse_expr(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            if (!cx_is_lvalue_expr(obj)) cx_error_always(p, obj->span, "this value has no address", NULL);
            return cx_make_addr_of(p, obj, t->span);
        }
        if (strcmp(t->text, "__builtin_huge_val") == 0 || strcmp(t->text, "__builtin_inf") == 0) {
            wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_FLOAT_LIT, t->span);
            cx_advance(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
            cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            e->as.float_lit.val = bits_to_double(0x7ff0000000000000ULL);
            e->type = wasmicc_cx_type_prim(WASMICC_CX_DOUBLE);
            return e;
        }
        if (strcmp(t->text, "__builtin_huge_valf") == 0 || strcmp(t->text, "__builtin_inff") == 0) {
            wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_FLOAT_LIT, t->span);
            cx_advance(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
            cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            e->as.float_lit.val = bits_to_double(0x7ff0000000000000ULL);
            e->type = wasmicc_cx_type_prim(WASMICC_CX_FLOAT);
            return e;
        }
        if (strcmp(t->text, "__builtin_nanf") == 0 || strcmp(t->text, "__builtin_nan") == 0 ||
            strcmp(t->text, "__builtin_nansf") == 0 || strcmp(t->text, "__builtin_nans") == 0) {
            int is_s = strncmp(t->text, "__builtin_nans", 14u) == 0;
            int is_f = t->text[is_s ? 14u : 13u] == 'f';
            wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_FLOAT_LIT, t->span);
            cx_advance(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
            if (!cx_at_punct(p, WASMICC_CPPPUNCT_RPAREN)) (void)cx_parse_expr(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            e->as.float_lit.val = bits_to_double(is_s ? 0x7ff4000000000000ULL : 0x7ff8000000000000ULL);
            e->type = wasmicc_cx_type_prim(is_f ? WASMICC_CX_FLOAT : WASMICC_CX_DOUBLE);
            return e;
        }
        if (strcmp(t->text, "__builtin_offsetof") == 0) {
            const wasmicc_cx_type *ty;
            uint64_t off = 0u;
            wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
            cx_advance(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
            ty = cx_parse_typename(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_COMMA, "expected ','", "insert ','");
            while (cx_peek(p)->kind == WASMICC_TOK_IDENT) {
                const char *fn = cx_advance(p)->text;
                const wasmicc_c_field *cf = ty != NULL ? wasmicc_c_type_find_field(ty->c_type, fn) : NULL;
                if (cf != NULL) {
                    off += cf->offset;
                    ty = wasmicc_cx_find_field_type(ty, fn);
                }
                if (!cx_match_punct(p, WASMICC_CPPPUNCT_DOT)) break;
            }
            cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            e->as.int_lit.val = (int64_t)off;
            e->type = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
            return e;
        }
        {
            wasmicc_cx_expr *trait = cx_parse_type_trait(p);
            if (trait != NULL) return trait;
        }
        if (strcmp(t->text, "__func__") == 0) {
            cx_advance(p);
            return parse_func_name(p, t->span);
        }

        cx_advance(p);
        {
            cx_template_def *top_td = cx_lookup_template(p, t->text);
            wasmicc_cx_expr *var = parse_var_template_id(p, top_td, t->span);
            if (var != NULL) return var;
            if (top_td != NULL && (top_td->kind == CXTMPL_CLASS || top_td->kind == CXTMPL_ALIAS) &&
                cx_at_punct(p, WASMICC_CPPPUNCT_LT)) {
                const wasmicc_cx_type *tty = cx_parse_and_instantiate_tmpl_type(p, top_td, t->span);
                while (tty != NULL && cx_match_punct(p, WASMICC_CPPPUNCT_COLONCOLON)) {
                    (void)cx_match_kw(p, WASMICC_CPPKW_TEMPLATE);
                    if (cx_peek(p)->kind != WASMICC_TOK_IDENT) break;
                    (void)cx_require_class(p, tty, t->span);
                    {
                        const char *mname = cx_advance(p)->text;
                        if (tty->kind == WASMICC_CX_ENUM) {
                            size_t ek;
                            for (ek = 0u; ek < tty->enum_count; ++ek) {
                                if (strcmp(tty->enum_names[ek], mname) == 0) {
                                    wasmicc_cx_expr *ev = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
                                    ev->as.int_lit.val = tty->enum_vals[ek];
                                    ev->type = tty;
                                    return ev;
                                }
                            }
                            break;
                        }
                        if (tty->cls != NULL && cx_at_punct(p, WASMICC_CPPPUNCT_LT)) {
                            var = parse_var_template_id(p, cx_find_class_member_template(tty, mname), t->span);
                            if (var != NULL) return var;
                        }
                        if (tty->cls != NULL) {
                            const wasmicc_cx_type *owner = NULL;
                            wasmicc_cx_access comb_acc = WASMICC_CXACC_PUBLIC;
                            const wasmicc_cx_member *cm = cx_find_member_in_hierarchy(tty, mname, -1, &owner, &comb_acc);
                            if (cm != NULL) {
                                cx_check_member_access_combined(p, tty, owner, cm, comb_acc, t->span);
                                if (cm->kind == WASMICC_CXMEM_TYPEDEF && cm->type != NULL) {
                                    tty = cm->type;
                                    continue;
                                }
                                if (cm->kind == WASMICC_CXMEM_STATIC_VAR && cm->sym != NULL) {
                                    wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                                    cx_use_fn(p, cm->sym, t->span);
                                    e->as.ident.sym = cm->sym;
                                    e->type = cm->sym->type;
                                    if (cm->sym->type != NULL && wasmicc_cx_type_is_ref(cm->sym->type)) {
                                        wasmicc_cx_expr *d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, t->span);
                                        d->as.unary.op = WASMICC_CUNOP_DEREF;
                                        d->as.unary.operand = e;
                                        d->type = cm->sym->type->pointee;
                                        return d;
                                    }
                                    return e;
                                }
                            }
                        }
                        break;
                    }
                }
                if (tty != NULL && (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN) || cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE))) {
                    return parse_temp_or_cast(p, tty, t->span);
                }
                if (tty != NULL && !cx_type_is_dependent(tty)) {
                    if (cx_peek_n(p, -1)->kind == WASMICC_TOK_IDENT) cx_error_no_member(p, tty, cx_peek_n(p, -1)->text, cx_peek_n(p, -1)->span);
                    else cx_error_types(p, t->span, "'%1' is a type, but a value is needed here", NULL, tty, NULL);
                    return cx_int_lit(p, 0, p->soft_mode == CXSOFT_NONE ? cx_unknown_type(p) : wasmicc_cx_type_prim(WASMICC_CX_INT), t->span);
                }
            }
            if (top_td != NULL && top_td->kind == CXTMPL_CLASS && cx_lookup_sym(p, t->text) == NULL &&
                (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN) || cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE))) {
                return parse_deduced_object(p, top_td, t->span);
            }
            if (top_td == NULL && p->cur_class != NULL) {
                cx_template_def *mtd = cx_find_class_member_template(p->cur_class, t->text);
                if (mtd != NULL) top_td = mtd;
            }
            if (top_td != NULL && top_td->kind == CXTMPL_FUNC) top_td = cx_visible_tmpls(p, top_td);
            if (top_td != NULL && top_td->kind == CXTMPL_FUNC && cx_at_punct(p, WASMICC_CPPPUNCT_LT)) {
                wasmicc_cx_targ_desc *ea = NULL;
                size_t ecnt = 0u;
                wasmicc_cx_expr *oe = cx_alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, t->span);
                cx_parse_tmpl_arg_list(p, top_td->next_overload == NULL ? top_td : NULL, &ea, &ecnt, t->span);
                oe->as.overload_set.tmpl_cands = top_td;
                oe->as.overload_set.explicit_targs = ea;
                oe->as.overload_set.explicit_targ_count = ecnt;
                oe->as.overload_set.fn_name = t->text;
                if (top_td->enclosing_class != NULL && p->cur_this_sym != NULL) {
                    wasmicc_cx_expr *th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                    th->as.ident.sym = p->cur_this_sym;
                    th->type = p->cur_this_sym->type;
                    oe->as.overload_set.bound_this = th;
                    oe->as.overload_set.obj_type = p->cur_class;
                    oe->as.overload_set.obj_is_lval = 1;
                }
                return oe;
            }
        }
        return cx_name_expr(p, t->text, t->span);
    }

    if (cx_match_punct(p, WASMICC_CPPPUNCT_LBRACKET)) {
        cx_captures caps;
        size_t ci_k, params_lparen = 0u, bs = 0u, be = 0u;
        const wasmicc_cx_type **ptys = NULL;
        const char **pnames = NULL;
        wasmicc_span *pspans = NULL;
        wasmicc_cx_expr **pdargs = NULL;
        size_t pcnt = 0u, pcap = 0u, auto_cnt = 0u;
        cx_tparam *auto_params = NULL;
        int is_var = 0, is_mutable = 0, has_ret = 0;
        const wasmicc_cx_type *ret_ty = wasmicc_cx_type_prim(WASMICC_CX_VOID);
        wasmicc_cx_type *closure_ty;
        const char *lam_tag;
        wasmicc_c_field *c_fields = NULL;
        const wasmicc_cx_type **f_cx = NULL;

        cx_parse_captures(p, &caps);
        if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
            params_lparen = p->pos;
            auto_cnt = name_auto_params(p, p->pos, &auto_params);
            if (auto_cnt > 0u) {
                cx_skip_balanced_parens(p);
            } else {
                cx_advance(p); /* '(' */
                while (!cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_RPAREN)) {
                    cx_decl_specs pds;
                    cx_declarator pdecl;
                    const wasmicc_cx_type *pty;
                    wasmicc_cx_expr *darg = NULL;
                    if (cx_match_punct(p, WASMICC_CPPPUNCT_ELLIPSIS)) { is_var = 1; break; }
                    cx_parse_decl_specs(p, &pds);
                    pty = cx_parse_declarator(p, pds.type, 1, &pdecl);
                    if (pty != NULL && pty->kind == WASMICC_CX_ARRAY) pty = wasmicc_cx_type_ptr(p->arena, pty->elem);
                    else if (pty != NULL && pty->kind == WASMICC_CX_FUNC) pty = wasmicc_cx_type_ptr(p->arena, pty);
                    if (cx_match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) darg = cx_parse_assign(p);
                    if (pcnt == pcap) {
                        size_t nc = pcap == 0u ? 4u : pcap * 2u;
                        const wasmicc_cx_type **nt = (const wasmicc_cx_type **)wasmicc_arena_alloc(p->arena, nc * sizeof(const wasmicc_cx_type *));
                        const char **nn = (const char **)wasmicc_arena_alloc(p->arena, nc * sizeof(const char *));
                        wasmicc_span *ns = (wasmicc_span *)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_span));
                        wasmicc_cx_expr **nd = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_expr *));
                        if (pcnt > 0u) {
                            memcpy(nt, ptys, pcnt * sizeof(const wasmicc_cx_type *));
                            memcpy(nn, pnames, pcnt * sizeof(const char *));
                            memcpy(ns, pspans, pcnt * sizeof(wasmicc_span));
                            memcpy(nd, pdargs, pcnt * sizeof(wasmicc_cx_expr *));
                        }
                        ptys = nt; pnames = nn; pspans = ns; pdargs = nd; pcap = nc;
                    }
                    ptys[pcnt] = pty; pnames[pcnt] = pdecl.name; pspans[pcnt] = pdecl.span; pdargs[pcnt] = darg;
                    pcnt++;
                    if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
                }
                cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
                pcnt = check_params(p, params_lparen + 1u, ptys, pnames, pspans, pcnt);
            }
        }
        for (;;) {
            if (cx_match_kw(p, WASMICC_CPPKW_MUTABLE)) is_mutable = 1;
            else if (!cx_match_kw(p, WASMICC_CPPKW_CONSTEXPR)) break;
        }
        if (cx_match_kw(p, WASMICC_CPPKW_NOEXCEPT)) {
            if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) cx_skip_balanced_parens(p);
        }
        if (auto_cnt > 0u) {
            while (!cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) cx_advance(p);
        } else if (cx_match_punct(p, WASMICC_CPPPUNCT_ARROW)) {
            ret_ty = cx_parse_typename(p);
            has_ret = 1;
        }
        cx_skip_braced_range(p, &bs, &be);

        cx_check_capture_params(p, &caps, params_lparen);
        cx_add_default_captures(p, &caps, params_lparen, bs, be);

        lam_tag = cx_fmt_temp_name(p, "__lambda_", p->temp_counter++);
        closure_ty = wasmicc_cx_type_record(p->arena, lam_tag, 0);
        {
            wasmicc_cx_class_info *ci = (wasmicc_cx_class_info *)wasmicc_arena_calloc(
                p->arena, 1u, sizeof(wasmicc_cx_class_info));
            ci->is_class = 1;
            ci->is_lambda = 1;
            ci->is_captureless_lambda = (caps.count == 0u);
            ci->ns_count = 1u;
            ci->ns_parts = (const char **)wasmicc_arena_alloc(p->arena, sizeof(const char *));
            ci->ns_parts[0] = lam_tag;
            closure_ty->cls = ci;
        }
        if (caps.count > 0u) {
            c_fields = (wasmicc_c_field *)wasmicc_arena_calloc(p->arena, caps.count, sizeof(wasmicc_c_field));
            f_cx = (const wasmicc_cx_type **)wasmicc_arena_alloc(p->arena, caps.count * sizeof(const wasmicc_cx_type *));
            for (ci_k = 0u; ci_k < caps.count; ++ci_k) {
                const wasmicc_cx_type *ft = caps.v[ci_k].type;
                wasmicc_cx_member *fm = cx_add_class_member(p, closure_ty->cls);
                c_fields[ci_k].name = caps.v[ci_k].name;
                c_fields[ci_k].type = ft->c_type != NULL ? ft->c_type : wasmicc_c_type_prim(WASMICC_CTYPE_INT);
                f_cx[ci_k] = ft;
                fm->kind = WASMICC_CXMEM_FIELD; fm->access = WASMICC_CXACC_PUBLIC;
                fm->name = caps.v[ci_k].name; fm->type = ft;
            }
        }
        wasmicc_cx_type_layout_record(p->arena, closure_ty, c_fields, f_cx, caps.count);
        cx_ensure_implicit_dtor(p, closure_ty, t->span);
        cx_ensure_implicit_ctor(p, closure_ty, t->span);
        cx_ensure_implicit_special_members(p, closure_ty, t->span);
        cx_populate_implicit_dtor_body(p, closure_ty, t->span);

        if (auto_cnt > 0u) {
            cx_template_def *mtd = (cx_template_def *)wasmicc_arena_calloc(p->arena, 1u, sizeof(cx_template_def));
            wasmicc_cx_member *cm;
            mtd->kind = CXTMPL_FUNC; mtd->name = "operator()"; mtd->params = auto_params; mtd->param_count = auto_cnt;
            mtd->def_ns = p->cur_ns; mtd->def_scope = p->scope; mtd->enclosing_class = closure_ty;
            mtd->decl_start = params_lparen; mtd->spec_start = bs; mtd->spec_end = be; mtd->has_body = 1;
            mtd->is_generic_lambda = 1; mtd->lambda_is_const = !is_mutable; mtd->span = t->span;
            cm = cx_add_class_member(p, closure_ty->cls);
            cm->kind = WASMICC_CXMEM_TEMPLATE; cm->access = WASMICC_CXACC_PUBLIC;
            cm->name = "operator()"; cm->tmpl_def = mtd;
        } else {
            int is_cm = !is_mutable;
            const wasmicc_cx_type *rt = is_cm ? wasmicc_cx_type_qual(p->arena, closure_ty, 1, 0) : closure_ty;
            const wasmicc_cx_type *this_pt = wasmicc_cx_type_ptr(p->arena, rt);
            const wasmicc_cx_type *u_fty = wasmicc_cx_type_func(p->arena, ret_ty, ptys, pcnt, is_var);
            const wasmicc_cx_type **c_ptys = (const wasmicc_cx_type **)wasmicc_arena_alloc(
                p->arena, (pcnt + 1u) * sizeof(const wasmicc_cx_type *));
            const wasmicc_cx_type *c_fty;
            wasmicc_cx_sym *msym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
            wasmicc_cx_member *cm;
            size_t k;
            c_ptys[0] = this_pt;
            for (k = 0u; k < pcnt; ++k) c_ptys[k + 1u] = ptys[k];
            c_fty = wasmicc_cx_type_func(p->arena, ret_ty, c_ptys, pcnt + 1u, is_var);
            msym->name = "operator()";
            msym->mangled_name = wasmicc_cx_mangle_method(
                p->arena, closure_ty->cls->ns_parts, closure_ty->cls->ns_count, is_cm, 0, "operator()", u_fty);
            msym->type = c_fty; msym->kind = WASMICC_CXSYM_FUNC; msym->span = t->span;
            msym->is_inline = 1; msym->is_member_func = 1; msym->is_const_method = is_cm;
            msym->default_args = pdargs; msym->default_arg_count = pcnt;
            cm = cx_add_class_member(p, closure_ty->cls);
            cm->kind = WASMICC_CXMEM_METHOD; cm->access = WASMICC_CXACC_PUBLIC;
            cm->name = "operator()"; cm->type = u_fty; cm->sym = msym;
            cm->is_const_method = is_cm; cm->is_auto_ret = !has_ret;
            cm->body_start = bs; cm->body_end = be;
            cm->param_names = pnames; cm->param_count = pcnt;
            cx_parse_method_body(p, closure_ty, cm, NULL);
        }

        {
            wasmicc_cx_expr **vals = (wasmicc_cx_expr **)wasmicc_arena_calloc(
                p->arena, caps.count + 1u, sizeof(wasmicc_cx_expr *));
            for (ci_k = 0u; ci_k < caps.count; ++ci_k) vals[ci_k] = caps.v[ci_k].value;
            return cx_make_object(p, closure_ty, vals, caps.count, CXINIT_LIST, t->span);
        }
    }

    if (t->kind == WASMICC_TOK_KEYWORD && t->subkind == WASMICC_CPPKW_ELSE) {
        cx_error_at(p, t->span, "'else' without an 'if' before it", NULL);
    } else {
        cx_error_at(p, t->span, "expected a value", NULL);
    }
    return cx_int_lit(p, 0, cx_unknown_type(p), t->span);
}

/* Reports a call through a pointer whose number of arguments is wrong. */
static void check_arg_count(cx_parser *p, const wasmicc_cx_type *fty, size_t acnt, wasmicc_span sp)
{
    if (acnt >= fty->param_count && (acnt == fty->param_count || fty->is_variadic)) return;
    cx_error_with(p, sp, fty->param_count == 1u ? "this function needs 1 argument, not %2" : "this function needs %1 arguments, not %2",
                  NULL, cx_number_text(p, (uint32_t)fty->param_count), cx_number_text(p, (uint32_t)acnt), NULL);
}

static wasmicc_cx_expr *emit_memptr_call_expr(
    cx_parser *p, wasmicc_cx_expr *obj_ptr, const wasmicc_cx_type *obj_ty, wasmicc_cx_expr *memptr_expr,
    wasmicc_cx_expr **raw_args, size_t acnt, wasmicc_span sp)
{
    const wasmicc_cx_type *mp_ty = memptr_expr->type;
    const wasmicc_cx_type *fty = (mp_ty != NULL && mp_ty->pointee != NULL) ? mp_ty->pointee : NULL;
    const wasmicc_cx_type *owner = (mp_ty != NULL) ? mp_ty->owner_class : NULL;
    const wasmicc_cx_type *this_pt = wasmicc_cx_type_ptr(
        p->arena, owner != NULL ? owner : wasmicc_cx_type_prim(WASMICC_CX_VOID));
    const wasmicc_cx_type *vp = wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID));
    const wasmicc_cx_type *vpp = wasmicc_cx_type_ptr(p->arena, vp);
    const wasmicc_cx_type *vppp = wasmicc_cx_type_ptr(p->arena, vpp);
    const wasmicc_cx_type *ul = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
    const wasmicc_cx_type **c_ptys;
    const wasmicc_cx_type *c_fty, *c_fpt;
    wasmicc_cx_sym *th_sym, *mp_sym;
    wasmicc_cx_stmt *vd_th, *vd_mp;
    wasmicc_cx_expr *th_id, *mp_id, *one, *is_virt, *vslot_e, *vptr_d, *vfn_raw, *vfn, *nfn, *fn_sel, *call, *se;
    wasmicc_cx_expr **cargs;
    wasmicc_cx_stmt **bstmts;
    size_t pcnt, k;
    if (fty != NULL && fty->kind == WASMICC_CX_FUNC) {
        check_arg_count(p, fty, acnt, sp);
        if (obj_ty != NULL && obj_ty->is_const && !fty->is_const) {
            cx_error_always(p, sp, "this member function can change its object, but the object is const", NULL);
        }
    }
    if (fty != NULL && fty->unqual_self != NULL) fty = fty->unqual_self;
    pcnt = (fty != NULL && fty->kind == WASMICC_CX_FUNC) ? fty->param_count : acnt;
    c_ptys = (const wasmicc_cx_type **)wasmicc_arena_alloc(p->arena, (pcnt + 1u) * sizeof(const wasmicc_cx_type *));
    c_ptys[0] = this_pt;
    for (k = 0u; k < pcnt; ++k) {
        c_ptys[k + 1u] = (fty != NULL && fty->kind == WASMICC_CX_FUNC) ? fty->params[k] : raw_args[k]->type;
    }
    c_fty = wasmicc_cx_type_func(
        p->arena, (fty != NULL && fty->ret != NULL) ? fty->ret : wasmicc_cx_type_prim(WASMICC_CX_VOID),
        c_ptys, pcnt + 1u, (fty != NULL && fty->is_variadic));
    c_fpt = wasmicc_cx_type_ptr(p->arena, c_fty);

    th_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    th_sym->name = cx_fmt_temp_name(p, "_mthis", p->temp_counter++);
    th_sym->mangled_name = th_sym->name;
    th_sym->type = this_pt;
    th_sym->kind = WASMICC_CXSYM_LOCAL;
    vd_th = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
    vd_th->as.var_decl.sym = th_sym;
    vd_th->as.var_decl.init = cx_make_cast(p, this_pt, obj_ptr, sp);

    mp_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    mp_sym->name = cx_fmt_temp_name(p, "_mpf", p->temp_counter++);
    mp_sym->mangled_name = mp_sym->name;
    mp_sym->type = ul;
    mp_sym->kind = WASMICC_CXSYM_LOCAL;
    vd_mp = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
    vd_mp->as.var_decl.sym = mp_sym;
    vd_mp->as.var_decl.init = cx_make_cast(p, ul, memptr_expr, sp);

    th_id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    th_id->as.ident.sym = th_sym; th_id->type = this_pt;
    mp_id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    mp_id->as.ident.sym = mp_sym; mp_id->type = ul;
    one = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
    one->as.int_lit.val = 1; one->type = ul;
    is_virt = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
    is_virt->as.binary.op = WASMICC_CBIN_BITAND; is_virt->as.binary.lhs = mp_id; is_virt->as.binary.rhs = one;
    is_virt->type = ul;
    vslot_e = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
    vslot_e->as.binary.op = WASMICC_CBIN_SHR; vslot_e->as.binary.lhs = mp_id; vslot_e->as.binary.rhs = one;
    vslot_e->type = ul;
    vptr_d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
    vptr_d->as.unary.op = WASMICC_CUNOP_DEREF;
    vptr_d->as.unary.operand = cx_make_cast(p, vppp, th_id, sp);
    vptr_d->type = vpp;
    vfn_raw = cx_alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
    vfn_raw->as.index_op.base = vptr_d; vfn_raw->as.index_op.index = vslot_e; vfn_raw->type = vp;
    vfn = cx_alloc_expr(p, WASMICC_CXEXPR_CAST, sp);
    vfn->as.cast.target_type = c_fpt; vfn->as.cast.expr = vfn_raw; vfn->type = c_fpt;
    nfn = cx_alloc_expr(p, WASMICC_CXEXPR_CAST, sp);
    nfn->as.cast.target_type = c_fpt; nfn->as.cast.expr = vslot_e; nfn->type = c_fpt;
    fn_sel = cx_alloc_expr(p, WASMICC_CXEXPR_TERNARY, sp);
    fn_sel->as.ternary.cond = is_virt; fn_sel->as.ternary.then_expr = vfn; fn_sel->as.ternary.else_expr = nfn;
    fn_sel->type = c_fpt;

    cargs = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, (acnt + 1u) * sizeof(wasmicc_cx_expr *));
    cargs[0] = th_id;
    for (k = 0u; k < acnt; ++k) {
        const wasmicc_cx_type *pt = (fty != NULL && fty->kind == WASMICC_CX_FUNC && k < fty->param_count)
            ? fty->params[k] : NULL;
        cargs[k + 1u] = cx_convert_arg(p, pt, raw_args[k]);
        if (pt != NULL) cx_check_assign_types(p, pt, cargs[k + 1u], raw_args[k]->span);
    }
    call = cx_alloc_expr(p, WASMICC_CXEXPR_CALL, sp);
    call->as.call.callee = fn_sel;
    call->as.call.args = cargs;
    call->as.call.arg_count = acnt + 1u;
    call->type = c_fty->ret;

    bstmts = (wasmicc_cx_stmt **)wasmicc_arena_alloc(p->arena, 2u * sizeof(wasmicc_cx_stmt *));
    bstmts[0] = vd_th;
    bstmts[1] = vd_mp;
    se = cx_alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
    se->as.stmt_expr.stmts = bstmts; se->as.stmt_expr.count = 2u; se->as.stmt_expr.value = call;
    se->type = call->type;
    return cx_finish_call(p, se);
}

/* Parses { ... } as an untyped list of values. */
static wasmicc_cx_expr *parse_braced_list(cx_parser *p)
{
    wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_BRACED_INIT, cx_advance(p)->span);
    cx_parse_arg_list(p, WASMICC_CPPPUNCT_RBRACE, &e->as.braced_init.elems, &e->as.braced_init.elem_count);
    return e;
}

void cx_parse_arg_list(
    cx_parser *p, wasmicc_cpp_punct_id close_p,
    wasmicc_cx_expr ***out_args, size_t *out_cnt)
{
    wasmicc_cx_expr **raw_args = NULL;
    size_t acnt = 0u, acap = 0u;
    while (!cx_at_eof(p) && !cx_at_punct(p, close_p)) {
        size_t arg_start = p->pos;
        size_t a_scan = arg_start, a_ell_pos = 0u;
        int a_pd = 0, a_has_ell = 0;
        wasmicc_cx_expr *ra;
        while (a_scan < p->count && p->toks[a_scan].kind != WASMICC_TOK_EOF) {
            const wasmicc_tok *atk = &p->toks[a_scan];
            size_t after_targs;
            if (atk->kind == WASMICC_TOK_IDENT && p->toks[a_scan + 1u].kind == WASMICC_TOK_PUNCT &&
                p->toks[a_scan + 1u].subkind == WASMICC_CPPPUNCT_LT &&
                (cx_lookup_sym(p, atk->text) == NULL || cx_lookup_template(p, atk->text) != NULL) &&
                cx_skip_tmpl_angle_pos(p, a_scan + 1u, &after_targs)) {
                a_scan = after_targs;
                continue;
            }
            if (a_pd == 0 && atk->kind == WASMICC_TOK_PUNCT &&
                (atk->subkind == WASMICC_CPPPUNCT_COMMA || atk->subkind == close_p)) {
                break;
            }
            if (atk->kind == WASMICC_TOK_PUNCT) {
                if (atk->subkind == WASMICC_CPPPUNCT_LPAREN ||
                    atk->subkind == WASMICC_CPPPUNCT_LBRACKET ||
                    atk->subkind == WASMICC_CPPPUNCT_LBRACE) {
                    a_pd++;
                } else if ((atk->subkind == WASMICC_CPPPUNCT_RPAREN ||
                            atk->subkind == WASMICC_CPPPUNCT_RBRACKET ||
                            atk->subkind == WASMICC_CPPPUNCT_RBRACE) && a_pd > 0) {
                    a_pd--;
                } else if (a_pd == 0 && atk->subkind == WASMICC_CPPPUNCT_ELLIPSIS && !after_sizeof(p, a_scan)) {
                    a_has_ell = 1;
                    a_ell_pos = a_scan;
                }
            }
            a_scan++;
        }
        if (a_has_ell) {
            size_t n = 0u, ei;
            int saved_cur = p->pack_elem_cursor;
            size_t sc = p->count;
            if (cx_find_pack_len_in_range(p, arg_start, a_ell_pos, &n)) {
                for (ei = 0u; ei < n; ++ei) {
                    wasmicc_cx_expr *er;
                    p->pos = arg_start;
                    p->count = a_ell_pos;
                    p->pack_elem_cursor = (int)ei;
                    er = parse_init_value(p);
                    p->count = sc;
                    if (acnt == acap) {
                        size_t nc = acap == 0u ? 8u : acap * 2u;
                        wasmicc_cx_expr **na = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_expr *));
                        if (acnt > 0u) memcpy(na, raw_args, acnt * sizeof(wasmicc_cx_expr *));
                        raw_args = na; acap = nc;
                    }
                    raw_args[acnt++] = er;
                }
                p->pack_elem_cursor = saved_cur;
                p->pos = a_ell_pos + 1u;
                if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
                continue;
            }
        }
        ra = parse_init_value(p);
        if (acnt == acap) {
            size_t nc = acap == 0u ? 8u : acap * 2u;
            wasmicc_cx_expr **na = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_expr *));
            if (acnt > 0u) memcpy(na, raw_args, acnt * sizeof(wasmicc_cx_expr *));
            raw_args = na; acap = nc;
        }
        raw_args[acnt++] = ra;
        if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
    }
    cx_expect_punct(p, close_p,
                 close_p == WASMICC_CPPPUNCT_RBRACE ? "expected '}'" : "expected ')'",
                 close_p == WASMICC_CPPPUNCT_RBRACE ? "insert '}'" : "insert ')'");
    *out_args = raw_args;
    *out_cnt = acnt;
}

/* Gives e, a class value that is not an lvalue, an address, so that its members can be used as objects. */
wasmicc_cx_expr *cx_object_of_rvalue(cx_parser *p, wasmicc_cx_expr *e, wasmicc_span sp)
{
    const wasmicc_cx_type *ref = wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_qual(p->arena, e->type, 1, 0));
    wasmicc_cx_expr *d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
    d->as.unary.op = WASMICC_CUNOP_DEREF;
    d->as.unary.operand = cx_make_cast(p, wasmicc_cx_type_ptr(p->arena, e->type), cx_bind_ref_arg(p, ref, e, sp), sp);
    d->type = e->type;
    return d;
}

/* The address of the object that a member function is called on. */
static wasmicc_cx_expr *object_pointer(
    cx_parser *p, wasmicc_cx_expr *e, int is_arrow, const wasmicc_cx_type *rec, wasmicc_span sp)
{
    if (is_arrow) return cx_decay(p, e);
    if (cx_is_lvalue_expr(e)) return cx_make_addr_of(p, e, sp);
    return cx_bind_ref_arg(p, wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_qual(p->arena, rec, 1, 0)), e, sp);
}

/* Completes the class that a pointer points to, as steps of that size need it. */
static void complete_pointee(cx_parser *p, const wasmicc_cx_expr *e, wasmicc_span sp)
{
    if (e->type != NULL && e->type->kind == WASMICC_CX_PTR) cx_complete_class(p, e->type->pointee, sp);
}

/* The operator whose token is at sp, just before the current one. */
static const char *op_text(const cx_parser *p, wasmicc_span sp)
{
    size_t k, left = 4096u;
    for (k = p->pos < p->total ? p->pos + 1u : p->total; k > 0u && left > 0u; --k, --left) {
        const wasmicc_tok *t = &p->toks[k - 1u];
        if (t->span.offset == sp.offset && t->span.file_id == sp.file_id) {
            return wasmicc_arena_strndup(p->arena, t->text, t->text_len);
        }
    }
    return "?";
}

/* Reports an operand that the built-in ++ and -- cannot change. */
static void check_step(cx_parser *p, const wasmicc_cx_expr *e, wasmicc_span sp)
{
    if (e->type == NULL || cx_type_is_dependent(e->type)) return;
    complete_pointee(p, e, sp);
    if (e->type->kind == WASMICC_CX_ENUM || e->type->kind == WASMICC_CX_BOOL ||
        !(wasmicc_cx_type_is_arith(e->type) || e->type->kind == WASMICC_CX_PTR)) {
        cx_error_operands(p, sp, op_text(p, sp), e->type, NULL);
    } else if (e->type->is_const) {
        cx_error_const(p, e, e->span);
    } else if (!cx_check_pointee_size(p, e->type, sp)) {
        return;
    } else if (!cx_is_lvalue_expr(e)) {
        cx_error_with(p, sp, "'%1' needs a variable, not a value", NULL, op_text(p, sp), NULL, NULL);
    }
}

/* The type of a value that no rule gives one. */
static const wasmicc_cx_type *no_type(const cx_parser *p)
{
    return p->soft_mode == CXSOFT_NONE ? cx_unknown_type(p) : wasmicc_cx_type_prim(WASMICC_CX_INT);
}

/* Says whether an earlier error left one of these values unknown. */
static int any_unknown(wasmicc_cx_expr *const *args, size_t acnt)
{
    size_t k;
    for (k = 0u; k < acnt; ++k) {
        if (args[k]->type != NULL && args[k]->type->kind == WASMICC_CX_TPARAM && args[k]->type->tparam_idx < 0) return 1;
    }
    return 0;
}

static wasmicc_cx_expr *parse_postfix(cx_parser *p)
{
    wasmicc_cx_expr *e = parse_primary(p);
    for (;;) {
        wasmicc_span sp = cx_peek(p)->span;
        cx_complete_class(p, e->type, sp);
        if (cx_match_punct(p, WASMICC_CPPPUNCT_LBRACKET)) {
            wasmicc_cx_expr *idx = cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE) ? parse_braced_list(p) : cx_parse_expr(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACKET, "expected ']'", "insert ']'");
            if (e->type != NULL && (e->type->kind == WASMICC_CX_STRUCT || e->type->kind == WASMICC_CX_UNION)) {
                wasmicc_cx_expr *op_args[2] = { e, idx };
                wasmicc_cx_expr *res = cx_try_overloaded_op(p, "operator[]", op_args, 2u, sp);
                if (res != NULL) { e = res; continue; }
            }
            {
                wasmicc_cx_expr *n = cx_alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
                const wasmicc_cx_type *bt;
                e = cx_scalar_operand(p, e, NULL, sp);
                idx = cx_scalar_operand(p, idx, NULL, sp);
                if (wasmicc_cx_type_is_int(e->type)) { /* 2[a] means a[2] */
                    wasmicc_cx_expr *swap = e;
                    e = idx;
                    idx = swap;
                }
                bt = wasmicc_cx_type_decay(p->arena, e->type);
                complete_pointee(p, e, sp);
                if (bt != NULL && idx->type != NULL && !cx_type_is_dependent(bt) && !cx_type_is_dependent(idx->type) &&
                    (bt->kind != WASMICC_CX_PTR || !wasmicc_cx_type_is_int(idx->type))) {
                    if (bt->kind != WASMICC_CX_PTR) cx_error_types(p, sp, "'[]' needs an array or pointer, not '%1'", NULL, bt, NULL);
                    else cx_error_types(p, idx->span, "an index must be an integer, not '%1'", NULL, idx->type, NULL);
                } else if (bt != NULL && !cx_type_is_dependent(bt)) {
                    (void)cx_check_pointee_size(p, bt, sp);
                }
                n->as.index_op.base = e;
                n->as.index_op.index = idx;
                n->type = (bt != NULL && bt->kind == WASMICC_CX_PTR && bt->pointee != NULL)
                    ? bt->pointee : no_type(p);
                e = n;
            }
        } else if (cx_match_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
            wasmicc_cx_expr **raw_args = NULL;
            size_t acnt = 0u;
            cx_parse_arg_list(p, WASMICC_CPPPUNCT_RPAREN, &raw_args, &acnt);

            if (e->kind == WASMICC_CXEXPR_OVERLOAD_SET) {
                if (e->as.overload_set.memptr_expr != NULL) {
                    e = emit_memptr_call_expr(
                        p, e->as.overload_set.bound_this, e->as.overload_set.obj_type,
                        e->as.overload_set.memptr_expr, raw_args, acnt, sp);
                    continue;
                }
                {
                    wasmicc_cx_sym **cands = e->as.overload_set.syms;
                    size_t cnt = e->as.overload_set.count;
                    size_t cap = cnt;
                    cx_template_def *tmpls = (cx_template_def *)e->as.overload_set.tmpl_cands;
                    if (e->as.overload_set.bound_this == NULL && e->as.overload_set.fn_name != NULL &&
                        !e->as.overload_set.is_qualified) {
                        size_t k;
                        for (k = 0u; k < acnt; ++k) {
                            cx_collect_adl_cands_for_type(
                                p, raw_args[k]->type, e->as.overload_set.fn_name, &cands, &cnt, &cap, &tmpls);
                        }
                    }
                    if (e->as.overload_set.explicit_targ_count > 0u) cnt = 0u; /* f<T>() names templates only */
                    if (cnt == 0u && tmpls == NULL) {
                        if (!any_unknown(raw_args, acnt)) cx_error_undeclared(p, e->as.overload_set.fn_name, e->span);
                        e = cx_int_lit(p, 0, p->soft_mode == CXSOFT_NONE ? cx_unknown_type(p) : wasmicc_cx_type_prim(WASMICC_CX_INT), sp);
                        continue;
                    }
                    e = cx_resolve_and_build_call_tmpl(
                        p, cands, cnt, tmpls,
                        e->as.overload_set.explicit_targs,
                        e->as.overload_set.explicit_targ_count,
                        e->as.overload_set.bound_this,
                        e->as.overload_set.obj_type, e->as.overload_set.obj_is_lval,
                        e->as.overload_set.is_qualified, raw_args, acnt, e->span);
                    continue;
                }
            }

            if (e->type != NULL && (e->type->kind == WASMICC_CX_STRUCT || e->type->kind == WASMICC_CX_UNION)) {
                wasmicc_cx_expr **op_args = (wasmicc_cx_expr **)wasmicc_arena_alloc(
                    p->arena, (acnt + 1u) * sizeof(wasmicc_cx_expr *));
                op_args[0] = e;
                if (acnt > 0u) memcpy(op_args + 1, raw_args, acnt * sizeof(wasmicc_cx_expr *));
                {
                    wasmicc_cx_expr *res = cx_try_overloaded_op(p, "operator()", op_args, acnt + 1u, sp);
                    if (res != NULL) { e = res; continue; }
                }
            }

            e = cx_scalar_operand(p, e, NULL, sp); /* a class that converts to a function pointer */
            {
                const wasmicc_cx_type *fty = e->type;
                wasmicc_cx_expr *n = cx_alloc_expr(p, WASMICC_CXEXPR_CALL, sp);
                wasmicc_cx_expr **args = acnt > 0u
                    ? (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, acnt * sizeof(wasmicc_cx_expr *)) : NULL;
                size_t k;
                if (fty != NULL && fty->kind == WASMICC_CX_PTR) fty = fty->pointee;
                if (fty != NULL && fty->kind == WASMICC_CX_FUNC) {
                    check_arg_count(p, fty, acnt, sp);
                } else if (!cx_type_is_dependent(fty)) {
                    cx_error_types(p, sp, "'%1' cannot be called like a function", NULL, fty, NULL);
                }
                for (k = 0u; k < acnt; ++k) {
                    const wasmicc_cx_type *pt = fty != NULL && fty->kind == WASMICC_CX_FUNC && k < fty->param_count
                        ? fty->params[k] : NULL;
                    args[k] = cx_convert_arg(p, pt, raw_args[k]);
                    if (pt != NULL) cx_check_assign_types(p, pt, args[k], args[k]->span);
                }
                n->as.call.callee = e;
                n->as.call.args = args;
                n->as.call.arg_count = acnt;
                n->type = (fty != NULL && fty->kind == WASMICC_CX_FUNC && fty->ret != NULL)
                    ? fty->ret : no_type(p);
                e = cx_finish_call(p, n);
            }
        } else if (cx_match_punct(p, WASMICC_CPPPUNCT_DOT) || cx_match_punct(p, WASMICC_CPPPUNCT_ARROW)) {
            int is_arrow = (cx_peek_n(p, -1)->subkind == WASMICC_CPPPUNCT_ARROW);
            const wasmicc_tok *mt;
            const wasmicc_cx_type *rec, *urec = NULL, *qual_rec = NULL;
            const wasmicc_cx_type *ft = NULL;
            const wasmicc_c_field *cf = NULL;
            const wasmicc_cx_member *cm = NULL;
            int is_qual = 0, of_rvalue = 0, steps;
            wasmicc_cx_expr *n = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
            for (steps = 0; is_arrow && cx_type_is_record(e->type); ++steps) { /* until a pointer comes back */
                wasmicc_cx_expr *res = steps < 256 ? cx_try_overloaded_op(p, "operator->", &e, 1u, sp) : NULL;
                if (res == NULL) {
                    cx_error_types(p, sp, "'%1' is not a pointer", steps == 0 ? "use '.'" : NULL, e->type, NULL);
                    break;
                }
                e = res;
            }
            rec = e->type;
            if (!is_arrow && rec != NULL && rec->kind == WASMICC_CX_PTR && cx_type_is_record(rec->pointee)) {
                cx_error_types(p, sp, "'%1' is a pointer", "use '->'", rec, NULL);
                is_arrow = 1;
            } else if (rec != NULL && !cx_type_is_record(rec) && !cx_type_is_dependent(rec) &&
                       !cx_at_punct(p, WASMICC_CPPPUNCT_TILDE) &&
                       !((is_arrow || rec->kind == WASMICC_CX_PTR) && (rec->kind == WASMICC_CX_PTR || rec->kind == WASMICC_CX_ARRAY))) {
                cx_error_types(p, sp, "'%1' is not a class, so it has no members", NULL, rec, NULL);
            }
            if (is_arrow && rec != NULL) {
                rec = wasmicc_cx_type_decay(p->arena, rec);
                if (rec->kind == WASMICC_CX_PTR) rec = rec->pointee;
                cx_complete_class(p, rec, sp);
            }
            if (rec != NULL) urec = (rec->unqual_self != NULL) ? rec->unqual_self : rec;
            if (urec != NULL && urec->cls != NULL && cx_peek(p)->kind == WASMICC_TOK_IDENT) {
                const int is_simple = cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                                      cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_COLONCOLON;
                size_t qend = p->pos + 2u;
                if (cx_at_outside_name(p, &qend) || is_simple) {
                    const wasmicc_cx_type *bt = is_simple ? cx_base_named(urec, cx_peek(p)->text) : NULL;
                    if (bt == NULL) bt = cx_qualifier_class(p, qend);
                    if (bt != NULL && bt->cls != NULL && cx_is_derived(p, urec, bt)) {
                        is_qual = 1;
                        qual_rec = bt;
                        p->pos = qend;
                    }
                }
            }
            mt = cx_peek(p);
            if (cx_match_punct(p, WASMICC_CPPPUNCT_TILDE)) {
                const wasmicc_cx_type *drec = is_qual ? qual_rec : urec;
                wasmicc_cx_expr *this_arg = is_arrow ? cx_decay(p, e) : cx_make_addr_of(p, e, sp);
                if (cx_peek(p)->kind == WASMICC_TOK_IDENT) cx_advance(p);
                cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
                if (cx_at_kw(p, WASMICC_CPPKW_VOID)) cx_advance(p);
                cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
                cx_check_dtor(p, drec, sp);
                if (is_qual && drec != NULL && urec != NULL && urec != drec) {
                    uint32_t off = cx_compute_base_offset(urec, drec);
                    if (off != 0u) {
                        this_arg = cx_adjust_ptr_offset(p, this_arg, wasmicc_cx_type_ptr(p->arena, drec), (int32_t)off, sp);
                    }
                }
                if (drec != NULL && drec->cls != NULL && drec->cls->dtor_sym != NULL) {
                    wasmicc_cx_expr **da = (wasmicc_cx_expr **)wasmicc_arena_alloc(
                        p->arena, sizeof(wasmicc_cx_expr *));
                    da[0] = this_arg;
                    if (!is_qual && drec->cls->dtor_sym->is_virtual && drec->cls->dtor_sym->vslot >= 0) {
                        e = cx_emit_virtual_call_expr(
                            p, drec->cls->dtor_sym->vslot, drec->cls->dtor_sym->type, da, 1u, sp);
                    } else {
                        e = cx_make_call_expr(p, drec->cls->dtor_sym, da, 1u, sp);
                    }
                } else {
                    e = cx_make_cast(p, wasmicc_cx_type_prim(WASMICC_CX_VOID), this_arg, sp);
                }
                continue;
            }
            if (mt->kind == WASMICC_TOK_KEYWORD && mt->subkind == WASMICC_CPPKW_TEMPLATE) {
                cx_advance(p);
                mt = cx_peek(p);
            }
            if (urec != NULL && urec->cls != NULL && cx_at_kw(p, WASMICC_CPPKW_OPERATOR) && cx_is_type_start_at(p, 1u)) {
                cx_advance(p);
                e = parse_conversion_ref(
                    p, object_pointer(p, e, is_arrow, urec, sp), is_qual ? qual_rec : urec, is_qual, mt->span);
                continue;
            }
            if (mt->kind == WASMICC_TOK_IDENT ||
                (mt->kind == WASMICC_TOK_KEYWORD && mt->subkind == WASMICC_CPPKW_OPERATOR)) {
                const char *mname = NULL;
                wasmicc_span msp = mt->span;
                const wasmicc_cx_type *lrec = is_qual ? qual_rec : urec;
                const wasmicc_cx_type *owner = lrec;
                wasmicc_cx_access comb_acc = WASMICC_CXACC_PUBLIC;
                if (cx_match_kw(p, WASMICC_CPPKW_OPERATOR)) {
                    mname = cx_parse_operator_name(p);
                    cx_need_named_assign(p, lrec, mname, msp);
                } else {
                    mname = cx_advance(p)->text;
                }
                if (lrec != NULL) {
                    if (lrec->cls != NULL) {
                        cm = cx_find_member_in_hierarchy(lrec, mname, -1, &owner, &comb_acc);
                        if (cm != NULL && cm->kind == WASMICC_CXMEM_TEMPLATE && cm->tmpl_def != NULL) {
                            cx_template_def *mtd = cx_find_class_member_template(lrec, mname);
                            wasmicc_cx_targ_desc *ea = NULL;
                            size_t ecnt = 0u, mcap = 0u;
                            wasmicc_cx_expr *oe = cx_alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, msp);
                            wasmicc_cx_expr *bthis = object_pointer(p, e, is_arrow, urec, sp);
                            if (cx_at_punct(p, WASMICC_CPPPUNCT_LT)) {
                                cx_parse_tmpl_arg_list(p, mtd->next_overload == NULL ? mtd : NULL, &ea, &ecnt, msp);
                            }
                            cx_collect_hierarchy_methods(
                                lrec, mname, &oe->as.overload_set.syms, &oe->as.overload_set.count, &mcap, p->arena);
                            oe->as.overload_set.tmpl_cands = mtd;
                            oe->as.overload_set.explicit_targs = ea;
                            oe->as.overload_set.explicit_targ_count = ecnt;
                            oe->as.overload_set.obj_type = is_qual ? lrec : rec;
                            oe->as.overload_set.obj_is_lval = is_arrow || cx_is_lvalue_expr(e);
                            oe->as.overload_set.is_qualified = is_qual;
                            oe->as.overload_set.bound_this = bthis;
                            oe->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                            e = oe;
                            continue;
                        }
                        if (cm == NULL) {
                            const wasmicc_cx_sym *es = cx_find_class_enumerator(lrec, mname);
                            if (es != NULL) {
                                cx_check_enumerator_access(p, lrec, es, msp);
                                e = cx_int_lit(p, es->enum_val, es->type, msp);
                                continue;
                            }
                        }
                        if (cm != NULL) {
                            if (cm->kind != WASMICC_CXMEM_METHOD) { /* of functions, the chosen one is checked */
                                cx_check_member_access_combined(p, lrec, owner, cm, comb_acc, msp);
                                if (!is_qual) cx_check_object_access(p, lrec, cm, msp);
                            }
                            if (cm->kind == WASMICC_CXMEM_STATIC_VAR && cm->sym != NULL) {
                                wasmicc_cx_expr *si = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, msp);
                                cx_use_fn(p, cm->sym, msp);
                                si->as.ident.sym = cm->sym;
                                si->type = cm->sym->type;
                                e = si;
                                continue;
                            }
                            if (cm->kind == WASMICC_CXMEM_METHOD && cm->sym != NULL) {
                                wasmicc_cx_sym **mc = NULL;
                                size_t mcnt = 0u, mcap = 0u;
                                cx_template_def *mtd = cx_find_class_member_template(lrec, mname);
                                wasmicc_cx_targ_desc *ea = NULL;
                                size_t ecnt = 0u;
                                if (mtd != NULL && cx_at_punct(p, WASMICC_CPPPUNCT_LT)) {
                                    cx_parse_tmpl_arg_list(p, mtd->next_overload == NULL ? mtd : NULL, &ea, &ecnt, msp);
                                }
                                cx_collect_hierarchy_methods(lrec, mname, &mc, &mcnt, &mcap, p->arena);
                                if (cm->is_static && mcnt == 1u && mtd == NULL) {
                                    wasmicc_cx_expr *si = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, msp);
                                    cx_check_member_access_combined(p, lrec, owner, cm, comb_acc, msp);
                                    cx_use_fn(p, cm->sym, msp);
                                    si->as.ident.sym = cm->sym;
                                    si->type = cm->sym->type;
                                    e = si;
                                    continue;
                                }
                                {
                                    wasmicc_cx_expr *oe = cx_alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, msp);
                                    wasmicc_cx_expr *bthis = cm->is_static && mcnt == 1u && mtd == NULL ? NULL
                                        : object_pointer(p, e, is_arrow, urec, sp);
                                    if (is_qual && bthis != NULL && urec != lrec) {
                                        uint32_t off = cx_compute_base_offset(urec, lrec);
                                        if (off != 0u) {
                                            bthis = cx_adjust_ptr_offset(p, bthis, wasmicc_cx_type_ptr(p->arena, lrec), (int32_t)off, sp);
                                        }
                                    }
                                    oe->as.overload_set.syms = mc;
                                    oe->as.overload_set.count = mcnt;
                                    oe->as.overload_set.tmpl_cands = mtd;
                                    oe->as.overload_set.explicit_targs = ea;
                                    oe->as.overload_set.explicit_targ_count = ecnt;
                                    oe->as.overload_set.obj_type = is_qual ? lrec : rec;
                                    oe->as.overload_set.obj_is_lval = is_arrow || cx_is_lvalue_expr(e);
                                    oe->as.overload_set.is_qualified = is_qual;
                                    oe->as.overload_set.bound_this = bthis;
                                    oe->type = cm->sym->type;
                                    e = oe;
                                    continue;
                                }
                            }
                        }
                    }
                    ft = wasmicc_cx_find_field_type(owner != NULL ? owner : rec, mname);
                    cf = wasmicc_c_type_find_field((owner != NULL ? owner : rec)->c_type, mname);
                    if (!is_arrow && ft != NULL && cx_type_is_record(e->type) && !cx_is_lvalue_expr(e) &&
                        !(cf != NULL && cf->is_bitfield) &&
                        (e->is_xvalue || cx_type_is_record(ft) || ft->kind == WASMICC_CX_ARRAY)) {
                        of_rvalue = !wasmicc_cx_type_is_ref(ft);
                        e = cx_object_of_rvalue(p, e, msp);
                    }
                    if (owner != NULL && owner != rec && owner->c_type != NULL) {
                        wasmicc_cx_expr *stepped = cx_step_to_owner_expr(p, e, is_arrow, rec, owner, msp);
                        int still_arrow = (stepped == e) ? is_arrow : 0;
                        cf = wasmicc_c_type_find_field(owner->c_type, mname);
                        ft = wasmicc_cx_find_field_type(owner, mname);
                        if (ft == NULL) cx_error_no_member(p, rec, mname, msp);
                        n->as.member.field_name = mname;
                        n->as.member.base = stepped;
                        n->as.member.field = cf;
                        n->as.member.is_arrow = still_arrow;
                        n->as.member.decl_type = ft;
                        n->type = ft != NULL ? cx_member_type(p, rec, owner, mname, ft) : wasmicc_cx_type_prim(WASMICC_CX_INT);
                        if (wasmicc_cx_type_is_ref(n->type)) {
                            wasmicc_cx_expr *d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, msp);
                            d->as.unary.op = WASMICC_CUNOP_DEREF;
                            d->as.unary.operand = n;
                            d->type = n->type->pointee;
                            e = d;
                        } else {
                            e = of_rvalue ? cx_make_xvalue_wrap(p, n, msp) : n;
                            if (of_rvalue) e->name_type = ft;
                        }
                        continue;
                    }
                    cf = wasmicc_c_type_find_field(rec->c_type, mname);
                    ft = wasmicc_cx_find_field_type(rec, mname);
                }
                if (ft == NULL) cx_error_no_member(p, rec, mname, msp);
                n->span = msp;
                n->as.member.field_name = mname;
            } else {
                cx_error_at(p, mt->span, "expected the name of a member", NULL);
            }
            n->as.member.base = e;
            n->as.member.field = cf;
            n->as.member.is_arrow = is_arrow;
            n->as.member.decl_type = ft;
            n->type = ft != NULL ? cx_member_type(p, rec, rec, n->as.member.field_name, ft)
                : p->soft_mode == CXSOFT_NONE ? cx_unknown_type(p) : wasmicc_cx_type_prim(WASMICC_CX_INT);
            if (wasmicc_cx_type_is_ref(n->type)) {
                wasmicc_cx_expr *d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
                d->as.unary.op = WASMICC_CUNOP_DEREF;
                d->as.unary.operand = n;
                d->type = n->type->pointee;
                e = d;
            } else {
                e = of_rvalue ? cx_make_xvalue_wrap(p, n, sp) : n;
                if (of_rvalue) e->name_type = ft;
            }
        } else if (cx_peek_n(p, 1u)->kind != WASMICC_TOK_IDENT && /* in "3 ++i" something is missing before "++" */
                   (cx_match_punct(p, WASMICC_CPPPUNCT_INC) || cx_match_punct(p, WASMICC_CPPPUNCT_DEC))) {
            int is_inc = (cx_peek_n(p, -1)->subkind == WASMICC_CPPPUNCT_INC);
            if (is_overloadable(e->type)) {
                wasmicc_cx_expr *dummy = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                wasmicc_cx_expr *op_args[2];
                wasmicc_cx_expr *res;
                dummy->as.int_lit.val = 0;
                dummy->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                op_args[0] = e;
                op_args[1] = dummy;
                res = cx_try_overloaded_op(p, is_inc ? "operator++" : "operator--", op_args, 2u, sp);
                if (res != NULL) { e = res; continue; }
                e = cx_scalar_operand(p, e, NULL, sp);
            }
            check_step(p, e, sp);
            {
                wasmicc_cx_expr *n = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
                n->as.unary.op = is_inc ? WASMICC_CUNOP_POST_INC : WASMICC_CUNOP_POST_DEC;
                n->as.unary.operand = cx_as_object(p, e);
                n->type = e->type;
                e = n;
            }
        } else {
            break;
        }
    }
    return e;
}

/* Reports a type that sizeof and alignof do not take. */
static void check_has_size(cx_parser *p, const wasmicc_cx_type *ty, wasmicc_span sp)
{
    if (ty == NULL || cx_type_is_dependent(ty)) return;
    if (ty->kind == WASMICC_CX_VOID) cx_error_always(p, sp, "'void' has no size", NULL);
    else if (ty->kind == WASMICC_CX_FUNC) cx_error_always(p, sp, "a function has no size", NULL);
    else (void)cx_require_class(p, ty, sp);
}

static wasmicc_cx_expr *parse_alignof(cx_parser *p, wasmicc_span sp)
{
    const wasmicc_cx_type *ty;
    wasmicc_cx_expr *n;
    cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '(' after 'alignof'", "insert '('");
    ty = wasmicc_cx_type_strip_ref(cx_parse_typename(p));
    cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
    check_has_size(p, ty, sp);
    n = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
    n->as.int_lit.val = ty != NULL && ty->c_type != NULL ? (int64_t)ty->c_type->align : 1;
    n->type = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
    return n;
}

/* Turns an operand that arithmetic does not use in its own type, an enum or a narrow bit-field, into one it does. */
static wasmicc_cx_expr *promote_operand(cx_parser *p, wasmicc_cx_expr *e)
{
    const wasmicc_cx_type *t = e->type, *to;
    const wasmicc_c_field *bits;
    if (t == NULL || (t->kind == WASMICC_CX_ENUM ? t->is_scoped_enum : !wasmicc_cx_type_is_int(t))) return e;
    bits = cx_bitfield_of(e);
    to = wasmicc_cx_type_promote(t);
    if (bits != NULL && t->kind != WASMICC_CX_ENUM && bits->bit_width <= 32u) {
        to = wasmicc_cx_type_prim(bits->bit_width == 32u && !wasmicc_cx_type_is_signed(t) ? WASMICC_CX_UINT : WASMICC_CX_INT);
    }
    if (t->kind == WASMICC_CX_ENUM ? bits == NULL && to->kind == t->enum_underlying->kind : to->kind == t->kind || bits == NULL) return e;
    return cx_make_cast(p, to, e, e->span);
}

static wasmicc_cx_expr *parse_unary(cx_parser *p)
{
    const wasmicc_tok *t = cx_peek(p);
    wasmicc_span sp = t->span;
    int global = cx_at_punct(p, WASMICC_CPPPUNCT_COLONCOLON) && cx_peek_n(p, 1u)->kind == WASMICC_TOK_KEYWORD &&
                 (cx_peek_n(p, 1u)->subkind == WASMICC_CPPKW_NEW || cx_peek_n(p, 1u)->subkind == WASMICC_CPPKW_DELETE);
    if (global) cx_advance(p);
    if (cx_match_kw(p, WASMICC_CPPKW_NEW)) return cx_parse_new(p, global, sp);
    if (cx_match_kw(p, WASMICC_CPPKW_DELETE)) return cx_parse_delete(p, global, sp);
    if (cx_match_punct(p, WASMICC_CPPPUNCT_INC) || cx_match_punct(p, WASMICC_CPPPUNCT_DEC)) {
        int is_inc = (t->subkind == WASMICC_CPPPUNCT_INC);
        wasmicc_cx_expr *opnd = parse_unary(p);
        if (is_overloadable(opnd->type)) {
            wasmicc_cx_expr *res = cx_try_overloaded_op(p, is_inc ? "operator++" : "operator--", &opnd, 1u, sp);
            if (res != NULL) return res;
            opnd = cx_scalar_operand(p, opnd, NULL, sp);
        }
        check_step(p, opnd, sp);
        {
            wasmicc_cx_expr *n = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            n->as.unary.operand = cx_as_object(p, opnd);
            n->as.unary.op = is_inc ? WASMICC_CUNOP_PRE_INC : WASMICC_CUNOP_PRE_DEC;
            n->type = opnd->type;
            return n;
        }
    }
    if (cx_match_punct(p, WASMICC_CPPPUNCT_AMP)) {
        const size_t name_at = p->pos;
        size_t qual_end;
        if (cx_at_outside_name(p, &qual_end)) {
            const wasmicc_cx_type *rec = cx_qualifier_class(p, qual_end);
            cx_complete_class(p, rec, sp);
            if (rec != NULL && rec->cls != NULL) {
                const char *mname;
                const wasmicc_cx_type *owner = rec;
                wasmicc_cx_access comb = WASMICC_CXACC_PUBLIC;
                const wasmicc_cx_member *cm;
                p->pos = qual_end;
                mname = cx_match_kw(p, WASMICC_CPPKW_OPERATOR) ? cx_parse_operator_name(p) : cx_advance(p)->text;
                cx_need_named_assign(p, rec, mname, sp);
                cm = cx_find_member_in_hierarchy(rec, mname, -1, &owner, &comb);
                if (cm != NULL && !cm->is_static) {
                    if (cm->kind != WASMICC_CXMEM_METHOD) cx_check_member_access_combined(p, rec, owner, cm, comb, sp);
                    if (cm->kind == WASMICC_CXMEM_FIELD) {
                        uint32_t off = cx_compute_member_offset_in_class(rec, mname);
                        wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                        e->as.int_lit.val = (int64_t)(off + 1u);
                        if (!rec->cls->is_finished) open_offset(p, e, rec, mname);
                        e->type = wasmicc_cx_type_memptr(p->arena, rec, cm->type);
                        return e;
                    }
                    if (cm->kind == WASMICC_CXMEM_METHOD && !cm->is_static && cm->sym != NULL) {
                        wasmicc_cx_sym **mc = NULL;
                        size_t mcnt = 0u, mcap = 0u;
                        const wasmicc_cx_type *m_fty = cm->type;
                        wasmicc_cx_expr *oe = cx_alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, sp);
                        cx_collect_hierarchy_methods(rec, mname, &mc, &mcnt, &mcap, p->arena);
                        if (cm->is_const_method && m_fty != NULL) {
                            m_fty = wasmicc_cx_type_const_fn(p->arena, m_fty);
                        }
                        oe->as.overload_set.syms = mc;
                        oe->as.overload_set.count = mcnt;
                        oe->as.overload_set.is_addr_of_member = 1;
                        oe->as.overload_set.owner_class = rec;
                        oe->type = wasmicc_cx_type_memptr(p->arena, rec, m_fty);
                        return oe;
                    }
                }
                p->pos = name_at; /* a static member is an ordinary object or function */
            }
        }
        {
            wasmicc_cx_expr *opnd = cx_parse_cast(p);
            if (opnd->kind == WASMICC_CXEXPR_OVERLOAD_SET) {
                if (opnd->as.overload_set.count == 1u && opnd->as.overload_set.tmpl_cands == NULL &&
                    opnd->type != NULL && opnd->type->kind == WASMICC_CX_FUNC) {
                    opnd->type = wasmicc_cx_type_ptr(p->arena, opnd->type);
                }
                return opnd;
            }
            if (is_overloadable(opnd->type)) {
                wasmicc_cx_expr *res = cx_try_overloaded_op(p, "operator&", &opnd, 1u, sp);
                if (res != NULL) return res;
            }
            if (!cx_is_lvalue_expr(opnd) && opnd->type != NULL && opnd->type->kind != WASMICC_CX_FUNC &&
                !cx_type_is_dependent(opnd->type)) {
                cx_error_always(p, opnd->span, "this value has no address", NULL);
            } else if (cx_is_bits(opnd)) {
                cx_error_always(p, sp, "a bit-field has no address", NULL);
            }
            return cx_make_addr_of(p, opnd, sp);
        }
    }
    if (cx_match_punct(p, WASMICC_CPPPUNCT_STAR)) {
        wasmicc_cx_expr *opnd = cx_parse_cast(p);
        if (is_overloadable(opnd->type)) {
            wasmicc_cx_expr *res = cx_try_overloaded_op(p, "operator*", &opnd, 1u, sp);
            if (res != NULL) return res;
        }
        {
            wasmicc_cx_expr *n = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            const wasmicc_cx_type *pt;
            n->as.unary.operand = cx_fit_operand(p, WASMICC_CUNOP_DEREF, opnd, sp);
            n->as.unary.op = WASMICC_CUNOP_DEREF;
            pt = n->as.unary.operand->type;
            n->type = (pt != NULL && pt->kind == WASMICC_CX_PTR && pt->pointee != NULL) ? pt->pointee : no_type(p);
            return n;
        }
    }
    if (cx_match_punct(p, WASMICC_CPPPUNCT_PLUS) || cx_match_punct(p, WASMICC_CPPPUNCT_MINUS)) {
        int is_neg = (t->subkind == WASMICC_CPPPUNCT_MINUS);
        wasmicc_cx_expr *opnd = cx_parse_cast(p);
        if (is_overloadable(opnd->type)) {
            wasmicc_cx_expr *res = cx_try_overloaded_op(p, is_neg ? "operator-" : "operator+", &opnd, 1u, sp);
            if (res != NULL) return res;
        }
        {
            wasmicc_cx_expr *n = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            n->as.unary.op = is_neg ? WASMICC_CUNOP_NEG : WASMICC_CUNOP_POS;
            opnd = promote_operand(p, cx_fit_operand(p, n->as.unary.op, opnd, sp));
            n->as.unary.operand = opnd;
            n->type = wasmicc_cx_type_promote(opnd->type);
            return n;
        }
    }
    if (cx_match_punct(p, WASMICC_CPPPUNCT_TILDE) || cx_match_kw(p, WASMICC_CPPKW_ALT_COMPL)) {
        wasmicc_cx_expr *opnd = cx_parse_cast(p);
        if (is_overloadable(opnd->type)) {
            wasmicc_cx_expr *res = cx_try_overloaded_op(p, "operator~", &opnd, 1u, sp);
            if (res != NULL) return res;
        }
        {
            wasmicc_cx_expr *n = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            opnd = promote_operand(p, cx_fit_operand(p, WASMICC_CUNOP_BITNOT, opnd, sp));
            n->as.unary.operand = opnd;
            n->as.unary.op = WASMICC_CUNOP_BITNOT;
            n->type = wasmicc_cx_type_promote(opnd->type);
            return n;
        }
    }
    if (cx_match_punct(p, WASMICC_CPPPUNCT_BANG) || cx_match_kw(p, WASMICC_CPPKW_ALT_NOT)) {
        wasmicc_cx_expr *opnd = cx_parse_cast(p);
        if (is_overloadable(opnd->type)) {
            wasmicc_cx_expr *res = cx_try_overloaded_op(p, "operator!", &opnd, 1u, sp);
            if (res != NULL) return res;
            if (opnd->type->kind != WASMICC_CX_ENUM) opnd = cx_coerce_contextual_bool(p, opnd, sp);
        }
        {
            wasmicc_cx_expr *n = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            n->as.unary.operand = cx_decay(p, opnd);
            n->as.unary.op = WASMICC_CUNOP_NOT;
            n->type = wasmicc_cx_type_prim(WASMICC_CX_BOOL);
            return n;
        }
    }
    if (cx_match_kw(p, WASMICC_CPPKW_SIZEOF)) {
        if (cx_match_punct(p, WASMICC_CPPPUNCT_ELLIPSIS)) {
            const char *pname;
            size_t n = 0u;
            wasmicc_cx_expr *lit = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
            cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '(' after 'sizeof...'", "insert '('");
            pname = (cx_peek(p)->kind == WASMICC_TOK_IDENT) ? cx_advance(p)->text : NULL;
            cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            (void)cx_find_pack_len(p, pname, &n);
            lit->as.int_lit.val = (int64_t)n;
            lit->type = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
            return lit;
        }
        if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN) && cx_is_type_start_at(p, 1u) &&
            !cx_punct_at(p, skip_value_type(p, p->pos + 1u), WASMICC_CPPPUNCT_LBRACE)) {
            wasmicc_cx_expr *n = cx_alloc_expr(p, WASMICC_CXEXPR_SIZEOF_TYPE, sp);
            cx_advance(p);
            n->as.sizeof_op.target_type = wasmicc_cx_type_strip_ref(cx_parse_typename(p));
            check_has_size(p, n->as.sizeof_op.target_type, sp);
            cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            n->type = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
            return n;
        } else {
            wasmicc_cx_expr *n = cx_alloc_expr(p, WASMICC_CXEXPR_SIZEOF_EXPR, sp);
            size_t mark = p->full_temp_count;
            p->in_unevaluated++;
            n->as.sizeof_op.expr = parse_unary(p);
            if (cx_is_bits(n->as.sizeof_op.expr)) cx_error_always(p, sp, "a bit-field has no size in bytes", NULL);
            check_has_size(p, n->as.sizeof_op.expr->type, sp);
            p->in_unevaluated--;
            p->full_temp_count = mark;
            n->type = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
            return n;
        }
    }
    if (cx_at_kw(p, WASMICC_CPPKW_ALIGNOF) || tok_is_ident_str(cx_peek(p), "__alignof__") || tok_is_ident_str(cx_peek(p), "__alignof")) {
        cx_advance(p);
        return parse_alignof(p, sp);
    }
    return parse_postfix(p);
}

wasmicc_cx_expr *cx_parse_cast(cx_parser *p)
{
    size_t ellipsis, close;
    if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN) && !find_fold(p, p->pos + 1u, &ellipsis, &close) &&
        cx_is_type_start_at(p, 1u)) {
        wasmicc_span sp = cx_peek(p)->span;
        size_t saved_pos = p->pos;
        size_t after;
        int is_cast, failed;
        cx_soft_ctx soft;
        const wasmicc_cx_type *ty;
        cx_soft_enter(p, &soft, p->soft_mode == CXSOFT_NONE ? CXSOFT_SUBST : p->soft_mode);
        cx_advance(p);
        ty = cx_parse_typename(p);
        is_cast = !p->panic && cx_match_punct(p, WASMICC_CPPPUNCT_RPAREN);
        after = p->pos;
        failed = cx_soft_leave(p, &soft);
        if (is_cast) {
            if (failed) { /* a cast with a wrong type: report it */
                cx_advance(p);
                ty = cx_parse_typename(p);
            }
            p->pos = after;
            if (ty != NULL && cx_type_is_record(ty)) {
                wasmicc_cx_expr *arg = cx_parse_cast(p);
                return cx_make_object(p, ty, &arg, 1u, CXINIT_DIRECT, sp);
            }
            if (ty != NULL && wasmicc_cx_type_is_ref(ty)) return cast_to_ref(p, ty, cx_parse_cast(p), REFCAST_C, sp);
            return cast_to_value(p, ty, cx_parse_cast(p), REFCAST_C, sp);
        }
        p->pos = saved_pos;
    }
    {
        wasmicc_cx_expr *e = parse_unary(p);
        cx_complete_class(p, e->type, e->span);
        return e;
    }
}

static int peek_binop(const cx_parser *p, wasmicc_c_binop *out_op, int *out_prec)
{
    const wasmicc_tok *t;
    if (p->pending_gt) return 0;
    t = cx_peek(p);
    if (p->in_tmpl_args > 0 && t->kind == WASMICC_TOK_PUNCT &&
        (t->subkind == WASMICC_CPPPUNCT_GT || t->subkind == WASMICC_CPPPUNCT_RSHIFT)) {
        return 0;
    }
    if (t->kind == WASMICC_TOK_PUNCT) {
        switch ((wasmicc_cpp_punct_id)t->subkind) {
        case WASMICC_CPPPUNCT_STAR:    *out_op = WASMICC_CBIN_MUL;    *out_prec = 10; return 1;
        case WASMICC_CPPPUNCT_SLASH:   *out_op = WASMICC_CBIN_DIV;    *out_prec = 10; return 1;
        case WASMICC_CPPPUNCT_PERCENT: *out_op = WASMICC_CBIN_MOD;    *out_prec = 10; return 1;
        case WASMICC_CPPPUNCT_PLUS:    *out_op = WASMICC_CBIN_ADD;    *out_prec = 9;  return 1;
        case WASMICC_CPPPUNCT_MINUS:   *out_op = WASMICC_CBIN_SUB;    *out_prec = 9;  return 1;
        case WASMICC_CPPPUNCT_LSHIFT:  *out_op = WASMICC_CBIN_SHL;    *out_prec = 8;  return 1;
        case WASMICC_CPPPUNCT_RSHIFT:  *out_op = WASMICC_CBIN_SHR;    *out_prec = 8;  return 1;
        case WASMICC_CPPPUNCT_LT:      *out_op = WASMICC_CBIN_LT;     *out_prec = 7;  return 1;
        case WASMICC_CPPPUNCT_LE:      *out_op = WASMICC_CBIN_LE;     *out_prec = 7;  return 1;
        case WASMICC_CPPPUNCT_GT:      *out_op = WASMICC_CBIN_GT;     *out_prec = 7;  return 1;
        case WASMICC_CPPPUNCT_GE:      *out_op = WASMICC_CBIN_GE;     *out_prec = 7;  return 1;
        case WASMICC_CPPPUNCT_EQ:      *out_op = WASMICC_CBIN_EQ;     *out_prec = 6;  return 1;
        case WASMICC_CPPPUNCT_NE:      *out_op = WASMICC_CBIN_NE;     *out_prec = 6;  return 1;
        case WASMICC_CPPPUNCT_AMP:     *out_op = WASMICC_CBIN_BITAND; *out_prec = 5;  return 1;
        case WASMICC_CPPPUNCT_CARET:   *out_op = WASMICC_CBIN_BITXOR; *out_prec = 4;  return 1;
        case WASMICC_CPPPUNCT_PIPE:    *out_op = WASMICC_CBIN_BITOR;  *out_prec = 3;  return 1;
        case WASMICC_CPPPUNCT_ANDAND:  *out_op = WASMICC_CBIN_LOGAND; *out_prec = 2;  return 1;
        case WASMICC_CPPPUNCT_OROR:    *out_op = WASMICC_CBIN_LOGOR;  *out_prec = 1;  return 1;
        default: break;
        }
    } else if (t->kind == WASMICC_TOK_KEYWORD) {
        switch ((wasmicc_cpp_kw_id)t->subkind) {
        case WASMICC_CPPKW_ALT_BITAND: *out_op = WASMICC_CBIN_BITAND; *out_prec = 5; return 1;
        case WASMICC_CPPKW_ALT_XOR:    *out_op = WASMICC_CBIN_BITXOR; *out_prec = 4; return 1;
        case WASMICC_CPPKW_ALT_BITOR:  *out_op = WASMICC_CBIN_BITOR;  *out_prec = 3; return 1;
        case WASMICC_CPPKW_ALT_AND:    *out_op = WASMICC_CBIN_LOGAND; *out_prec = 2; return 1;
        case WASMICC_CPPKW_ALT_OR:     *out_op = WASMICC_CBIN_LOGOR;  *out_prec = 1; return 1;
        case WASMICC_CPPKW_ALT_NOT_EQ: *out_op = WASMICC_CBIN_NE;     *out_prec = 6; return 1;
        default: break;
        }
    }
    return 0;
}

static wasmicc_cx_expr *build_bin_node(
    cx_parser *p, wasmicc_c_binop op, wasmicc_cx_expr *l, wasmicc_cx_expr *r, wasmicc_span sp)
{
    const char *opname = cx_binop_to_opname(op);
    if (opname != NULL) {
        wasmicc_cx_expr *op_args[2] = { l, r };
        wasmicc_cx_expr *res = cx_try_overloaded_op(p, opname, op_args, 2u, sp);
        if (res != NULL) return res;
    }
    if (op == WASMICC_CBIN_LOGAND || op == WASMICC_CBIN_LOGOR) {
        l = cx_coerce_contextual_bool(p, l, sp);
        r = cx_coerce_contextual_bool(p, r, sp);
    }
    {
        wasmicc_cx_expr *n = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
        cx_fit_operands(p, op, &l, &r, sp);
        if (op == WASMICC_CBIN_ADD || op == WASMICC_CBIN_SUB) {
            complete_pointee(p, l, sp);
            complete_pointee(p, r, sp);
        }
        if (op != WASMICC_CBIN_LOGAND && op != WASMICC_CBIN_LOGOR) {
            l = promote_operand(p, l);
            r = promote_operand(p, r);
        }
        n->as.binary.op = op;
        n->as.binary.lhs = l;
        n->as.binary.rhs = r;
        if ((op >= WASMICC_CBIN_LT && op <= WASMICC_CBIN_NE) ||
            op == WASMICC_CBIN_LOGAND || op == WASMICC_CBIN_LOGOR) {
            n->type = wasmicc_cx_type_prim(WASMICC_CX_BOOL);
        } else if (op == WASMICC_CBIN_ADD && l->type->kind == WASMICC_CX_PTR) {
            n->type = l->type;
        } else if (op == WASMICC_CBIN_ADD && r->type->kind == WASMICC_CX_PTR) {
            n->type = r->type;
        } else if (op == WASMICC_CBIN_SUB && l->type->kind == WASMICC_CX_PTR && r->type->kind == WASMICC_CX_PTR) {
            n->type = wasmicc_cx_type_prim(WASMICC_CX_LONG);
        } else if (op == WASMICC_CBIN_SUB && l->type->kind == WASMICC_CX_PTR) {
            n->type = l->type;
        } else if (op == WASMICC_CBIN_SHL || op == WASMICC_CBIN_SHR) {
            n->type = wasmicc_cx_type_promote(l->type);
        } else if (l->type != NULL && l->type->kind == WASMICC_CX_TPARAM) {
            n->type = l->type;
        } else if (r->type != NULL && r->type->kind == WASMICC_CX_TPARAM) {
            n->type = r->type;
        } else {
            n->type = wasmicc_cx_type_usual_arith(p->arena, l->type, r->type);
        }
        return n;
    }
}

/* Builds lhs.*rhs or lhs->*rhs. */
static wasmicc_cx_expr *build_pm(cx_parser *p, int is_arrow, wasmicc_cx_expr *lhs, wasmicc_cx_expr *rhs, wasmicc_span sp)
{
    const wasmicc_cx_type *rec = lhs != NULL ? lhs->type : NULL;
    const wasmicc_cx_type *urec = NULL;
    const wasmicc_cx_type *mty = rhs != NULL ? rhs->type : NULL;
    const wasmicc_cx_type *owner;
    wasmicc_cx_expr *base_ptr;
    int of_rvalue = !is_arrow && lhs != NULL && !cx_is_lvalue_expr(lhs);
    if (is_arrow && lhs != NULL && rhs != NULL && cx_type_is_record(rec)) {
        wasmicc_cx_expr *both[2], *res;
        both[0] = lhs;
        both[1] = rhs;
        res = cx_try_overloaded_op(p, "operator->*", both, 2u, sp);
        if (res != NULL) return res;
        cx_error_types(p, sp, "no '->*' for '%1'", NULL, rec, NULL);
        return lhs;
    }
    if (of_rvalue && !lhs->is_xvalue && cx_type_is_record(rec)) lhs = cx_object_of_rvalue(p, lhs, sp);
    if (is_arrow && rec != NULL) {
        rec = wasmicc_cx_type_decay(p->arena, rec);
        if (rec->kind == WASMICC_CX_PTR) rec = rec->pointee;
    }
    if (rec != NULL) urec = (rec->unqual_self != NULL) ? rec->unqual_self : rec;
    owner = (mty != NULL && mty->kind == WASMICC_CX_MEMPTR && mty->owner_class != NULL)
        ? mty->owner_class : urec;
    base_ptr = is_arrow ? cx_decay(p, lhs) : cx_make_addr_of(p, lhs, sp);
    if (owner != NULL && urec != NULL && !cx_type_is_dependent(owner) && !cx_type_is_dependent(urec) &&
        !wasmicc_cx_type_equal_unqual(urec, owner) && !cx_is_derived(p, urec, owner)) {
        cx_error_types(p, sp, "this member pointer is for '%1', not for '%2'", NULL, owner, urec);
    }
    if (owner != NULL && urec != NULL && urec != owner && cx_is_derived(p, urec, owner)) {
        uint32_t off = cx_compute_base_offset(urec, owner);
        if (off != 0u) {
            base_ptr = cx_adjust_ptr_offset(p, base_ptr, wasmicc_cx_type_ptr(p->arena, owner), (int32_t)off, sp);
        }
    }
    if (mty != NULL && mty->kind == WASMICC_CX_MEMPTR && mty->pointee != NULL) {
        const wasmicc_cx_type *pt = mty->pointee;
        const wasmicc_cx_type *upt = (pt->unqual_self != NULL) ? pt->unqual_self : pt;
        if (upt->kind == WASMICC_CX_FUNC) {
            wasmicc_cx_expr *oe = cx_alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, sp);
            oe->as.overload_set.memptr_expr = rhs;
            oe->as.overload_set.bound_this = base_ptr;
            oe->as.overload_set.obj_type = rec;
            oe->as.overload_set.obj_is_lval = 1;
            oe->type = mty;
            return oe;
        }
        {
            const wasmicc_cx_type *char_pt = wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_CHAR));
            const wasmicc_cx_type *ul = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
            const wasmicc_cx_type *fld_pt = wasmicc_cx_type_ptr(p->arena, pt);
            wasmicc_cx_expr *one = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
            wasmicc_cx_expr *off_m1 = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            wasmicc_cx_expr *padd = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            wasmicc_cx_expr *dr = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            one->as.int_lit.val = 1; one->type = ul;
            off_m1->as.binary.op = WASMICC_CBIN_SUB;
            off_m1->as.binary.lhs = cx_make_cast(p, ul, rhs, sp);
            off_m1->as.binary.rhs = one;
            off_m1->type = ul;
            padd->as.binary.op = WASMICC_CBIN_ADD;
            padd->as.binary.lhs = cx_make_cast(p, char_pt, base_ptr, sp);
            padd->as.binary.rhs = off_m1;
            padd->type = char_pt;
            dr->as.unary.op = WASMICC_CUNOP_DEREF;
            dr->as.unary.operand = cx_make_cast(p, fld_pt, padd, sp);
            dr->type = rec->is_const ? cx_const_object(p, pt) : pt;
            dr->is_xvalue = of_rvalue;
            return dr;
        }
    }
    if (!cx_type_is_dependent(mty)) cx_error_types(p, sp, "'%1' is not a member pointer", NULL, mty, NULL);
    return lhs;
}

static wasmicc_cx_expr *parse_pm(cx_parser *p)
{
    wasmicc_cx_expr *lhs = cx_parse_cast(p);
    while (cx_match_punct(p, WASMICC_CPPPUNCT_DOTSTAR) || cx_match_punct(p, WASMICC_CPPPUNCT_ARROWSTAR)) {
        int is_arrow = cx_peek_n(p, -1)->subkind == WASMICC_CPPPUNCT_ARROWSTAR;
        wasmicc_span sp = cx_peek_n(p, -1)->span;
        lhs = build_pm(p, is_arrow, lhs, cx_decay(p, cx_parse_cast(p)), sp);
    }
    return lhs;
}

static wasmicc_cx_expr *parse_bin_prec(cx_parser *p, int min_prec)
{
    wasmicc_cx_expr *lhs = parse_pm(p);
    for (;;) {
        wasmicc_c_binop op;
        int prec;
        wasmicc_span sp = cx_peek(p)->span;
        wasmicc_cx_expr *rhs;
        if (!peek_binop(p, &op, &prec) || prec < min_prec) break;
        cx_advance(p);
        rhs = parse_bin_prec(p, prec + 1);
        lhs = build_bin_node(p, op, lhs, rhs, sp);
    }
    return lhs;
}

/* Builds *(c ? &th : &el) for two objects of the same type. */
static wasmicc_cx_expr *cond_of_objects(
    cx_parser *p, wasmicc_cx_expr *n, wasmicc_cx_expr *th, wasmicc_cx_expr *el, wasmicc_span sp)
{
    const wasmicc_cx_type *ty = el->type->is_const ? el->type : th->type;
    wasmicc_cx_expr *d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
    n->type = wasmicc_cx_type_ptr(p->arena, ty);
    n->as.ternary.then_expr = cx_make_addr_of(p, th, sp);
    n->as.ternary.else_expr = cx_make_addr_of(p, el, sp);
    d->as.unary.op = WASMICC_CUNOP_DEREF;
    d->as.unary.operand = n;
    d->type = ty;
    d->is_xvalue = th->is_xvalue;
    return d;
}

/* Converts one branch of a conditional to the class type of the result. */
static wasmicc_cx_expr *cond_class_branch(
    cx_parser *p, const wasmicc_cx_type *ty, wasmicc_cx_expr *e, wasmicc_span sp)
{
    if (!cx_type_is_nontrivial(ty) && e->type != NULL && wasmicc_cx_type_equal_unqual(e->type, ty)) return e;
    return cx_take_prvalue(p, cx_make_object(p, ty, &e, 1u, CXINIT_COPY, sp));
}

/* Says whether e names one instance of a function template, as in f<int>. */
static int names_instance(const wasmicc_cx_expr *e)
{
    return e->kind == WASMICC_CXEXPR_OVERLOAD_SET && !e->as.overload_set.is_addr_of_member &&
           e->as.overload_set.tmpl_cands != NULL && e->as.overload_set.explicit_targ_count > 0u;
}

wasmicc_cx_expr *cx_parse_cond(cx_parser *p)
{
    wasmicc_cx_expr *c = parse_bin_prec(p, 1);
    wasmicc_cx_expr *th, *el, *n;
    const wasmicc_cx_type *ty;
    wasmicc_span sp;
    int64_t val;
    if (!cx_match_punct(p, WASMICC_CPPPUNCT_QUESTION)) return c;
    sp = cx_peek_n(p, -1)->span;
    n = cx_alloc_expr(p, WASMICC_CXEXPR_TERNARY, sp);
    n->as.ternary.cond = cx_decay(p, cx_coerce_contextual_bool(p, c, sp));
    th = cx_parse_expr(p);
    cx_expect_punct(p, WASMICC_CPPPUNCT_COLON, "expected ':' of the conditional", "insert ':'");
    el = cx_parse_assign(p);
    if (names_instance(th)) th = cx_coerce_overload_for_target(p, th, el->type);
    if (names_instance(el)) el = cx_coerce_overload_for_target(p, el, th->type);
    if (th->type != NULL && el->type != NULL && wasmicc_cx_type_equal_unqual(th->type, el->type) &&
        ((cx_is_lvalue_expr(th) && cx_is_lvalue_expr(el)) || (th->is_xvalue && el->is_xvalue)) &&
        th->kind != WASMICC_CXEXPR_STR_LIT && el->kind != WASMICC_CXEXPR_STR_LIT &&
        th->kind != WASMICC_CXEXPR_OVERLOAD_SET && th->type->kind != WASMICC_CX_FUNC &&
        !cx_is_bits(th) && !cx_is_bits(el) && !cx_eval_int(th, &val) && !cx_eval_int(el, &val)) {
        return cond_of_objects(p, n, th, el, sp);
    }
    if (cx_type_is_record(th->type) || cx_type_is_record(el->type)) {
        ty = wasmicc_cx_type_equal_unqual(th->type, el->type) || cx_can_convert(p, el, th->type) ? th->type : el->type;
        ty = wasmicc_cx_type_unqual(p->arena, ty);
        if (cx_type_is_record(ty)) {
            n->as.ternary.then_expr = cond_class_branch(p, ty, th, sp);
            n->as.ternary.else_expr = cond_class_branch(p, ty, el, sp);
            n->type = ty;
            return cx_own_result(p, n);
        }
        th = cx_coerce_for_target(p, ty, th, sp);
        el = cx_coerce_for_target(p, ty, el, sp);
    }
    th = cx_decay(p, th);
    el = cx_decay(p, el);
    if ((th->type->kind == WASMICC_CX_ENUM || wasmicc_cx_type_is_arith(th->type)) &&
        wasmicc_cx_type_equal_unqual(th->type, el->type)) {
        n->type = wasmicc_cx_type_unqual(p->arena, th->type);
    } else if (wasmicc_cx_type_is_arith(th->type) && wasmicc_cx_type_is_arith(el->type)) {
        th = promote_operand(p, th);
        el = promote_operand(p, el);
        n->type = wasmicc_cx_type_usual_arith(p->arena, th->type, el->type);
    } else if (th->is_null_const && el->type->kind == WASMICC_CX_PTR) {
        n->type = el->type;
    } else {
        int one_type = cx_type_is_dependent(th->type) || cx_type_is_dependent(el->type) ||
                       wasmicc_cx_type_equal_unqual(th->type, el->type) ||
                       th->kind == WASMICC_CXEXPR_OVERLOAD_SET || el->kind == WASMICC_CXEXPR_OVERLOAD_SET;
        if (!one_type && !cx_can_convert(p, el, th->type) && !cx_can_convert(p, th, el->type)) {
            cx_error_types(p, sp, "the results of this conditional have no common type: '%1' and '%2'", NULL, th->type, el->type);
        }
        n->type = th->type;
        if (th->type->kind == WASMICC_CX_PTR && el->type->kind == WASMICC_CX_PTR && !el->is_null_const &&
            !wasmicc_cx_type_equal_unqual(th->type, el->type)) {
            if (!cx_can_convert(p, el, th->type)) n->type = el->type;
            th = cx_coerce_for_target(p, n->type, th, sp);
            el = cx_coerce_for_target(p, n->type, el, sp);
        }
    }
    n->as.ternary.then_expr = th;
    n->as.ternary.else_expr = el;
    return n;
}

static int peek_assignop(const cx_parser *p, wasmicc_c_binop *out_op)
{
    const wasmicc_tok *t = cx_peek(p);
    if (t->kind == WASMICC_TOK_PUNCT) {
        switch ((wasmicc_cpp_punct_id)t->subkind) {
        case WASMICC_CPPPUNCT_ASSIGN:        *out_op = WASMICC_CBIN_ASSIGN;     return 1;
        case WASMICC_CPPPUNCT_ADD_ASSIGN:    *out_op = WASMICC_CBIN_ADD_ASSIGN; return 1;
        case WASMICC_CPPPUNCT_SUB_ASSIGN:    *out_op = WASMICC_CBIN_SUB_ASSIGN; return 1;
        case WASMICC_CPPPUNCT_MUL_ASSIGN:    *out_op = WASMICC_CBIN_MUL_ASSIGN; return 1;
        case WASMICC_CPPPUNCT_DIV_ASSIGN:    *out_op = WASMICC_CBIN_DIV_ASSIGN; return 1;
        case WASMICC_CPPPUNCT_MOD_ASSIGN:    *out_op = WASMICC_CBIN_MOD_ASSIGN; return 1;
        case WASMICC_CPPPUNCT_LSHIFT_ASSIGN: *out_op = WASMICC_CBIN_SHL_ASSIGN; return 1;
        case WASMICC_CPPPUNCT_RSHIFT_ASSIGN: *out_op = WASMICC_CBIN_SHR_ASSIGN; return 1;
        case WASMICC_CPPPUNCT_AND_ASSIGN:    *out_op = WASMICC_CBIN_AND_ASSIGN; return 1;
        case WASMICC_CPPPUNCT_XOR_ASSIGN:    *out_op = WASMICC_CBIN_XOR_ASSIGN; return 1;
        case WASMICC_CPPPUNCT_OR_ASSIGN:     *out_op = WASMICC_CBIN_OR_ASSIGN;  return 1;
        default: break;
        }
    } else if (t->kind == WASMICC_TOK_KEYWORD) {
        switch ((wasmicc_cpp_kw_id)t->subkind) {
        case WASMICC_CPPKW_ALT_AND_EQ: *out_op = WASMICC_CBIN_AND_ASSIGN; return 1;
        case WASMICC_CPPKW_ALT_XOR_EQ: *out_op = WASMICC_CBIN_XOR_ASSIGN; return 1;
        case WASMICC_CPPKW_ALT_OR_EQ:  *out_op = WASMICC_CBIN_OR_ASSIGN;  return 1;
        default: break;
        }
    }
    return 0;
}

static int has_user_assign(const wasmicc_cx_class_info *ci)
{
    return ci->has_user_copy_assign || ci->has_user_move_assign;
}

/* Builds an assignment of any kind: an operator function or the built-in one. */
wasmicc_cx_expr *cx_build_assign(
    cx_parser *p, wasmicc_c_binop op, wasmicc_cx_expr *lhs, wasmicc_cx_expr *rhs, wasmicc_span sp)
{
    const char *opname = cx_binop_to_opname(op);
    const wasmicc_span rsp = rhs != NULL ? rhs->span : sp;
    const int is_plain_copy = op == WASMICC_CBIN_ASSIGN && cx_type_is_record(lhs->type) && rhs != NULL &&
                              (lhs->kind == WASMICC_CXEXPR_IDENT || lhs->kind == WASMICC_CXEXPR_MEMBER);
    wasmicc_cx_expr *n;
    if (op == WASMICC_CBIN_ASSIGN && lhs->type != NULL && lhs->type->kind == WASMICC_CX_ARRAY) {
        cx_error_always(p, lhs->span, "an array cannot be assigned to", "copy its elements or use a std::array");
    } else if (lhs->kind == WASMICC_CXEXPR_OVERLOAD_SET || (lhs->type != NULL && lhs->type->kind == WASMICC_CX_FUNC)) {
        cx_error_always(p, lhs->span, "a function cannot be assigned to", NULL);
        return p->soft_mode == CXSOFT_NONE ? cx_int_lit(p, 0, cx_unknown_type(p), sp) : lhs;
    }
    if (rhs != NULL && rhs->kind == WASMICC_CXEXPR_OVERLOAD_SET) {
        rhs = cx_coerce_overload_for_target(p, rhs, lhs->type);
    }
    if (opname != NULL) {
        wasmicc_cx_expr *op_args[2] = { lhs, rhs };
        wasmicc_cx_expr *res = cx_try_overloaded_op(p, opname, op_args, 2u, sp);
        if (res != NULL) {
            wasmicc_cx_expr *call = res;
            while (call->kind == WASMICC_CXEXPR_UNARY) call = call->as.unary.operand;
            if (call->kind == WASMICC_CXEXPR_CALL && call->as.call.arg_count == 2u) {
                const wasmicc_cx_type *fty = call->as.call.callee->type;
                call->right_first = 1;
                if (is_plain_copy && fty != NULL && fty->kind == WASMICC_CX_FUNC && fty->param_count == 2u &&
                    wasmicc_cx_type_equal_unqual(wasmicc_cx_type_strip_ref(fty->params[1]), lhs->type)) {
                    cx_warn_sliced(p, lhs->type, rhs);
                }
            }
            return res;
        }
    }
    if (op != WASMICC_CBIN_ASSIGN && cx_type_is_record(lhs->type)) {
        lhs = cx_scalar_operand(p, lhs, NULL, sp);
        if (!cx_type_is_record(lhs->type) && !cx_is_lvalue_expr(lhs)) {
            cx_error_with(p, sp, "'%1' needs a variable, not a value", NULL, opname + 8, NULL, NULL);
        }
    }
    if (is_plain_copy) cx_warn_sliced(p, lhs->type, rhs);
    if (rhs->kind == WASMICC_CXEXPR_BRACED_INIT) rhs = cx_materialize_braced_arg(p, rhs, lhs->type);
    lhs = cx_as_object(p, lhs);
    if (lhs->type->is_const) {
        cx_error_const(p, lhs, lhs->span);
    } else if (wasmicc_cx_type_is_scalar(lhs->type) && !cx_is_lvalue_expr(lhs) && !lhs->is_xvalue) {
        cx_error_always(p, lhs->span, "this value cannot be changed", NULL);
    } else if (cx_type_is_record(lhs->type) &&
               (op != WASMICC_CBIN_ASSIGN || (lhs->type->cls != NULL && has_user_assign(lhs->type->cls)) ||
                !cx_can_convert(p, rhs, wasmicc_cx_type_unqual(p->arena, lhs->type)))) {
        if (rhs->type != NULL) cx_error_operands(p, sp, opname != NULL ? opname + 8 : "=", lhs->type, rhs->type);
        else cx_error_types(p, sp, "these values do not fit in '%1'", NULL, lhs->type, NULL);
    }
    if (op == WASMICC_CBIN_ASSIGN) {
        rhs = cx_decay(p, cx_coerce_for_target(p, lhs->type, rhs, sp));
        cx_check_assign_types(p, lhs->type, rhs, rsp);
        if (cx_type_is_record(lhs->type) && cx_data_size(lhs->type) < lhs->type->c_type->size) {
            return cx_assign_data(p, lhs, rhs, sp);
        }
    } else if (!cx_type_is_record(lhs->type)) {
        wasmicc_cx_expr *old = lhs;
        cx_fit_operands(p, cx_binop_of_assign(op), &old, &rhs, sp);
        complete_pointee(p, lhs, sp);
        if (lhs->type->kind == WASMICC_CX_ENUM || lhs->type->kind == WASMICC_CX_ARRAY ||
            (rhs->type != NULL && rhs->type->kind == WASMICC_CX_PTR)) {
            cx_error_operands(p, sp, opname + 8, lhs->type, rhs->type);
        }
    }
    n = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
    n->as.binary.op = op;
    n->as.binary.lhs = lhs;
    n->as.binary.rhs = rhs;
    n->type = lhs->type;
    n->right_first = 1;
    return n;
}

wasmicc_cx_expr *cx_parse_assign(cx_parser *p)
{
    const size_t left = p->full_temp_count;
    wasmicc_cx_expr *lhs;
    wasmicc_c_binop op;
    p->nesting++;
    lhs = cx_parse_cond(p);
    if (peek_assignop(p, &op)) {
        const size_t right = p->full_temp_count;
        wasmicc_span sp = cx_peek(p)->span;
        wasmicc_cx_expr *rhs;
        cx_advance(p);
        rhs = cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)
            ? parse_braced_list(p) : cx_parse_assign(p);
        lhs = cx_build_assign(p, op, lhs, rhs, sp);
        /* An object that the assignment itself returns is made last. */
        cx_swap_temps(p, left, right, p->full_temp_count -
                      (size_t)(cx_is_class_prvalue(lhs) && wasmicc_cx_type_has_dtor(lhs->type)));
    }
    p->nesting--;
    return lhs;
}

/* Builds "a, b". */
static wasmicc_cx_expr *comma_expr(cx_parser *p, wasmicc_cx_expr *e, wasmicc_cx_expr *rhs, wasmicc_span sp)
{
    wasmicc_cx_expr *op_args[2] = { e, rhs };
    wasmicc_cx_expr *res = cx_try_overloaded_op(p, "operator,", op_args, 2u, sp);
    wasmicc_cx_expr *n;
    int is_object;
    if (res != NULL) return res;
    n = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
    is_object = cx_type_is_record(rhs->type) && !cx_is_class_prvalue(rhs);
    n->as.binary.op = WASMICC_CBIN_COMMA;
    n->as.binary.lhs = e;
    n->as.binary.rhs = is_object ? cx_make_addr_of(p, rhs, sp) : cx_take_prvalue(p, rhs);
    n->type = n->as.binary.rhs->type;
    if (!is_object) return cx_own_result(p, n);
    e = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
    e->as.unary.op = WASMICC_CUNOP_DEREF;
    e->as.unary.operand = n;
    e->type = rhs->type;
    e->is_xvalue = rhs->is_xvalue;
    return e;
}

wasmicc_cx_expr *cx_parse_expr(cx_parser *p)
{
    wasmicc_cx_expr *e = cx_parse_assign(p);
    while (cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) {
        wasmicc_span sp = cx_peek_n(p, -1)->span;
        e = comma_expr(p, e, cx_parse_assign(p), sp);
    }
    return e;
}

/* ---------- Initializer Lists ---------- */

/* Parses (a, b), {a, b}, = {a, b} or = a after a declared name; returns 0 when there is none. */
int cx_parse_init_clause(cx_parser *p, wasmicc_cx_expr ***out_args, size_t *out_cnt, cx_init_form *out_form)
{
    *out_args = NULL;
    *out_cnt = 0u;
    *out_form = CXINIT_DEFAULT;
    if (cx_match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
        if (cx_match_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
            *out_form = CXINIT_COPY_LIST;
            cx_parse_arg_list(p, WASMICC_CPPPUNCT_RBRACE, out_args, out_cnt);
            return 1;
        }
        *out_form = CXINIT_COPY;
        *out_args = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_expr *));
        (*out_args)[0] = cx_parse_assign(p);
        *out_cnt = 1u;
        return 1;
    }
    if (cx_match_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
        *out_form = CXINIT_DIRECT;
        cx_parse_arg_list(p, WASMICC_CPPPUNCT_RPAREN, out_args, out_cnt);
        return 1;
    }
    if (cx_match_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        *out_form = CXINIT_LIST;
        cx_parse_arg_list(p, WASMICC_CPPPUNCT_RBRACE, out_args, out_cnt);
        return 1;
    }
    return 0;
}

/* ---------- Statements & Declarations ---------- */

void cx_append_stmt(cx_parser *p, wasmicc_cx_stmt ***arr, size_t *cnt, size_t *cap, wasmicc_cx_stmt *s)
{
    if (*cnt == *cap) {
        size_t nc = *cap == 0u ? 16u : *cap * 2u;
        wasmicc_cx_stmt **na = (wasmicc_cx_stmt **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_stmt *));
        if (na == NULL) return;
        if (*cnt > 0u) memcpy(na, *arr, *cnt * sizeof(wasmicc_cx_stmt *));
        *arr = na; *cap = nc;
    }
    (*arr)[(*cnt)++] = s;
}

static cx_namespace *parse_ns_path(cx_parser *p)
{
    cx_namespace *cur = NULL;
    if (cx_match_punct(p, WASMICC_CPPPUNCT_COLONCOLON)) {
        cur = p->global_ns;
    }
    if (cx_peek(p)->kind != WASMICC_TOK_IDENT) {
        cx_error_at(p, cx_peek(p)->span, "expected the name of a namespace", NULL);
        return NULL;
    }
    {
        const char *seg = cx_advance(p)->text;
        const int is_first = cur == NULL;
        cur = is_first ? cx_lookup_ns_unqual(p, seg) : cx_find_child_ns(cur, seg, 1, 0);
        if (is_first && cur == NULL && strcmp(seg, "std") == 0) { /* no header opened it yet */
            for (cur = p->cur_ns; cur->parent != NULL; cur = cur->parent) {}
            cur = cx_get_or_create_ns(p, cur, seg, 0, 0);
        }
    }
    while (cur != NULL && cx_match_punct(p, WASMICC_CPPPUNCT_COLONCOLON)) {
        if (cx_peek(p)->kind != WASMICC_TOK_IDENT) {
            cx_error_at(p, cx_peek(p)->span, "expected the name of a namespace", NULL);
            return NULL;
        }
        cur = cx_find_child_ns(cur, cx_advance(p)->text, 1, 0);
    }
    if (cur == NULL) {
        cx_error_with(p, cx_peek_n(p, -1)->span, "'%1' is not a namespace", NULL, cx_peek_n(p, -1)->text, NULL, NULL);
    }
    return cur;
}

/* Handles 'using ns::name' where the path is only namespaces; returns 0 to try other forms. */
static int parse_using_ns_member(cx_parser *p)
{
    size_t saved = p->pos;
    const char *name = NULL;
    cx_namespace *cur = NULL;
    if (cx_match_punct(p, WASMICC_CPPPUNCT_COLONCOLON)) cur = p->global_ns;
    while (cx_peek(p)->kind == WASMICC_TOK_IDENT && cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
           cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_COLONCOLON) {
        const char *seg = cx_peek(p)->text;
        cur = cur == NULL ? cx_lookup_ns_unqual(p, seg) : cx_find_child_ns(cur, seg, 1, 0);
        if (cur == NULL) break;
        cx_advance(p);
        cx_advance(p);
    }
    if (cur != NULL) {
        if (cx_match_kw(p, WASMICC_CPPKW_OPERATOR)) name = cx_parse_operator_name(p);
        else if (cx_peek(p)->kind == WASMICC_TOK_IDENT) name = cx_advance(p)->text;
        if (cx_import_name(p, cur, name)) return 1;
    }
    p->pos = saved;
    return 0;
}

static void parse_using(cx_parser *p)
{
    const wasmicc_span sp = cx_advance(p)->span; /* 'using' */
    if (cx_match_kw(p, WASMICC_CPPKW_NAMESPACE)) {
        cx_namespace *target = parse_ns_path(p);
        if (target != NULL) cx_scope_add_using_ns(p, p->scope, target);
        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after using-directive", "insert ';'");
        return;
    }
    if (cx_peek(p)->kind == WASMICC_TOK_IDENT && cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
        cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_ASSIGN) {
        const wasmicc_tok *alias = cx_advance(p);
        const wasmicc_cx_type *ty;
        cx_advance(p); /* '=' */
        ty = cx_parse_typename(p);
        (void)check_name_free(p, alias->text, WASMICC_CXSYM_TYPEDEF, ty, alias->span);
        cx_insert_sym(p, alias->text, ty, WASMICC_CXSYM_TYPEDEF, sp);
        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after 'using'", "insert ';'");
        return;
    }
    for (;;) {
        wasmicc_cx_sym *qsym = NULL;
        const wasmicc_cx_type *qet = NULL;
        int64_t qev = 0;
        int qiev = 0;
        size_t qend = 0u;
        cx_match_kw(p, WASMICC_CPPKW_TYPENAME);
        if (parse_using_ns_member(p)) {
            /* every overload and template of the name is now in scope */
        } else if (cx_resolve_qualified_at(p, p->pos, &qend, &qsym, &qet, &qev, &qiev)) {
            p->pos = qend;
            if (qsym != NULL) {
                cx_insert_existing_sym(p, p->scope, qsym);
            } else if (qiev && qend > 0u) {
                const char *ename = p->toks[qend - 1u].text;
                wasmicc_cx_sym *es = cx_insert_sym(p, ename, qet, WASMICC_CXSYM_ENUM_CONST, sp);
                if (es != NULL) {
                    es->enum_val = qev;
                    es->has_const_int = 1;
                    es->const_int_val = qev;
                }
            }
        } else {
            report_qualified(p, p->pos + (size_t)cx_at_punct(p, WASMICC_CPPPUNCT_COLONCOLON));
            cx_error_at(p, sp, "this name was not declared", NULL);
            return;
        }
        if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
    }
    cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after using-declaration", "insert ';'");
}

static void parse_static_assert(cx_parser *p)
{
    wasmicc_span sp = cx_advance(p)->span; /* 'static_assert' */
    wasmicc_cx_expr *ce;
    const char *msg = NULL;
    int64_t val = 0;
    cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '(' after 'static_assert'", "insert '('");
    sp = cx_peek(p)->span;
    ce = cx_parse_cond(p);
    if (cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) {
        if (cx_peek(p)->kind == WASMICC_TOK_STR_LIT) {
            wasmicc_cx_expr *me = cx_parse_string(p);
            msg = me->as.str_lit.bytes;
        }
    }
    cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
    cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after static_assert", "insert ';'");
    if (!cx_eval_const(p, ce, &val)) {
        cx_error_constant(p, ce, sp, "the condition of static_assert must be a constant");
    } else if (val == 0) {
        cx_error_with(p, sp, msg == NULL || msg[0] == '\0' ? "static_assert failed" : cx_in_library(p, sp) ? "%1" : "static_assert failed: %1",
                      NULL, msg, NULL, NULL);
    }
}

static int parens_have_init_semi(const cx_parser *p)
{
    size_t pos = p->pos;
    int pd = 0, bd = 0, ad = 0, has_semi = 0;
    while (pos < p->count && p->toks[pos].kind != WASMICC_TOK_EOF) {
        const wasmicc_tok *tk = &p->toks[pos];
        if (tk->kind == WASMICC_TOK_PUNCT) {
            if (tk->subkind == WASMICC_CPPPUNCT_LPAREN) pd++;
            else if (tk->subkind == WASMICC_CPPPUNCT_RPAREN) {
                if (pd == 0) return has_semi;
                pd--;
            } else if (tk->subkind == WASMICC_CPPPUNCT_LBRACKET) bd++;
            else if (tk->subkind == WASMICC_CPPPUNCT_RBRACKET && bd > 0) bd--;
            else if (tk->subkind == WASMICC_CPPPUNCT_LBRACE) ad++;
            else if (tk->subkind == WASMICC_CPPPUNCT_RBRACE && ad-- == 0) return 0; /* the ')' is missing */
            else if (pd == 0 && bd == 0 && ad == 0 && tk->subkind == WASMICC_CPPPUNCT_SEMI) has_semi = 1;
        }
        pos++;
    }
    return 0;
}

static int find_range_for_colon(const cx_parser *p, size_t *out_colon_pos)
{
    size_t pos = p->pos;
    int pd = 0, bd = 0, ad = 0, questions = 0;
    while (pos < p->count && p->toks[pos].kind != WASMICC_TOK_EOF) {
        const wasmicc_tok *tk = &p->toks[pos];
        if (tk->kind == WASMICC_TOK_PUNCT) {
            if (tk->subkind == WASMICC_CPPPUNCT_LPAREN) pd++;
            else if (tk->subkind == WASMICC_CPPPUNCT_RPAREN) {
                if (pd == 0) return 0;
                pd--;
            } else if (tk->subkind == WASMICC_CPPPUNCT_LBRACKET) bd++;
            else if (tk->subkind == WASMICC_CPPPUNCT_RBRACKET && bd > 0) bd--;
            else if (tk->subkind == WASMICC_CPPPUNCT_LBRACE) ad++;
            else if (tk->subkind == WASMICC_CPPPUNCT_RBRACE && ad > 0) ad--;
            else if (pd == 0 && bd == 0 && ad == 0) {
                if (tk->subkind == WASMICC_CPPPUNCT_SEMI) return 0;
                if (tk->subkind == WASMICC_CPPPUNCT_QUESTION) questions++;
                else if (tk->subkind == WASMICC_CPPPUNCT_COLON && questions > 0) questions--;
                else if (tk->subkind == WASMICC_CPPPUNCT_COLON) {
                    *out_colon_pos = pos;
                    return 1;
                }
            }
        }
        pos++;
    }
    return 0;
}

static void skip_stmt_balanced(cx_parser *p)
{
    if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        size_t bs = 0u, be = 0u;
        cx_skip_braced_range(p, &bs, &be);
        return;
    }
    while (!cx_at_eof(p)) {
        if (cx_match_kw(p, WASMICC_CPPKW_IF)) {
            if (cx_match_kw(p, WASMICC_CPPKW_CONSTEXPR)) {}
            if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) cx_skip_balanced_parens(p);
            skip_stmt_balanced(p);
            if (cx_match_kw(p, WASMICC_CPPKW_ELSE)) skip_stmt_balanced(p);
            return;
        }
        if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) { cx_skip_balanced_parens(p); continue; }
        if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
            size_t bs = 0u, be = 0u;
            cx_skip_braced_range(p, &bs, &be);
            return;
        }
        if (cx_match_punct(p, WASMICC_CPPPUNCT_SEMI)) return;
        cx_advance(p);
    }
}

/* Sets the result type for the body that follows: ret, or what its return statements give in place of auto. */
void cx_begin_result(cx_parser *p, const wasmicc_cx_type *ret, int is_auto, int is_decltype_auto)
{
    p->deduce_ret_auto = !is_auto ? 0 : is_decltype_auto ? 2 : 1;
    p->deduce_ret_shape = ret;
    p->deduced_ret_type = NULL;
    p->cur_ret_type = is_auto ? NULL : ret;
    if (!is_auto && cx_type_is_record(ret)) (void)cx_require_class(p, ret, cx_peek(p)->span);
}

/* The result type for "return re;" in a function declared with auto, such as "const auto &f()". */
static const wasmicc_cx_type *deduce_return_expr_type(cx_parser *p, const wasmicc_cx_expr *re)
{
    const wasmicc_cx_type *shape = p->deduce_ret_shape, *inner = shape;
    cx_decl_specs ds;
    memset(&ds, 0, sizeof(ds));
    ds.is_decltype_auto = p->deduce_ret_auto == 2;
    while (inner != NULL && (wasmicc_cx_type_is_ref(inner) || inner->kind == WASMICC_CX_PTR)) inner = inner->pointee;
    if (inner != NULL && inner != shape) {
        ds.auto_const = inner->is_const;
        ds.auto_vol = inner->is_volatile;
    }
    return cx_deduce_auto_type(p, &ds, shape, re);
}

static wasmicc_cx_stmt *parse_stmt(cx_parser *p);static wasmicc_cx_stmt *parse_stmt(cx_parser *p);

/* Has the caller's result hold local x, unless another object of that type is alive at a return. */
static void claim_result(const cx_parser *p, const wasmicc_cx_type *rt, wasmicc_cx_sym *x)
{
    const cx_scope *s;
    size_t i;
    for (s = p->scope; s != NULL; s = s->parent) {
        for (i = 0u; i < s->sym_count; ++i) {
            wasmicc_cx_sym *o = s->syms[i];
            if (o != x && o->kind == WASMICC_CXSYM_LOCAL && cx_type_is_record(o->type) &&
                wasmicc_cx_type_equal_unqual(o->type, rt)) {
                o->nrvo = -1;
            }
        }
        if (s->kind == CXSCOPE_FUNC) break;
    }
    if (x != NULL && x->nrvo == 0) x->nrvo = 1;
}

/* The local variable or parameter that "return e;" names, else NULL. */
static wasmicc_cx_sym *returned_local(const wasmicc_cx_expr *e)
{
    wasmicc_cx_sym *s = e->kind == WASMICC_CXEXPR_IDENT ? e->as.ident.sym : NULL;
    if (s == NULL || s->is_static || s->is_extern || !cx_type_is_record(s->type)) return NULL;
    return s->kind == WASMICC_CXSYM_LOCAL || s->kind == WASMICC_CXSYM_PARAM ? s : NULL;
}

/* Converts e to the class type rt that the function returns. */
static wasmicc_cx_expr *return_object(cx_parser *p, const wasmicc_cx_type *rt, wasmicc_cx_expr *e, wasmicc_span sp)
{
    if (e->kind == WASMICC_CXEXPR_BRACED_INIT) {
        e = cx_make_object(p, rt, e->as.braced_init.elems, e->as.braced_init.elem_count, CXINIT_COPY_LIST, sp);
    } else if (cx_type_is_nontrivial(rt) || e->type == NULL || !wasmicc_cx_type_equal_unqual(e->type, rt)) {
        if (returned_local(e) != NULL) e = cx_make_xvalue_wrap(p, e, sp);
        e = cx_make_object(p, rt, &e, 1u, CXINIT_COPY, sp);
    }
    return cx_take_prvalue(p, e);
}

static wasmicc_cx_stmt *parse_return(cx_parser *p, wasmicc_span sp)
{
    wasmicc_cx_stmt *blk = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
    wasmicc_cx_stmt *ret_s = cx_alloc_stmt(p, WASMICC_CXSTMT_RETURN, sp);
    size_t cap = 0u, mark = p->full_temp_count;
    const wasmicc_cx_type *rt;
    wasmicc_cx_expr *e;
    wasmicc_cx_sym *x = NULL, *res;
    wasmicc_cx_stmt *decl;
    if (cx_match_punct(p, WASMICC_CPPPUNCT_SEMI)) {
        if (p->cur_ret_type != NULL && p->cur_ret_type->kind != WASMICC_CX_VOID && !cx_type_is_dependent(p->cur_ret_type)) {
            cx_error_types(p, sp, "this function must return a value of type '%1'", NULL, p->cur_ret_type, NULL);
        }
        if (p->cur_ret_type == NULL && p->deduce_ret_auto) {
            p->deduced_ret_type = wasmicc_cx_type_prim(WASMICC_CX_VOID);
            p->cur_ret_type = p->deduced_ret_type;
        }
        cx_emit_unwind_dtors(p, CXSCOPE_FUNC, &blk->as.block.stmts, &blk->as.block.count, &cap, sp);
        if (blk->as.block.count == 0u) return ret_s;
        cx_append_stmt(p, &blk->as.block.stmts, &blk->as.block.count, &cap, ret_s);
        return blk;
    }
    e = parse_init_value(p);
    if (cx_at_punct(p, WASMICC_CPPPUNCT_COMMA)) {
        while (cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) e = comma_expr(p, e, cx_parse_assign(p), sp);
    }
    if (p->cur_ret_type == NULL && p->deduce_ret_auto) {
        p->deduced_ret_type = deduce_return_expr_type(p, e);
        p->cur_ret_type = p->deduced_ret_type;
    } else if (p->deduce_ret_auto && p->deduced_ret_type != NULL && e->type != NULL && p->deduced_ret_type->kind != WASMICC_CX_VOID &&
               e->kind != WASMICC_CXEXPR_OVERLOAD_SET && e->kind != WASMICC_CXEXPR_BRACED_INIT && !cx_type_is_dependent(e->type)) {
        const wasmicc_cx_type *next = deduce_return_expr_type(p, e);
        if (!wasmicc_cx_type_equal_unqual(next, p->deduced_ret_type)) {
            cx_error_types(p, e->span, "this returns '%1', but an earlier 'return' gives '%2'", "write the return type",
                           next, p->deduced_ret_type);
        }
    }
    rt = p->cur_ret_type != NULL ? p->cur_ret_type : e->type;
    cx_complete_class(p, rt, sp);
    cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after return", "insert ';'");
    if (rt->kind == WASMICC_CX_VOID) {
        if (e->type != NULL && e->type->kind != WASMICC_CX_VOID && !cx_type_is_dependent(e->type)) {
            cx_error_always(p, e->span, "a function that returns void cannot return a value", NULL);
        }
        wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
        es->as.expr_stmt.expr = cx_wrap_full_expr_temps(p, e, mark, 1, sp);
        cx_append_stmt(p, &blk->as.block.stmts, &blk->as.block.count, &cap, es);
        cx_emit_unwind_dtors(p, CXSCOPE_FUNC, &blk->as.block.stmts, &blk->as.block.count, &cap, sp);
        cx_append_stmt(p, &blk->as.block.stmts, &blk->as.block.count, &cap, ret_s);
        return blk;
    }
    if (cx_type_is_record(rt)) {
        rt = wasmicc_cx_type_unqual(p->arena, rt);
        x = returned_local(e);
        if (x != NULL && (x->kind != WASMICC_CXSYM_LOCAL || !cx_type_is_nontrivial(rt) ||
                          !wasmicc_cx_type_equal_unqual(x->type, rt))) {
            x = NULL;
        }
        claim_result(p, rt, x);
        e = return_object(p, rt, e, e->span);
    } else {
        const wasmicc_span vsp = e->span;
        e = cx_convert_arg(p, rt, e);
        cx_check_assign_types(p, rt, e, vsp);
    }
    e = cx_wrap_full_expr_temps(p, e, mark, 0, sp);
    if (x == NULL && !cx_has_active_dtors_to_func(p)) {
        ret_s->as.ret_stmt.expr = e;
        return ret_s;
    }
    res = cx_new_local(p, "_ret", cx_type_is_record(rt) ? rt : e->type);
    if (cx_type_is_record(rt)) {
        res->is_elided = 1;
        res->nrvo = 1;
    }
    decl = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
    decl->as.var_decl.sym = res;
    decl->as.var_decl.init = e;
    if (x != NULL) decl = cx_unless_nrvo(p, x, decl);
    cx_append_stmt(p, &blk->as.block.stmts, &blk->as.block.count, &cap, decl);
    cx_emit_unwind_dtors_skip(p, CXSCOPE_FUNC, x, &blk->as.block.stmts, &blk->as.block.count, &cap, sp);
    ret_s->as.ret_stmt.expr = cx_ident_of(p, res, sp);
    cx_append_stmt(p, &blk->as.block.stmts, &blk->as.block.count, &cap, ret_s);
    return blk;
}

/* ---------- Local variables ---------- */

/* The object that variable sym names. */
static wasmicc_cx_expr *use_var(cx_parser *p, wasmicc_cx_sym *sym, wasmicc_span sp)
{
    wasmicc_cx_expr *id = cx_ident_of(p, sym, sp), *d;
    if (!wasmicc_cx_type_is_ref(sym->type)) return id;
    d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
    d->as.unary.op = WASMICC_CUNOP_DEREF;
    d->as.unary.operand = id;
    d->type = sym->type->pointee;
    return d;
}

/* The classes that holds_list is looking into. */
typedef struct list_path {
    const wasmicc_cx_type *ty;
    const struct list_path *up;
} list_path;

/* Says whether ty is an initializer list, refers to one, or is an aggregate with one inside. */
static int holds_list(const wasmicc_cx_type *ty, const list_path *up, int *io_loops)
{
    const list_path *q;
    list_path here;
    size_t i;
    int found = 0;
    if (cx_is_init_list_type(ty, NULL)) return 1;
    ty = wasmicc_cx_type_strip_ref(ty);
    while (ty != NULL && ty->kind == WASMICC_CX_ARRAY) ty = ty->elem;
    if (cx_is_init_list_type(ty, NULL)) return 1;
    if (!cx_type_is_record(ty) || !cx_is_aggregate_ty(ty)) return 0;
    if (cx_known_fact(ty, CXFACT_HOLDS_LIST, &found)) return found;
    for (q = up; q != NULL; q = q->up) {
        if (!wasmicc_cx_type_equal_unqual(q->ty, ty)) continue;
        *io_loops = 1; /* a "no" now says nothing about the classes in between */
        return 0;
    }
    here.ty = ty;
    here.up = up;
    for (i = 0u; i < ty->field_count && !found; ++i) found = holds_list(ty->field_types[i], &here, io_loops);
    return found || !*io_loops ? cx_keep_fact(ty, CXFACT_HOLDS_LIST, found) : 0;
}

int cx_holds_list(const wasmicc_cx_type *ty)
{
    int loops = 0;
    return holds_list(ty, NULL, &loops);
}

/* Declares and initialises sym, whose initialiser started at temporary mark. */
static void init_local(
    cx_parser *p, const cx_stmt_list *out, wasmicc_cx_sym *sym, wasmicc_cx_expr **args, size_t acnt,
    cx_init_form form, size_t mark, wasmicc_span sp)
{
    size_t start = *out->cnt;
    wasmicc_cx_stmt *decl;
    if (sym->is_static) {
        cx_init_local_static(p, out, sym, args, acnt, form, mark, sp);
        return;
    }
    cx_init_variable(p, out, sym, args, acnt, form, sp);
    decl = (*out->stmts)[start];
    decl->as.var_decl.init = cx_record_constant(p, sym, decl->as.var_decl.init, out, start + 1u, sp);
    if (wasmicc_cx_type_is_ref(sym->type)) cx_extend_temp(p, decl->as.var_decl.init);
    else cx_register_scope_dtor(p, sym, sym->type);
    if (cx_holds_list(sym->type)) cx_extend_list_arrays(p, mark);
    cx_finish_temps(p, mark, out, start, sp);
}

/* Reports a name that this block or the parameters of its function declare already; sym is the new one. */
static void check_new_name(cx_parser *p, const cx_declarator *decl, const cx_decl_specs *ds, const wasmicc_cx_sym *sym)
{
    if (ds->is_inline && decl->type != NULL && decl->type->kind != WASMICC_CX_FUNC) {
        cx_error_always(p, decl->span, "a variable inside a function cannot be inline", "remove 'inline'");
    }
    const cx_scope *s = p->scope;
    size_t i;
    int is_params = 0;
    if (ds->is_extern || decl->type == NULL || decl->type->kind == WASMICC_CX_FUNC || decl->name == NULL) return;
    for (;; s = s->parent, is_params = 1) {
        for (i = 0u; i < s->sym_count; ++i) {
            const wasmicc_cx_sym *o = s->syms[i];
            if (o == sym || is_class_name(o) || o->name == NULL || o->is_extern || strcmp(o->name, decl->name) != 0 ||
                (o->kind != WASMICC_CXSYM_LOCAL && o->kind != WASMICC_CXSYM_PARAM &&
                 (is_params || (o->kind != WASMICC_CXSYM_TYPEDEF && o->kind != WASMICC_CXSYM_ENUM_CONST))) ||
                cx_type_is_dependent(o->type)) {
                continue;
            }
            cx_error_with(p, decl->span, is_params ? "'%1' is already a parameter of this function"
                                                   : "'%1' is already declared in this block", NULL, decl->name, NULL, NULL);
            return;
        }
        if (is_params || s->parent == NULL || s->parent->kind != CXSCOPE_FUNC) return;
    }
}

/* Reports a variable whose type needs a value when it has none, or cannot have one; 0 after an error. */
static int check_var_start(cx_parser *p, const cx_decl_specs *ds, const cx_declarator *decl, int has_init)
{
    const wasmicc_cx_type *ty = decl->type, *elem = ty;
    const char *msg = NULL;
    if (ty == NULL || decl->name == NULL || cx_type_is_dependent(ty)) return 1;
    while (elem->kind == WASMICC_CX_ARRAY) elem = elem->elem;
    if (elem->kind == WASMICC_CX_VOID) msg = "'%1' cannot have type 'void'";
    else if (has_init || ds->is_extern) return 1;
    else if (ds->is_auto && ty->kind != WASMICC_CX_FUNC) msg = "'%1' is auto, so it needs a value here";
    else if (wasmicc_cx_type_is_ref(ty)) msg = "'%1' is a reference, so it needs a value here";
    else if (ds->is_constexpr && wasmicc_cx_type_is_scalar(elem)) msg = "'%1' is constexpr, so it needs a value here";
    else if (elem->is_const && wasmicc_cx_type_is_scalar(elem)) msg = "'%1' is const, so it needs a value here";
    if (msg == NULL) return 1;
    cx_error_with(p, decl->span, msg, NULL, decl->name, NULL, NULL);
    return 0;
}

/* Records a variable that gets its value here. */
static void note_started(cx_parser *p, const char *name)
{
    cx_scope *s = p->scope;
    if (s->started_count == s->started_cap) {
        const size_t nc = s->started_cap == 0u ? 8u : s->started_cap * 2u;
        cx_started_var *nv = (cx_started_var *)wasmicc_arena_alloc(p->arena, nc * sizeof(*nv));
        if (s->started_count > 0u) memcpy(nv, s->started, s->started_count * sizeof(*nv));
        s->started = nv;
        s->started_cap = nc;
    }
    s->started[s->started_count].name = name;
    s->started[s->started_count].pos = p->pos;
    s->started[s->started_count++].is_reported = 0;
}

/* Says whether the statements from start on do more than declare a variable without a value. */
static int gets_value(const cx_stmt_list *out, size_t start)
{
    const wasmicc_cx_stmt *first = (*out->stmts)[start];
    return *out->cnt > start + 1u || first->kind != WASMICC_CXSTMT_VAR_DECL || first->as.var_decl.init != NULL;
}

/* What auto stands for in one variable; is_plain when the variable is neither a pointer nor a reference. */
typedef struct cx_auto_part {
    const wasmicc_cx_type *type;
    int is_plain;
} cx_auto_part;

/* Reports a variable whose auto is not the type that the first one of its declaration gave. */
static void check_same_auto(
    cx_parser *p, const cx_decl_specs *ds, const wasmicc_cx_type *shape, const cx_declarator *decl, cx_auto_part *first)
{
    const wasmicc_cx_type *ty = decl->type;
    int is_plain = 1;
    if (!ds->is_auto || ds->is_decltype_auto || shape == NULL || ty == NULL || shape->kind == WASMICC_CX_FUNC ||
        cx_type_is_dependent(ty)) {
        return;
    }
    if (wasmicc_cx_type_is_ref(shape) && wasmicc_cx_type_is_ref(ty)) {
        shape = shape->pointee;
        ty = ty->pointee;
        is_plain = 0;
    }
    if (shape->kind == WASMICC_CX_PTR && ty->kind == WASMICC_CX_PTR) {
        ty = ty->pointee;
        is_plain = 0;
    }
    if (first->type == NULL) {
        first->type = ty;
        first->is_plain = is_plain;
    } else if (!wasmicc_cx_type_equal_unqual(first->type, ty) ||
               (!is_plain && !first->is_plain && first->type->is_const != ty->is_const)) {
        cx_error_with(p, decl->span, "auto means '%1' in this declaration, but '%2' for '%3'", "declare '%3' on its own",
                      cx_type_text(p, first->type), cx_type_text(p, ty), decl->name);
    }
}

/* Declares one local variable; value is its initialiser unless that follows in the program. */
static wasmicc_cx_sym *declare_local(
    cx_parser *p, const cx_decl_specs *ds, cx_declarator *decl, wasmicc_cx_expr *value, size_t mark,
    const cx_stmt_list *out)
{
    wasmicc_cx_expr **args = &value;
    size_t acnt = 1u;
    size_t start;
    cx_init_form form = CXINIT_COPY;
    int late = ds->is_auto || ds->ctad_td != NULL, has_init = value != NULL;
    cx_decl_specs own = *ds;
    cx_attrs attrs = ds->attrs;
    wasmicc_cx_sym *sym = late ? NULL : cx_insert_sym(p, decl->name, decl->type, WASMICC_CXSYM_LOCAL, decl->span);
    if (decl->type != NULL && decl->type->kind == WASMICC_CX_FUNC && cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        size_t bs, be;
        cx_error_always(p, cx_peek(p)->span, "a function cannot be defined inside another function", "use a lambda");
        cx_skip_braced_range(p, &bs, &be);
    }
    check_new_name(p, decl, ds, sym);
    parse_attributes(p, &attrs);
    if (value == NULL) has_init = cx_parse_init_clause(p, &args, &acnt, &form);
    if (!check_var_start(p, ds, decl, has_init)) {
        if (sym == NULL) sym = cx_insert_sym(p, decl->name, decl->type, WASMICC_CXSYM_LOCAL, decl->span);
        if (sym != NULL) sym->type = cx_unknown_type(p);
        return sym;
    }
    decl->type = cx_complete_decl_type(p, ds, decl->type, &args, &acnt, &form, decl->span);
    if (late) sym = cx_insert_sym(p, decl->name, decl->type, WASMICC_CXSYM_LOCAL, decl->span);
    if (sym == NULL) return NULL;
    sym->type = decl->type;
    take_align(&own, &attrs, decl->type);
    cx_set_align(p, sym, &own);
    sym->is_static = ds->is_static;
    sym->is_extern = ds->is_extern;
    sym->is_constexpr = ds->is_constexpr;
    if (!has_init && (ds->is_extern || decl->type->kind == WASMICC_CX_FUNC)) {
        wasmicc_cx_stmt *vd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, decl->span);
        vd->as.var_decl.sym = sym;
        cx_append_stmt(p, out->stmts, out->cnt, out->cap, vd);
        return sym;
    }
    if (!cx_require_class(p, decl->type, decl->span)) {
        if (p->soft_mode == CXSOFT_NONE) sym->type = cx_unknown_type(p);
        return sym;
    }
    if (cx_type_is_record(decl->type) && decl->type->cls != NULL && decl->type->cls->is_abstract) {
        cx_error_abstract(p, decl->type, decl->span);
    }
    start = *out->cnt;
    init_local(p, out, sym, args, acnt, form, mark, decl->span);
    if (!sym->is_static && (has_init || gets_value(out, start))) note_started(p, decl->name);
    if (p->is_quiet && p->soft_mode == CXSOFT_NONE) sym->type = cx_unknown_type(p);
    return sym;
}

/* Says whether "[a, b]", "&[a, b]" or "&&[a, b]" follows auto. */
static int at_bindings(const cx_parser *p, const cx_decl_specs *ds)
{
    if (!ds->is_auto) return 0;
    if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACKET)) return 1;
    return (cx_at_punct(p, WASMICC_CPPPUNCT_AMP) || cx_at_punct(p, WASMICC_CPPPUNCT_ANDAND)) &&
           cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT && cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LBRACKET;
}

/* The number of parts that std::tuple_size gives for class ty, or -1 when it says nothing about ty. */
static int64_t tuple_parts(cx_parser *p, const wasmicc_cx_type *ty, wasmicc_span sp)
{
    const wasmicc_cx_type *info;
    const wasmicc_cx_member *m;
    wasmicc_cx_targ_desc arg;
    int64_t n = -1;
    memset(&arg, 0, sizeof(arg));
    arg.type = ty;
    arg.tparam_idx = -1;
    info = cx_std_class(p, "tuple_size", &arg, 1u, sp);
    m = info != NULL ? cx_find_member_in_hierarchy(info, "value", WASMICC_CXMEM_STATIC_VAR, NULL, NULL) : NULL;
    if (m == NULL || m->sym == NULL) return -1;
    cx_use_fn(p, m->sym, sp);
    if (!cx_eval_int(cx_ident_of(p, m->sym, sp), &n) || n < 0) {
        cx_error_always(p, sp, "std::tuple_size of this class is not a constant", NULL);
    }
    return n;
}

/* Calls get<k>() for part k of obj, as a member function if the class has one. */
static wasmicc_cx_expr *tuple_get(
    cx_parser *p, wasmicc_cx_expr *obj, const wasmicc_cx_type *ty, const wasmicc_cx_targ_desc *k, wasmicc_span sp)
{
    cx_template_def *td = cx_find_class_member_template(ty, "get");
    wasmicc_cx_sym **cands = NULL;
    size_t cnt = 0u, cap = 0u;
    if (td != NULL && td->kind == CXTMPL_FUNC && td->param_count > 0u && td->params[0].kind == CXTP_NONTYPE) {
        return cx_resolve_and_build_call_tmpl(p, NULL, 0u, td, k, 1u, cx_make_addr_of(p, obj, sp),
                                              obj->type, cx_is_lvalue_expr(obj), 0, NULL, 0u, sp);
    }
    td = NULL;
    cx_collect_adl_cands_for_type(p, ty, "get", &cands, &cnt, &cap, &td);
    if (td == NULL) {
        cx_error_always(p, sp, "this class has std::tuple_size but no get()", NULL);
        return cx_int_lit(p, 0, wasmicc_cx_type_prim(WASMICC_CX_INT), sp);
    }
    return cx_resolve_and_build_call_tmpl(p, NULL, 0u, td, k, 1u, NULL, NULL, 0, 0, &obj, 1u, sp);
}

/* Declares a name for part k of whole, whose class ty describes its parts with std::tuple_size. */
static void bind_tuple_part(
    cx_parser *p, const cx_stmt_list *out, wasmicc_cx_sym *whole, const wasmicc_cx_type *ty, size_t k,
    const wasmicc_tok *name, size_t mark)
{
    wasmicc_cx_expr *obj = use_var(p, whole, name->span), *part;
    const wasmicc_cx_type *info, *pt, *declared;
    const wasmicc_cx_member *m;
    wasmicc_cx_targ_desc args[2];
    wasmicc_cx_sym *sym;
    memset(args, 0, sizeof(args));
    args[0].kind = 1;
    args[0].val = (int64_t)k;
    args[0].val_ty = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
    args[0].tparam_idx = -1;
    args[1].type = ty;
    args[1].tparam_idx = -1;
    info = cx_std_class(p, "tuple_element", args, 2u, name->span);
    m = info != NULL ? cx_find_member_in_hierarchy(info, "type", WASMICC_CXMEM_TYPEDEF, NULL, NULL) : NULL;
    if (m == NULL) {
        cx_error_always(p, name->span, "std::tuple_element gives no type for this part", NULL);
        return;
    }
    pt = m->type;
    if (obj->type->is_const && !wasmicc_cx_type_is_ref(pt)) pt = cx_const_object(p, pt);
    declared = pt;
    if (whole->type->kind != WASMICC_CX_LREF) obj = cx_make_xvalue_wrap(p, obj, name->span);
    part = tuple_get(p, obj, ty, &args[0], name->span);
    if (!wasmicc_cx_type_is_ref(pt)) {
        pt = cx_is_lvalue_expr(part) ? wasmicc_cx_type_lref(p->arena, pt) : wasmicc_cx_type_rref(p->arena, pt);
    }
    sym = cx_insert_sym(p, name->text, pt, WASMICC_CXSYM_LOCAL, name->span);
    sym->binding_type = declared;
    init_local(p, out, sym, &part, 1u, CXINIT_COPY, mark, name->span);
}

/* Declares names of a structured binding with an error. */
static void bind_unknown(cx_parser *p, const wasmicc_tok *const *names, size_t n)
{
    size_t k;
    for (k = 0u; k < n; ++k) (void)cx_insert_sym(p, names[k]->text, cx_unknown_type(p), WASMICC_CXSYM_LOCAL, names[k]->span);
}

/* Declares a structured binding; value is its initialiser unless that follows in the program. */
static void declare_bindings(
    cx_parser *p, const cx_decl_specs *ds, wasmicc_cx_expr *value, size_t mark, const cx_stmt_list *out)
{
    int ref = cx_match_punct(p, WASMICC_CPPPUNCT_AMP) ? 1 : cx_match_punct(p, WASMICC_CPPPUNCT_ANDAND) ? 2 : 0;
    wasmicc_span sp = cx_peek(p)->span;
    const wasmicc_tok **names = NULL;
    size_t name_cap = 0u;
    const wasmicc_cx_type *ty = ds->type;
    wasmicc_cx_sym *whole;
    wasmicc_cx_expr *obj;
    size_t n = 0u, k, parts;
    int64_t tuple_n = -1;

    cx_advance(p); /* '[' */
    while (cx_peek(p)->kind == WASMICC_TOK_IDENT) {
        names = (const wasmicc_tok **)wasmicc_arena_grow(p->arena, (void *)names, n, &name_cap, sizeof(*names), 8u);
        names[n++] = cx_advance(p);
        if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
    }
    cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACKET, "expected ']' in structured binding", "insert ']'");
    if (value == NULL) {
        wasmicc_cx_expr **args;
        size_t acnt;
        cx_init_form form;
        if (!cx_parse_init_clause(p, &args, &acnt, &form) || acnt != 1u) {
            cx_error_at(p, sp, "a structured binding needs one value", NULL);
            bind_unknown(p, names, n);
            return;
        }
        value = args[0];
    }
    if (cx_type_is_dependent(value->type)) {
        bind_unknown(p, names, n);
        return;
    }
    if (ref == 1) ty = wasmicc_cx_type_lref(p->arena, ds->type);
    if (ref == 2) ty = wasmicc_cx_type_rref(p->arena, ds->type);
    ty = ref == 0 && value->type != NULL && value->type->kind == WASMICC_CX_ARRAY
        ? value->type : cx_deduce_auto_type(p, ds, ref == 0 ? NULL : ty, value);
    whole = cx_new_local(p, "_sb", ty);
    init_local(p, out, whole, &value, 1u, CXINIT_COPY, mark, sp);
    if (n > 0u) note_started(p, names[0]->text);
    obj = use_var(p, whole, sp);
    ty = obj->type;
    if (ty->unqual_self != NULL && ty->kind != WASMICC_CX_ARRAY) ty = ty->unqual_self;
    parts = ty->kind == WASMICC_CX_ARRAY ? ty->array_len : cx_type_is_record(ty) ? ty->field_count : 0u;
    /* the parts of a pair are its members; going through get() would only cost calls */
    if (cx_type_is_record(ty) && !cx_is_std_class(p, ty, "pair")) tuple_n = tuple_parts(p, ty, sp);
    if (tuple_n >= 0) parts = (size_t)tuple_n;
    if (parts != n) {
        cx_error_with(p, sp, "'%1' has %2 parts, not %3", NULL, cx_type_text(p, ty), cx_number_text(p, (uint32_t)parts),
                      cx_number_text(p, (uint32_t)n));
        bind_unknown(p, names, n);
        return;
    }
    if (tuple_n >= 0) {
        for (k = 0u; k < n && k < parts; ++k) bind_tuple_part(p, out, whole, ty, k, names[k], mark);
        return;
    }
    for (k = 0u; k < n && k < parts; ++k) {
        wasmicc_cx_expr *part;
        const wasmicc_cx_member *m;
        wasmicc_cx_stmt *vd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, names[k]->span);
        const wasmicc_cx_type *pt = ty->kind == WASMICC_CX_ARRAY ? ty->elem : ty->field_types[k], *declared = pt;
        if (ty->kind == WASMICC_CX_ARRAY) {
            part = cx_alloc_expr(p, WASMICC_CXEXPR_INDEX, names[k]->span);
            part->as.index_op.base = obj;
            part->as.index_op.index = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, names[k]->span);
            part->as.index_op.index->as.int_lit.val = (int64_t)k;
            part->as.index_op.index->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
        } else {
            part = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, names[k]->span);
            part->as.member.base = obj;
            part->as.member.field_name = ty->c_type->fields[k].name;
            part->as.member.field = &ty->c_type->fields[k];
            m = cx_find_class_member(ty, ty->c_type->fields[k].name, WASMICC_CXMEM_FIELD);
            if (m != NULL) cx_check_member_access_combined(p, ty, ty, m, m->access, names[k]->span);
        }
        part->type = pt;
        if (!wasmicc_cx_type_is_ref(pt)) {
            if (obj->type->is_const) pt = wasmicc_cx_type_qual(p->arena, pt, 1, 0);
            part->type = pt;
            declared = pt;
            /* a by-value part is only visible through its name, so a scalar can be a plain copy */
            if (ref != 0 || cx_type_is_record(pt) || pt->kind == WASMICC_CX_ARRAY) {
                pt = wasmicc_cx_type_lref(p->arena, pt);
                part = cx_bind_ref_arg(p, pt, part, names[k]->span);
            }
        }
        vd->as.var_decl.sym = cx_insert_sym(p, names[k]->text, pt, WASMICC_CXSYM_LOCAL, names[k]->span);
        vd->as.var_decl.sym->binding_type = declared;
        vd->as.var_decl.init = part;
        cx_append_stmt(p, out->stmts, out->cnt, out->cap, vd);
    }
}

static void parse_decl_into(cx_parser *p, wasmicc_cx_stmt ***stmts, size_t *cnt, size_t *cap)
{
    cx_decl_specs ds;
    cx_stmt_list out;
    cx_auto_part auto_part;
    out.stmts = stmts;
    out.cnt = cnt;
    out.cap = cap;
    cx_parse_decl_specs(p, &ds);
    if (ds.is_thread_local && !ds.is_extern) ds.is_static = 1; /* programs have one thread */
    if (ends_type_decl(p, &ds)) return;
    if (ds.has_no_type && report_no_type(p, p->pos)) return;
    memset(&auto_part, 0, sizeof(auto_part));
    if (at_bindings(p, &ds)) {
        declare_bindings(p, &ds, NULL, p->full_temp_count, &out);
        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after structured binding", "insert ';'");
        return;
    }
    do {
        cx_declarator decl;
        const wasmicc_cx_type *shape = cx_parse_declarator(p, ds.type, 0, &decl);
        if (decl.name == NULL) break;
        if (ds.is_typedef) {
            (void)check_name_free(p, decl.name, WASMICC_CXSYM_TYPEDEF, decl.type, decl.span);
            cx_insert_sym(p, decl.name, decl.type, WASMICC_CXSYM_TYPEDEF, decl.span);
            continue;
        }
        cx_note_unused(p, declare_local(p, &ds, &decl, NULL, p->full_temp_count, &out));
        check_same_auto(p, &ds, shape, &decl, &auto_part);
    } while (cx_match_punct(p, WASMICC_CPPPUNCT_COMMA));
    cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after declaration", "insert ';'");
}

/* ---------- Statements with variables ---------- */

/* Parses a condition, or a variable declared as one, which out receives. */
static wasmicc_cx_expr *parse_cond_or_decl(cx_parser *p, const cx_stmt_list *out, int want_bool)
{
    wasmicc_span sp = cx_peek(p)->span;
    cx_decl_specs ds;
    cx_declarator decl;
    wasmicc_cx_sym *sym;
    wasmicc_cx_expr *e;
    size_t mark = p->full_temp_count;
    if (!at_declaration(p)) {
        if (want_bool) return parse_condition(p);
        e = cx_decay(p, cx_parse_expr(p));
        return cx_wrap_full_expr_temps(p, e, mark, 0, sp);
    }
    cx_parse_decl_specs(p, &ds);
    cx_parse_declarator(p, ds.type, 0, &decl);
    sym = decl.name != NULL ? declare_local(p, &ds, &decl, NULL, mark, out) : NULL;
    if (sym == NULL) {
        cx_error_at(p, sp, "expected a condition", NULL);
        return cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
    }
    e = use_var(p, sym, sp);
    return cx_decay(p, want_bool ? cx_coerce_contextual_bool(p, e, sp) : e);
}

/* Parses the "init;" part of a statement; an empty one adds nothing. */
static void parse_init_statement(cx_parser *p, const cx_stmt_list *out)
{
    wasmicc_cx_stmt *es;
    if (cx_match_punct(p, WASMICC_CPPPUNCT_SEMI)) return;
    if (at_declaration(p)) {
        parse_decl_into(p, out->stmts, out->cnt, out->cap);
        return;
    }
    es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, cx_peek(p)->span);
    es->as.expr_stmt.expr = parse_full_expr(p);
    cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
    cx_append_stmt(p, out->stmts, out->cnt, out->cap, es);
}

/* Adds s, closes the scope of the variables in out and destroys them. */
static wasmicc_cx_stmt *close_stmt_scope(
    cx_parser *p, const cx_stmt_list *out, wasmicc_cx_stmt *s, wasmicc_span sp)
{
    wasmicc_cx_stmt *blk;
    if (s != NULL) cx_append_stmt(p, out->stmts, out->cnt, out->cap, s);
    cx_emit_dtor_var_list(p, p->scope, out->stmts, out->cnt, out->cap, sp);
    cx_pop_scope(p);
    if (*out->cnt == 1u && (*out->stmts)[0]->kind != WASMICC_CXSTMT_VAR_DECL) return (*out->stmts)[0];
    blk = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
    blk->as.block.stmts = *out->stmts;
    blk->as.block.count = *out->cnt;
    return blk;
}

/* Adds "if (!cond) break;" for a loop whose condition declares a variable. */
static void leave_unless(cx_parser *p, const cx_stmt_list *out, wasmicc_cx_expr *cond, wasmicc_span sp)
{
    wasmicc_cx_stmt *if_s = cx_alloc_stmt(p, WASMICC_CXSTMT_IF, sp);
    wasmicc_cx_stmt *leave = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
    size_t cap = 0u;
    cx_emit_dtor_var_list(p, p->scope, &leave->as.block.stmts, &leave->as.block.count, &cap, sp);
    cx_append_stmt(p, &leave->as.block.stmts, &leave->as.block.count, &cap, cx_alloc_stmt(p, WASMICC_CXSTMT_BREAK, sp));
    if_s->as.if_stmt.cond = cond;
    if_s->as.if_stmt.then_branch = cx_alloc_stmt(p, WASMICC_CXSTMT_EMPTY, sp);
    if_s->as.if_stmt.else_branch = leave;
    cx_append_stmt(p, out->stmts, out->cnt, out->cap, if_s);
}

static wasmicc_cx_stmt *parse_if(cx_parser *p, wasmicc_span sp)
{
    int is_cx = cx_match_kw(p, WASMICC_CPPKW_CONSTEXPR);
    wasmicc_cx_stmt **stmts = NULL, *s;
    size_t cnt = 0u, cap = 0u;
    cx_stmt_list out;
    wasmicc_cx_expr *cond;
    int64_t cv = 0;
    out.stmts = &stmts;
    out.cnt = &cnt;
    out.cap = &cap;
    cx_push_scope(p);
    cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '(' after 'if'", "insert '('");
    if (parens_have_init_semi(p)) parse_init_statement(p, &out);
    cond = parse_cond_or_decl(p, &out, 1);
    cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
    if (!is_cx) {
        s = cx_alloc_stmt(p, WASMICC_CXSTMT_IF, sp);
        s->as.if_stmt.cond = cond;
        s->as.if_stmt.then_branch = parse_stmt(p);
        if (cx_match_kw(p, WASMICC_CPPKW_ELSE)) s->as.if_stmt.else_branch = parse_stmt(p);
        return close_stmt_scope(p, &out, s, sp);
    }
    if (!cx_eval_const(p, cond, &cv)) {
        cx_error_constant(p, cond, cond->span, "the condition of 'if constexpr' must be a constant");
    }
    s = cx_alloc_stmt(p, WASMICC_CXSTMT_EMPTY, sp);
    if (cv != 0) s = parse_stmt(p);
    else skip_stmt_balanced(p);
    if (cx_match_kw(p, WASMICC_CPPKW_ELSE)) {
        if (cv != 0) skip_stmt_balanced(p);
        else s = parse_stmt(p);
    }
    return close_stmt_scope(p, &out, s, sp);
}

static wasmicc_cx_stmt *parse_while(cx_parser *p, wasmicc_span sp)
{
    wasmicc_cx_stmt *s = cx_alloc_stmt(p, WASMICC_CXSTMT_WHILE, sp);
    wasmicc_cx_stmt **stmts = NULL;
    size_t cnt = 0u, cap = 0u;
    cx_stmt_list out;
    wasmicc_cx_expr *cond;
    out.stmts = &stmts;
    out.cnt = &cnt;
    out.cap = &cap;
    cx_push_scope_kind(p, CXSCOPE_LOOP);
    cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '(' after 'while'", "insert '('");
    cond = parse_cond_or_decl(p, &out, 1);
    cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
    if (cnt == 0u) {
        s->as.while_stmt.cond = cond;
        s->as.while_stmt.body = parse_stmt(p);
        cx_pop_scope(p);
        return s;
    }
    leave_unless(p, &out, cond, sp);
    s->kind = WASMICC_CXSTMT_FOR;
    s->as.for_stmt.init = NULL;
    s->as.for_stmt.cond = NULL;
    s->as.for_stmt.step = NULL;
    s->as.for_stmt.body = close_stmt_scope(p, &out, parse_stmt(p), sp);
    return s;
}

static wasmicc_cx_stmt *parse_do(cx_parser *p, wasmicc_span sp)
{
    wasmicc_cx_stmt *s = cx_alloc_stmt(p, WASMICC_CXSTMT_DO_WHILE, sp);
    cx_push_scope_kind(p, CXSCOPE_LOOP);
    s->as.while_stmt.body = parse_stmt(p);
    if (!cx_match_kw(p, WASMICC_CPPKW_WHILE)) {
        cx_error_at(p, gap_span(p), "expected 'while' after the body of 'do'", "write 'while (...);'");
    }
    cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
    s->as.while_stmt.cond = parse_condition(p);
    cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
    cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after 'do' loop", "insert ';'");
    cx_pop_scope(p);
    return s;
}

/* Calls rt's own begin() or end(), or else the free function of that name. */
static wasmicc_cx_expr *range_call(
    cx_parser *p, const char *name, int is_member, const wasmicc_cx_type *rt, wasmicc_cx_expr *range, wasmicc_span sp)
{
    wasmicc_cx_sym **cands = NULL;
    size_t cnt = 0u, cap = 0u;
    cx_template_def *td = NULL;
    if (is_member) {
        td = cx_find_class_member_template(rt, name);
        cx_collect_hierarchy_methods(rt, name, &cands, &cnt, &cap, p->arena);
        return cx_resolve_and_build_call_tmpl(
            p, cands, cnt, td, NULL, 0u, cx_make_addr_of(p, range, sp), rt, 1, 0, NULL, 0u, sp);
    }
    cx_collect_adl_cands_for_type(p, rt, name, &cands, &cnt, &cap, &td);
    if (cnt == 0u && td == NULL) cx_collect_lexical_cands(p, name, &cands, &cnt, &cap, &td);
    if (cnt == 0u && td == NULL) {
        if (!cx_type_is_dependent(rt)) cx_error_types(p, sp, "'%1' has no begin() and end(), so 'for' cannot go through it", NULL, rt, NULL);
        return range;
    }
    return cx_resolve_and_build_call_tmpl(p, cands, cnt, td, NULL, 0u, NULL, NULL, 0, 0, &range, 1u, sp);
}

/* Declares a hidden variable of a range-for loop that is initialised with value. */
static wasmicc_cx_expr *range_var(
    cx_parser *p, const cx_stmt_list *out, const char *prefix, const wasmicc_cx_type *ty,
    wasmicc_cx_expr *value, size_t mark, wasmicc_span sp)
{
    wasmicc_cx_sym *sym = cx_new_local(p, prefix, ty);
    init_local(p, out, sym, &value, 1u, CXINIT_COPY, mark, sp);
    return use_var(p, sym, sp);
}

static wasmicc_cx_expr *unary_of(
    cx_parser *p, wasmicc_c_unop op, const char *opname, wasmicc_cx_expr *e, const wasmicc_cx_type *ty, wasmicc_span sp)
{
    wasmicc_cx_expr *n = cx_type_is_record(e->type) ? cx_try_overloaded_op(p, opname, &e, 1u, sp) : NULL;
    if (n != NULL) return n;
    n = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
    n->as.unary.op = op;
    n->as.unary.operand = e;
    n->type = ty != NULL ? ty : wasmicc_cx_type_prim(WASMICC_CX_INT);
    return n;
}

static wasmicc_cx_stmt *parse_range_for(cx_parser *p, size_t colon_pos, wasmicc_span sp)
{
    size_t decl_start = p->pos, body_pos, mark = p->full_temp_count;
    size_t ocnt = 0u, ocap = 0u, bcnt = 0u, bcap = 0u;
    wasmicc_cx_stmt **outer_stmts = NULL, **body_stmts = NULL;
    wasmicc_cx_stmt *for_s = cx_alloc_stmt(p, WASMICC_CXSTMT_FOR, sp);
    cx_stmt_list outer, body;
    wasmicc_cx_expr *range, *item, *it, *lim;
    const wasmicc_cx_type *rt, *ul = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
    cx_decl_specs ds;
    int is_unknown;
    outer.stmts = &outer_stmts;
    outer.cnt = &ocnt;
    outer.cap = &ocap;
    body.stmts = &body_stmts;
    body.cnt = &bcnt;
    body.cap = &bcap;

    cx_push_scope(p);
    p->pos = colon_pos + 1u;
    p->pending_gt = 0;
    range = cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE) ? parse_braced_list(p) : cx_parse_expr(p);
    cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
    body_pos = p->pos;
    if (range->kind == WASMICC_CXEXPR_BRACED_INIT) range = cx_list_value(p, range, sp);
    rt = wasmicc_cx_type_strip_ref(range->type);
    range = range_var(p, &outer, "_rng",
                      cx_is_lvalue_expr(range) ? wasmicc_cx_type_lref(p->arena, rt)
                      : range->is_xvalue ? wasmicc_cx_type_rref(p->arena, rt)
                      : wasmicc_cx_type_unqual(p->arena, rt), range, mark, sp);

    is_unknown = p->soft_mode == CXSOFT_NONE && cx_is_broken_type(rt);
    if (rt->kind == WASMICC_CX_ARRAY || is_unknown) {
        it = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        it->type = ul;
        lim = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        lim->as.int_lit.val = is_unknown ? 0 : (int64_t)rt->array_len;
        lim->type = ul;
        it = range_var(p, &outer, "_ri", ul, it, mark, sp);
    } else {
        int is_member = rt->cls != NULL && cx_find_member_in_hierarchy(rt, "begin", -1, NULL, NULL) != NULL &&
                        cx_find_member_in_hierarchy(rt, "end", -1, NULL, NULL) != NULL;
        it = range_call(p, "begin", is_member, rt, range, sp);
        it = range_var(p, &outer, "_rb", wasmicc_cx_type_unqual(p->arena, it->type), it, mark, sp);
        lim = range_call(p, "end", is_member, rt, range, sp);
        lim = range_var(p, &outer, "_re", wasmicc_cx_type_unqual(p->arena, lim->type), lim, mark, sp);
    }
    for_s->as.for_stmt.cond = cx_decay(p, build_bin_node(p, WASMICC_CBIN_NE, it, lim, sp));
    for_s->as.for_stmt.cond = cx_wrap_full_expr_temps(p, for_s->as.for_stmt.cond, mark, 0, sp);
    for_s->as.for_stmt.step = unary_of(p, WASMICC_CUNOP_PRE_INC, "operator++", it, it->type, sp);
    for_s->as.for_stmt.step = cx_wrap_full_expr_temps(p, for_s->as.for_stmt.step, mark, 1, sp);

    cx_push_scope_kind(p, CXSCOPE_LOOP);
    if (is_unknown) {
        item = cx_int_lit(p, 0, cx_unknown_type(p), sp);
    } else if (rt->kind == WASMICC_CX_ARRAY) {
        item = cx_alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
        item->as.index_op.base = range;
        item->as.index_op.index = it;
        item->type = rt->elem;
    } else {
        item = unary_of(p, WASMICC_CUNOP_DEREF, "operator*", it, it->type->pointee, sp);
    }
    p->pos = decl_start;
    p->pending_gt = 0;
    cx_parse_decl_specs(p, &ds);
    if (ds.has_no_type && p->soft_mode == CXSOFT_NONE) {
        ds.type = cx_unknown_type(p);
        skip_unknown_type(p);
        if (cx_peek(p)->kind == WASMICC_TOK_IDENT) cx_error_with(p, cx_peek(p)->span, "'%1' needs a type", "write 'auto %1'", cx_peek(p)->text, NULL, NULL);
    }
    if (at_bindings(p, &ds)) {
        declare_bindings(p, &ds, item, mark, &body);
    } else {
        cx_declarator decl;
        cx_parse_declarator(p, ds.type, 0, &decl);
        (void)declare_local(p, &ds, &decl, item, mark, &body);
    }
    p->pos = body_pos;
    p->pending_gt = 0;
    for_s->as.for_stmt.body = close_stmt_scope(p, &body, parse_stmt(p), sp);
    return close_stmt_scope(p, &outer, for_s, sp);
}

static wasmicc_cx_stmt *parse_for(cx_parser *p, wasmicc_span sp)
{
    wasmicc_cx_stmt *s = cx_alloc_stmt(p, WASMICC_CXSTMT_FOR, sp);
    wasmicc_cx_stmt **outer_stmts = NULL, **body_stmts = NULL;
    size_t ocnt = 0u, ocap = 0u, bcnt = 0u, bcap = 0u, colon_pos;
    cx_stmt_list outer, body;
    outer.stmts = &outer_stmts;
    outer.cnt = &ocnt;
    outer.cap = &ocap;
    body.stmts = &body_stmts;
    body.cnt = &bcnt;
    body.cap = &bcap;
    cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '(' after 'for'", "insert '('");
    if (find_range_for_colon(p, &colon_pos)) return parse_range_for(p, colon_pos, sp);
    cx_push_scope(p);
    parse_init_statement(p, &outer);
    if (ocnt == 1u) {
        s->as.for_stmt.init = outer_stmts[0];
        ocnt = 0u;
    }
    cx_push_scope_kind(p, CXSCOPE_LOOP);
    if (!cx_at_punct(p, WASMICC_CPPPUNCT_SEMI)) s->as.for_stmt.cond = parse_cond_or_decl(p, &body, 1);
    cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' in 'for'", "insert ';'");
    if (bcnt > 0u) {
        leave_unless(p, &body, s->as.for_stmt.cond, sp);
        s->as.for_stmt.cond = NULL;
    }
    if (!cx_at_punct(p, WASMICC_CPPPUNCT_RPAREN)) s->as.for_stmt.step = parse_full_expr(p);
    cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
    s->as.for_stmt.body = close_stmt_scope(p, &body, parse_stmt(p), sp);
    return close_stmt_scope(p, &outer, s, sp);
}

/* Says whether the switch being read has a case for every value of enum ty. */
static int covers_enum(const cx_parser *p, const wasmicc_cx_type *ty)
{
    size_t i, k;
    if (ty == NULL || ty->kind != WASMICC_CX_ENUM || ty->enum_count == 0u) return 0;
    for (i = 0u; i < ty->enum_count; ++i) {
        for (k = 0u; k < p->scope->case_count && p->scope->cases[k] != ty->enum_vals[i]; ++k) {}
        if (k == p->scope->case_count) return 0;
    }
    return 1;
}

static wasmicc_cx_stmt *parse_switch(cx_parser *p, wasmicc_span sp)
{
    wasmicc_cx_stmt *s = cx_alloc_stmt(p, WASMICC_CXSTMT_SWITCH, sp);
    wasmicc_cx_stmt **stmts = NULL;
    size_t cnt = 0u, cap = 0u;
    cx_stmt_list out;
    out.stmts = &stmts;
    out.cnt = &cnt;
    out.cap = &cap;
    cx_push_scope(p);
    cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '(' after 'switch'", "insert '('");
    if (parens_have_init_semi(p)) parse_init_statement(p, &out);
    s->as.switch_stmt.expr = cx_scalar_operand(p, parse_cond_or_decl(p, &out, 0), NULL, sp);
    if (s->as.switch_stmt.expr->type != NULL && !wasmicc_cx_type_is_int(s->as.switch_stmt.expr->type) &&
        s->as.switch_stmt.expr->type->kind != WASMICC_CX_ENUM && !cx_type_is_dependent(s->as.switch_stmt.expr->type)) {
        cx_error_types(p, s->as.switch_stmt.expr->span, "'switch' needs an integer or enum, not '%1'", NULL, s->as.switch_stmt.expr->type, NULL);
    }
    cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
    cx_push_scope_kind(p, CXSCOPE_SWITCH);
    s->as.switch_stmt.body = parse_stmt(p);
    s->as.switch_stmt.covers_all = covers_enum(p, s->as.switch_stmt.expr->type);
    cx_pop_scope(p);
    return close_stmt_scope(p, &out, s, sp);
}

/* Says whether the code being read is inside a scope of this kind in its function. */
static int is_inside(const cx_parser *p, cx_scope_kind kind)
{
    const cx_scope *s;
    for (s = p->scope; s != NULL && s->kind != CXSCOPE_FUNC; s = s->parent) if (s->kind == kind) return 1;
    return 0;
}

/* Says whether the function being read has this label anywhere. */
static int has_label(const cx_parser *p, const char *name)
{
    size_t k;
    int depth = 0;
    for (k = p->body_pos; k < p->count && p->toks[k].kind != WASMICC_TOK_EOF; ++k) {
        if (cx_punct_at(p, k, WASMICC_CPPPUNCT_LBRACE)) depth++;
        else if (cx_punct_at(p, k, WASMICC_CPPPUNCT_RBRACE) && --depth == 0) break;
        if (p->toks[k].kind == WASMICC_TOK_IDENT && strcmp(p->toks[k].text, name) == 0 &&
            cx_punct_at(p, k + 1u, WASMICC_CPPPUNCT_COLON) && k > 0u && !cx_punct_at(p, k - 1u, WASMICC_CPPPUNCT_QUESTION)) {
            return 1;
        }
    }
    return 0;
}

/* Finds the switch that a case or default at sp belongs to, and reports a variable it jumps over. */
static cx_scope *enter_case(cx_parser *p, const char *not_in_switch, wasmicc_span sp)
{
    cx_scope *s = p->scope;
    size_t k;
    while (s != NULL && s->kind != CXSCOPE_SWITCH && s->kind != CXSCOPE_FUNC) s = s->parent;
    if (s == NULL || s->kind != CXSCOPE_SWITCH) {
        cx_error_always(p, sp, not_in_switch, NULL);
        return NULL;
    }
    for (s = p->scope; s->kind != CXSCOPE_SWITCH; s = s->parent) {
        for (k = 0u; k < s->started_count; ++k) {
            if (s->started[k].is_reported) continue;
            s->started[k].is_reported = 1;
            cx_error_with(p, sp, "this case jumps over the declaration of '%1'", "put the case that declares '%1' in braces",
                          s->started[k].name, NULL, NULL);
        }
    }
    return s;
}

/* Records a case value of the switch being read, and reports one that it has already. */
static void add_case(cx_parser *p, int64_t val, wasmicc_span sp)
{
    cx_scope *s = enter_case(p, "'case' is not in a switch", sp);
    size_t k;
    if (s == NULL) return;
    for (k = 0u; k < s->case_count; ++k) {
        if (s->cases[k] != val) continue;
        cx_error_always(p, sp, "this case value is already used", NULL);
        return;
    }
    if (s->case_count == s->case_cap) {
        size_t nc = s->case_cap == 0u ? 8u : s->case_cap * 2u;
        int64_t *nv = (int64_t *)wasmicc_arena_alloc(p->arena, nc * sizeof(int64_t));
        if (s->case_count > 0u) memcpy(nv, s->cases, s->case_count * sizeof(int64_t));
        s->cases = nv;
        s->case_cap = nc;
    }
    s->cases[s->case_count++] = val;
}

/* Counts the objects to destroy in each scope from this one to the function. */
static size_t *objects_alive(cx_parser *p)
{
    const cx_scope *s;
    size_t n = 0u, *alive;
    for (s = p->scope; s != NULL; s = s->kind == CXSCOPE_FUNC ? NULL : s->parent) n++;
    alive = (size_t *)wasmicc_arena_alloc(p->arena, (n + 1u) * sizeof(*alive));
    n = 0u;
    for (s = p->scope; s != NULL; s = s->kind == CXSCOPE_FUNC ? NULL : s->parent) alive[n++] = s->dtor_count;
    return alive;
}

/* Adds a label or goto to a list. */
static void add_jump_point(
    cx_parser *p, cx_jump_point **list, size_t *cnt, size_t *cap, const char *name, wasmicc_span sp)
{
    if (*cnt == *cap) {
        const size_t nc = *cap == 0u ? 8u : *cap * 2u;
        cx_jump_point *nl = (cx_jump_point *)wasmicc_arena_alloc(p->arena, nc * sizeof(*nl));
        if (*cnt > 0u) memcpy(nl, *list, *cnt * sizeof(*nl));
        *list = nl;
        *cap = nc;
    }
    (*list)[*cnt].jump = NULL;
    (*list)[*cnt].alive = objects_alive(p);
    (*list)[*cnt].name = name;
    (*list)[*cnt].pos = p->pos;
    (*list)[*cnt].scope = p->scope;
    (*list)[(*cnt)++].span = sp;
}

static int is_scope_around(const cx_scope *outer, const cx_scope *s)
{
    for (; s != NULL; s = s->parent) if (s == outer) return 1;
    return 0;
}

/* Reports a goto that enters the scope of a variable after its declaration. */
static void check_jump(cx_parser *p, const cx_jump_point *from, const cx_jump_point *label)
{
    const cx_scope *s;
    size_t k;
    for (s = label->scope; s != NULL; s = s->parent) {
        const int holds_goto = is_scope_around(s, from->scope);
        for (k = 0u; k < s->started_count && s->started[k].pos <= label->pos; ++k) {
            if (holds_goto && s->started[k].pos <= from->pos) continue;
            cx_error_with(p, from->span, "this goto jumps over the declaration of '%1'", "declare '%1' before the goto",
                          s->started[k].name, NULL, NULL);
            return;
        }
        if (s->kind == CXSCOPE_FUNC) return;
    }
}

/* Puts the destructors of the objects that a jump leaves in front of the goto. */
static void add_unwinding(cx_parser *p, const cx_jump_point *from, const cx_jump_point *label)
{
    wasmicc_cx_stmt **stmts = NULL, *jump = from->jump;
    size_t cnt = 0u, cap = 0u, i = 0u, k = 0u;
    const cx_scope *s, *at;
    if (jump == NULL) return;
    for (s = from->scope; s != NULL; s = s->parent, ++i) {
        const int is_shared = is_scope_around(s, label->scope);
        cx_scope part = *s;
        if (is_shared) for (at = label->scope; at != s; at = at->parent) k++;
        part.dtor_count = from->alive[i];
        if (is_shared) {
            const size_t kept = label->alive[k] < from->alive[i] ? label->alive[k] : from->alive[i];
            part.dtor_vars += kept;
            part.dtor_count -= kept;
        }
        cx_emit_dtor_var_list(p, &part, &stmts, &cnt, &cap, from->span);
        if (is_shared || s->kind == CXSCOPE_FUNC) break;
    }
    if (cnt == 0u) return;
    cx_append_stmt(p, &stmts, &cnt, &cap, jump->as.block.stmts[0]);
    jump->as.block.stmts = stmts;
    jump->as.block.count = cnt;
}

static cx_scope *function_scope(const cx_parser *p)
{
    cx_scope *s = p->scope;
    while (s != NULL && s->kind != CXSCOPE_FUNC) s = s->parent;
    return s;
}

/* Records a goto and checks it against the label when that comes before it; gives the statement for it. */
static wasmicc_cx_stmt *add_goto(cx_parser *p, wasmicc_cx_stmt *jump, wasmicc_span sp)
{
    const char *name = jump->as.goto_stmt.label;
    cx_scope *fn = function_scope(p);
    wasmicc_cx_stmt *blk;
    cx_jump_point *from;
    size_t k, cap = 0u;
    if (fn == NULL) return jump;
    add_jump_point(p, &fn->fn_gotos, &fn->fn_goto_count, &fn->fn_goto_cap, name, sp);
    from = &fn->fn_gotos[fn->fn_goto_count - 1u];
    if (!cx_has_active_dtors_to_func(p)) blk = NULL;
    else {
        blk = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
        cx_append_stmt(p, &blk->as.block.stmts, &blk->as.block.count, &cap, jump);
    }
    from->jump = blk;
    for (k = 0u; k < fn->fn_label_count; ++k) {
        if (strcmp(fn->fn_labels[k].name, name) != 0) continue;
        check_jump(p, from, &fn->fn_labels[k]);
        add_unwinding(p, from, &fn->fn_labels[k]);
    }
    return blk != NULL ? blk : jump;
}

/* Records a label, reports one the function has already and checks every goto before it. */
static void add_label(cx_parser *p, const char *name, wasmicc_span sp)
{
    cx_scope *fn = function_scope(p);
    size_t k;
    if (fn == NULL) return;
    for (k = 0u; k < fn->fn_label_count; ++k) {
        if (strcmp(fn->fn_labels[k].name, name) != 0) continue;
        cx_error_with(p, sp, "this function already has a label '%1'", NULL, name, NULL, NULL);
        return;
    }
    add_jump_point(p, &fn->fn_labels, &fn->fn_label_count, &fn->fn_label_cap, name, sp);
    for (k = 0u; k < fn->fn_goto_count; ++k) {
        if (strcmp(fn->fn_gotos[k].name, name) != 0) continue;
        check_jump(p, &fn->fn_gotos[k], &fn->fn_labels[fn->fn_label_count - 1u]);
        add_unwinding(p, &fn->fn_gotos[k], &fn->fn_labels[fn->fn_label_count - 1u]);
    }
}

static int at_block_declaration(const cx_parser *p)
{
    return cx_at_kw(p, WASMICC_CPPKW_USING) || cx_at_kw(p, WASMICC_CPPKW_STATIC_ASSERT) || at_declaration(p);
}

/* Says whether a declaration comes next; reads the attributes in front, except those of a variable, which stay. */
static int at_declaration_after_attributes(cx_parser *p)
{
    const size_t start = p->pos;
    int is_variable;
    if (at_block_declaration(p)) return 1;
    pass_attributes(p);
    is_variable = p->pos != start && at_declaration(p) &&
                  !cx_at_kw(p, WASMICC_CPPKW_USING) && !cx_at_kw(p, WASMICC_CPPKW_STATIC_ASSERT);
    p->pos = start;
    if (is_variable) return 1;
    skip_attributes(p);
    return at_block_declaration(p);
}

static void parse_block_declaration(cx_parser *p, const cx_stmt_list *out)
{
    if (cx_at_kw(p, WASMICC_CPPKW_USING)) parse_using(p);
    else if (cx_at_kw(p, WASMICC_CPPKW_STATIC_ASSERT)) parse_static_assert(p);
    else parse_decl_into(p, out->stmts, out->cnt, out->cap);
}

static wasmicc_cx_stmt *parse_stmt_in(cx_parser *p, int in_block);

/* Parses what follows a label; a declaration belongs to the block around it, which reads it next. */
static wasmicc_cx_stmt *parse_labelled(cx_parser *p, int in_block)
{
    if (in_block && (cx_at_punct(p, WASMICC_CPPPUNCT_RBRACE) || at_block_declaration(p))) {
        return cx_alloc_stmt(p, WASMICC_CXSTMT_EMPTY, cx_peek(p)->span);
    }
    return parse_stmt_in(p, in_block);
}

/* Parses the statement that another one controls; a declaration there has a scope of its own. */
static wasmicc_cx_stmt *parse_stmt(cx_parser *p)
{
    const wasmicc_span sp = cx_peek(p)->span;
    wasmicc_cx_stmt **stmts = NULL;
    size_t cnt = 0u, cap = 0u;
    cx_stmt_list out;
    if (!at_block_declaration(p)) {
        wasmicc_cx_stmt *s;
        p->nesting++;
        s = parse_stmt_in(p, 0);
        p->nesting--;
        return s;
    }
    out.stmts = &stmts;
    out.cnt = &cnt;
    out.cap = &cap;
    cx_push_scope(p);
    parse_block_declaration(p, &out);
    return close_stmt_scope(p, &out, NULL, sp);
}

/* Parses a statement; in_block says whether it stands directly in a block. */
static wasmicc_cx_stmt *parse_stmt_in(cx_parser *p, int in_block)
{
    const wasmicc_tok *t;
    wasmicc_span sp;
    skip_attributes(p);
    t = cx_peek(p);
    sp = t->span;

    if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        return cx_parse_block(p);
    }
    if (cx_match_punct(p, WASMICC_CPPPUNCT_SEMI)) {
        return cx_alloc_stmt(p, WASMICC_CXSTMT_EMPTY, sp);
    }
    if (cx_match_kw(p, WASMICC_CPPKW_TRY)) {
        wasmicc_cx_stmt *body;
        size_t start, end;
        cx_error_unsupported(p, CXFEAT_EXCEPTIONS, sp);
        body = cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE) ? cx_parse_block(p) : cx_alloc_stmt(p, WASMICC_CXSTMT_EMPTY, sp);
        while (cx_match_kw(p, WASMICC_CPPKW_CATCH)) {
            if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) cx_skip_balanced_parens(p);
            if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) cx_skip_braced_range(p, &start, &end);
        }
        p->is_quiet = 1;
        return body;
    }
    if (cx_at_kw(p, WASMICC_CPPKW_ASM)) {
        cx_error_unsupported(p, CXFEAT_ASM, sp);
        p->panic = 1;
        return cx_alloc_stmt(p, WASMICC_CXSTMT_EMPTY, sp);
    }
    if (cx_match_kw(p, WASMICC_CPPKW_RETURN)) return parse_return(p, sp);
    if (cx_match_kw(p, WASMICC_CPPKW_BREAK)) {
        wasmicc_cx_stmt **bstmts = NULL;
        size_t bcnt = 0u, bcap = 0u;
        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after 'break'", "insert ';'");
        if (!is_inside(p, CXSCOPE_LOOP) && !is_inside(p, CXSCOPE_SWITCH)) {
            cx_error_always(p, sp, "'break' is not in a loop or switch", NULL);
        }
        cx_emit_unwind_dtors(p, (int)CXSCOPE_LOOP | (int)CXSCOPE_SWITCH, &bstmts, &bcnt, &bcap, sp);
        if (bcnt > 0u) {
            wasmicc_cx_stmt *blk = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
            cx_append_stmt(p, &bstmts, &bcnt, &bcap, cx_alloc_stmt(p, WASMICC_CXSTMT_BREAK, sp));
            blk->as.block.stmts = bstmts; blk->as.block.count = bcnt;
            return blk;
        }
        return cx_alloc_stmt(p, WASMICC_CXSTMT_BREAK, sp);
    }
    if (cx_match_kw(p, WASMICC_CPPKW_CONTINUE)) {
        wasmicc_cx_stmt **bstmts = NULL;
        size_t bcnt = 0u, bcap = 0u;
        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after 'continue'", "insert ';'");
        if (!is_inside(p, CXSCOPE_LOOP)) cx_error_always(p, sp, "'continue' is not in a loop", NULL);
        cx_emit_unwind_dtors(p, (int)CXSCOPE_LOOP, &bstmts, &bcnt, &bcap, sp);
        if (bcnt > 0u) {
            wasmicc_cx_stmt *blk = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
            cx_append_stmt(p, &bstmts, &bcnt, &bcap, cx_alloc_stmt(p, WASMICC_CXSTMT_CONTINUE, sp));
            blk->as.block.stmts = bstmts; blk->as.block.count = bcnt;
            return blk;
        }
        return cx_alloc_stmt(p, WASMICC_CXSTMT_CONTINUE, sp);
    }
    if (cx_match_kw(p, WASMICC_CPPKW_GOTO)) {
        wasmicc_cx_stmt *s = cx_alloc_stmt(p, WASMICC_CXSTMT_GOTO, sp);
        const wasmicc_span lsp = cx_peek(p)->span;
        if (cx_peek(p)->kind == WASMICC_TOK_IDENT) s->as.goto_stmt.label = cx_advance(p)->text;
        else cx_error_at(p, cx_peek(p)->span, "expected the name of a label after 'goto'", NULL);
        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after 'goto'", "insert ';'");
        if (s->as.goto_stmt.label != NULL && !has_label(p, s->as.goto_stmt.label)) {
            cx_error_with(p, lsp, "this function has no label '%1'", NULL, s->as.goto_stmt.label, NULL, NULL);
        }
        return s->as.goto_stmt.label != NULL ? add_goto(p, s, sp) : s;
    }
    if (cx_match_kw(p, WASMICC_CPPKW_IF)) return parse_if(p, sp);
    if (cx_match_kw(p, WASMICC_CPPKW_WHILE)) return parse_while(p, sp);
    if (cx_match_kw(p, WASMICC_CPPKW_DO)) return parse_do(p, sp);
    if (cx_match_kw(p, WASMICC_CPPKW_FOR)) return parse_for(p, sp);
    if (cx_match_kw(p, WASMICC_CPPKW_SWITCH)) return parse_switch(p, sp);
    if (cx_match_kw(p, WASMICC_CPPKW_CASE)) {
        wasmicc_cx_stmt *s = cx_alloc_stmt(p, WASMICC_CXSTMT_CASE, sp);
        wasmicc_cx_expr *ce = cx_parse_cond(p);
        int64_t cv = 0;
        if (!cx_eval_const(p, ce, &cv)) {
            cx_error_constant(p, ce, ce->span, "a case value must be an integer constant");
        } else {
            add_case(p, cv, ce->span);
        }
        cx_expect_punct(p, WASMICC_CPPPUNCT_COLON, "expected ':' after case value", "insert ':'");
        s->as.case_stmt.val = cv;
        s->as.case_stmt.stmt = parse_labelled(p, in_block);
        return s;
    }
    if (cx_match_kw(p, WASMICC_CPPKW_DEFAULT)) {
        wasmicc_cx_stmt *s = cx_alloc_stmt(p, WASMICC_CXSTMT_CASE, sp);
        cx_scope *sw = enter_case(p, "'default' is not in a switch", sp);
        if (sw != NULL && sw->has_default) cx_error_always(p, sp, "this switch already has a 'default'", NULL);
        if (sw != NULL) sw->has_default = 1;
        cx_expect_punct(p, WASMICC_CPPPUNCT_COLON, "expected ':' after 'default'", "insert ':'");
        s->as.case_stmt.is_default = 1;
        s->as.case_stmt.stmt = parse_labelled(p, in_block);
        return s;
    }
    if (t->kind == WASMICC_TOK_IDENT && cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
        cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_COLON) {
        wasmicc_cx_stmt *s = cx_alloc_stmt(p, WASMICC_CXSTMT_LABEL, sp);
        const char *lname = cx_advance(p)->text;
        s->as.label_stmt.name = lname;
        add_label(p, lname, sp);
        cx_advance(p); /* ':' */
        s->as.label_stmt.stmt = parse_labelled(p, in_block);
        return s;
    }
    {
        wasmicc_cx_stmt *s = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
        s->as.expr_stmt.expr = parse_full_expr(p);
        if (s->as.expr_stmt.expr->kind == WASMICC_CXEXPR_BINARY && s->as.expr_stmt.expr->as.binary.op == WASMICC_CBIN_EQ) {
            cx_warn(p, s->as.expr_stmt.expr->span, "the result of '==' is not used", "write '=' to assign", NULL, NULL);
        }
        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after expression", "insert ';'");
        return s;
    }
}

wasmicc_cx_stmt *cx_parse_block(cx_parser *p)
{
    wasmicc_cx_stmt *blk = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, cx_peek(p)->span);
    wasmicc_cx_stmt **stmts = NULL;
    size_t cnt = 0u, cap = 0u;
    const int saved_quiet = p->is_quiet;
    const size_t saved_body = p->body_pos;
    cx_stmt_list out;
    out.stmts = &stmts;
    out.cnt = &cnt;
    out.cap = &cap;

    if (p->scope != NULL && p->scope->kind == CXSCOPE_FUNC) p->body_pos = p->pos;
    cx_expect_punct(p, WASMICC_CPPPUNCT_LBRACE, "expected '{'", "insert '{'");
    cx_push_scope(p);
    p->nesting++;
    while (!cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_RBRACE)) {
        size_t loop_start = p->pos;
        p->is_quiet = 0;
        if (at_declaration_after_attributes(p)) parse_block_declaration(p, &out);
        else if (cx_at_punct(p, WASMICC_CPPPUNCT_RBRACE)) break;
        else cx_append_stmt(p, &stmts, &cnt, &cap, parse_stmt_in(p, 1));
        end_stmt(p, loop_start);
        if (p->pos == loop_start && !cx_at_eof(p)) cx_advance(p);
    }
    p->nesting--;
    p->is_quiet = saved_quiet;
    cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACE, "expected '}' to close the block", "insert '}'");
    if (p->scope != NULL && p->scope->dtor_count > 0u) {
        int last_jumps = (cnt > 0u &&
                          (stmts[cnt - 1u]->kind == WASMICC_CXSTMT_RETURN ||
                           stmts[cnt - 1u]->kind == WASMICC_CXSTMT_BREAK ||
                           stmts[cnt - 1u]->kind == WASMICC_CXSTMT_CONTINUE ||
                           stmts[cnt - 1u]->kind == WASMICC_CXSTMT_GOTO));
        if (!last_jumps) {
            cx_emit_dtor_var_list(p, p->scope, &stmts, &cnt, &cap, cx_peek_n(p, -1)->span);
        }
    }
    cx_pop_scope(p);
    p->body_pos = saved_body;
    blk->as.block.stmts = stmts;
    blk->as.block.count = cnt;
    return blk;
}

/* ---------- Top-Level Declarations ---------- */

void cx_append_tu_decl(cx_parser *p, wasmicc_cx_tu *tu, wasmicc_cx_decl *d, size_t *cap)
{
    if (tu->decl_count == *cap) {
        size_t nc = *cap == 0u ? 32u : *cap * 2u;
        wasmicc_cx_decl **nd = (wasmicc_cx_decl **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_decl *));
        if (nd == NULL) return;
        if (tu->decl_count > 0u) memcpy(nd, tu->decls, tu->decl_count * sizeof(wasmicc_cx_decl *));
        tu->decls = nd; *cap = nc;
    }
    if (d->sym != NULL) d->sym->is_declared = 1;
    tu->decls[tu->decl_count++] = d;
}

/* Makes the end of main return 0. */
static void end_main(cx_parser *p, wasmicc_cx_stmt *body)
{
    size_t *cnt = &body->as.block.count, cap = *cnt;
    wasmicc_cx_stmt *ret;
    if (*cnt > 0u && body->as.block.stmts[*cnt - 1u]->kind == WASMICC_CXSTMT_RETURN) return;
    ret = cx_alloc_stmt(p, WASMICC_CXSTMT_RETURN, cx_peek_n(p, -1)->span);
    ret->as.ret_stmt.expr = cx_int_lit(p, 0, wasmicc_cx_type_prim(WASMICC_CX_INT), ret->span);
    cx_append_stmt(p, &body->as.block.stmts, cnt, &cap, ret);
}

/* Reports a parameter without a default value after one that has it; args are the known default values. */
static void check_default_args(cx_parser *p, wasmicc_cx_expr *const *args, const cx_declarator *decl)
{
    size_t k;
    if (args == NULL || decl->ppack_name != NULL || decl->pack_param_name != NULL) return;
    for (k = 1u; k < decl->param_count; ++k) {
        if (args[k] != NULL || args[k - 1u] == NULL) continue;
        cx_error_with(p, decl->param_spans[k], "'%1' needs a default value, because the parameter before it has one", NULL,
                      decl->param_names[k] != NULL ? decl->param_names[k] : "this parameter", NULL, NULL);
        return;
    }
}

/* Reports the missing or unknown type in front of what comes next; 0 when it may be a declaration without one. */
static int report_no_type(cx_parser *p, size_t start)
{
    const wasmicc_tok *t = cx_peek(p), *next = cx_peek_n(p, 1u);
    if (cx_at_punct(p, WASMICC_CPPPUNCT_COLONCOLON) && next->kind == WASMICC_TOK_IDENT) {
        report_qualified(p, p->pos + 1u);
        p->panic = 1;
        return 1;
    }
    if (cx_at_kw(p, WASMICC_CPPKW_ASM)) {
        cx_error_unsupported(p, CXFEAT_ASM, t->span);
        p->panic = 1;
        return 1;
    }
    if (t->kind != WASMICC_TOK_IDENT) {
        if (t->kind == WASMICC_TOK_KEYWORD || cx_at_punct(p, WASMICC_CPPPUNCT_STAR) || cx_at_punct(p, WASMICC_CPPPUNCT_AMP) ||
            cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN) || cx_at_punct(p, WASMICC_CPPPUNCT_COLON)) {
            return 0;
        }
        cx_error_at(p, t->span, "expected a declaration", NULL);
        return 1;
    }
    if (next->kind == WASMICC_TOK_IDENT || cx_punct_at(p, p->pos + 1u, WASMICC_CPPPUNCT_COLONCOLON) ||
        cx_punct_at(p, p->pos + 1u, WASMICC_CPPPUNCT_LT) || cx_punct_at(p, p->pos + 1u, WASMICC_CPPPUNCT_STAR) ||
        cx_punct_at(p, p->pos + 1u, WASMICC_CPPPUNCT_AMP)) {
        (void)undeclared_expr(p, p->pos, t->span);
        for (; p->toks[start].kind != WASMICC_TOK_EOF; ++start) { /* the variable is known from here on */
            if (p->toks[start].kind == WASMICC_TOK_IDENT && cx_punct_at(p, start + 1u, WASMICC_CPPPUNCT_SEMI)) {
                (void)cx_insert_sym(p, p->toks[start].text, cx_unknown_type(p), WASMICC_CXSYM_GLOBAL, t->span);
            }
            if (cx_punct_at(p, start, WASMICC_CPPPUNCT_SEMI) || cx_punct_at(p, start, WASMICC_CPPPUNCT_LBRACE)) break;
        }
    } else if (cx_punct_at(p, p->pos + 1u, WASMICC_CPPPUNCT_LPAREN)) {
        const int is_main = strcmp(t->text, "main") == 0;
        cx_error_with(p, t->span, "'%1' needs a return type", is_main ? "write 'int main'" : "write 'void %1'", t->text, NULL, NULL);
        (void)cx_insert_sym(p, t->text, cx_unknown_type(p), WASMICC_CXSYM_GLOBAL, t->span);
    } else {
        cx_error_with(p, t->span, "'%1' needs a type", NULL, t->text, NULL, NULL);
        (void)cx_insert_sym(p, t->text, cx_unknown_type(p), WASMICC_CXSYM_GLOBAL, t->span);
    }
    p->panic = 1;
    return 1;
}

/* Reports a variable that does not repeat what sym, of the same name, declares; 0 after an error. */
static int check_same_variable(cx_parser *p, const wasmicc_cx_sym *sym, const cx_declarator *decl, int is_definition)
{
    if (cx_type_is_dependent(sym->type) || cx_type_is_dependent(decl->type)) return 1;
    if (sym->kind != WASMICC_CXSYM_GLOBAL || (sym->is_defined && is_definition)) {
        cx_error_with(p, decl->span, "'%1' is already declared here", NULL, decl->name, NULL, NULL);
        return 0;
    }
    return cx_check_variable_type(p, sym->type, decl);
}

/* Declares or defines one name of a namespace; returns 1 when that ended the whole declaration. */
static int parse_ns_member(
    cx_parser *p, wasmicc_cx_tu *tu, size_t *tu_cap, cx_decl_specs *ds, cx_declarator *decl, const cx_attrs *attrs)
{
    size_t ns_cnt = 0u;
    const char **ns_parts = cx_collect_ns_parts(p, p->cur_ns, &ns_cnt);
    int in_anon = cx_ns_has_anon_ancestor(p->cur_ns);
    if (ds->is_typedef) {
        (void)check_name_free(p, decl->name, WASMICC_CXSYM_TYPEDEF, decl->type, decl->span);
        cx_insert_sym(p, decl->name, decl->type, WASMICC_CXSYM_TYPEDEF, decl->span);
    } else if (decl->type != NULL && decl->type->kind == WASMICC_CX_FUNC) {
        int true_ec = p->in_extern_c || (ns_cnt == 0u && !in_anon && strcmp(decl->name, "main") == 0);
        const char *mname = true_ec
            ? (strcmp(decl->name, "atexit") == 0 ? CX_ATEXIT_NAME : decl->name)
            : wasmicc_cx_mangle_func(p->arena, ns_parts, ns_cnt, decl->name, decl->type);
        wasmicc_cx_sym *sym = cx_find_declared_fn(p, mname);
        wasmicc_cx_decl *d;
        int is_deleted, is_main;
        if (sym == NULL && decl->qual_ns != NULL) {
            cx_error_with(p, decl->span, "the namespace declares no function '%1' with these parameters", NULL, decl->name, NULL, NULL);
            p->panic = 1;
            return 1;
        }
        if (sym == NULL) (void)check_name_free(p, decl->name, WASMICC_CXSYM_FUNC, decl->type, decl->span);
        is_main = ns_cnt == 0u && !in_anon && strcmp(decl->name, "main") == 0 && !ds->is_static;
        if (is_main && decl->type->ret->kind != WASMICC_CX_INT && !cx_type_is_dependent(decl->type->ret)) {
            cx_error_always(p, decl->span, "'main' must return 'int'", "write 'int main'");
        }
        is_deleted = cx_at_punct(p, WASMICC_CPPPUNCT_ASSIGN) && cx_peek_n(p, 1u)->subkind == WASMICC_CPPKW_DELETE;
        if (sym != NULL && sym->type != NULL && sym->type->kind == WASMICC_CX_FUNC && !ds->is_auto &&
            !cx_type_is_dependent(sym->type->ret) && !cx_type_is_dependent(decl->type->ret) &&
            !wasmicc_cx_type_equal_unqual(sym->type->ret, decl->type->ret)) {
            cx_error_with(p, decl->span, "'%1' is already declared with return type '%2'", NULL, decl->name,
                          cx_type_text(p, sym->type->ret), NULL);
        }
        if (sym != NULL && sym->is_defined && cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
            cx_error_with(p, decl->span, "'%1' already has a body", NULL, decl->name, NULL, NULL);
        }
        if (sym != NULL && is_deleted) {
            cx_error_always(p, decl->span, "a function can only be deleted where it is first declared", NULL);
        } else if (sym != NULL && sym->is_deleted && cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
            cx_error_always(p, decl->span, "a deleted function cannot have a body", NULL);
        }
        if (sym == NULL) {
            sym = cx_insert_sym(p, decl->name, decl->type, WASMICC_CXSYM_FUNC, decl->span);
            if (sym != NULL) {
                sym->mangled_name = mname;
                sym->is_static = ds->is_static || in_anon;
                sym->is_inline = ds->is_inline || ds->is_constexpr;
                sym->is_constexpr = ds->is_constexpr;
                sym->is_extern_c = true_ec;
            }
        } else {
            if (ds->is_inline || ds->is_constexpr) sym->is_inline = 1;
            if (ds->is_constexpr) sym->is_constexpr = 1;
            if (ds->is_static || in_anon) sym->is_static = 1;
        }
        if (sym != NULL && attrs->is_noreturn) sym->is_noreturn = 1;
        if (sym != NULL && attrs->is_constructor) sym->is_startup = 1;
        if (sym != NULL && decl->default_args != NULL && decl->param_count > 0u) {
            size_t k;
            if (sym->default_args == NULL || sym->default_arg_count < decl->param_count) {
                wasmicc_cx_expr **nd = (wasmicc_cx_expr **)wasmicc_arena_calloc(
                    p->arena, decl->param_count, sizeof(wasmicc_cx_expr *));
                if (sym->default_args != NULL && sym->default_arg_count > 0u) {
                    memcpy(nd, sym->default_args, sym->default_arg_count * sizeof(wasmicc_cx_expr *));
                }
                sym->default_args = nd;
                sym->default_arg_count = decl->param_count;
            }
            for (k = 0u; k < decl->param_count; ++k) {
                if (decl->default_args[k] == NULL) continue;
                if (sym->default_args[k] != NULL) {
                    cx_error_always(p, decl->param_spans[k], "this parameter has a default value already", "remove this one");
                }
                sym->default_args[k] = decl->default_args[k];
            }
        }
        if (is_deleted) {
            cx_advance(p);
            cx_advance(p);
            if (sym != NULL) sym->is_deleted = 1;
            return 0;
        }
        d = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
        d->kind = WASMICC_CXDECL_FUNC;
        d->sym = sym;
        d->span = decl->span;
        check_default_args(p, sym != NULL ? sym->default_args : NULL, decl);
        d->export_name = attrs->export_name;
        d->import_module = attrs->import_module;
        d->import_name = attrs->import_name;
        if (is_main && d->export_name == NULL) d->export_name = "main";
        if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
            size_t k;
            const char *saved_fn = p->cur_func_name;
            int saved_da = p->deduce_ret_auto;
            const wasmicc_cx_type *saved_shape = p->deduce_ret_shape;
            const wasmicc_cx_type *saved_drt = p->deduced_ret_type;
            d->param_count = decl->param_count;
            if (decl->param_count > 0u) {
                d->params = (wasmicc_cx_sym **)wasmicc_arena_alloc(
                    p->arena, decl->param_count * sizeof(wasmicc_cx_sym *));
            }
            p->cur_func_name = decl->name;
            if (sym != NULL) sym->is_defined = 1;
            cx_push_scope_kind(p, CXSCOPE_FUNC);
            for (k = 0u; k < decl->param_count; ++k) {
                const char *pn = decl->param_names != NULL ? decl->param_names[k] : NULL;
                wasmicc_span psp = decl->param_spans != NULL ? decl->param_spans[k] : decl->span;
                wasmicc_cx_sym *ps;
                if (pn == NULL) pn = cx_fmt_temp_name(p, "_arg", p->temp_counter++);
                ps = cx_insert_sym(p, pn, decl->type->params[k], WASMICC_CXSYM_PARAM, psp);
                d->params[k] = ps;
            }
            cx_begin_result(p, decl->type->ret, ds->is_auto && !decl->has_trailing_ret, ds->is_decltype_auto);
            d->body = cx_parse_block(p);
            if (is_main) end_main(p, d->body);
            if (sym != NULL && sym->is_constexpr) sym->constexpr_decl = d;
            if (ds->is_auto && !decl->has_trailing_ret && sym != NULL) {
                const wasmicc_cx_type *rt = p->deduced_ret_type != NULL
                    ? p->deduced_ret_type : wasmicc_cx_type_prim(WASMICC_CX_VOID);
                sym->type = wasmicc_cx_type_func(
                    p->arena, rt, decl->type->params, decl->type->param_count, decl->type->is_variadic);
            }
            p->deduce_ret_auto = saved_da;
            p->deduce_ret_shape = saved_shape;
            p->deduced_ret_type = saved_drt;
            p->cur_ret_type = NULL;
            cx_pop_scope(p);
            p->cur_func_name = saved_fn;
            cx_append_tu_decl(p, tu, d, tu_cap);
            return 1;
        }
        cx_append_tu_decl(p, tu, d, tu_cap);
    } else {
        wasmicc_cx_expr **args;
        size_t acnt;
        cx_init_form form;
        int has_init;
        wasmicc_cx_sym *sym;
        const char *mname = p->in_extern_c
            ? decl->name
            : wasmicc_cx_mangle_var(p->arena, ns_parts, ns_cnt, decl->name);

        has_init = cx_parse_init_clause(p, &args, &acnt, &form);
        if (!check_var_start(p, ds, decl, has_init) || (p->is_quiet && p->soft_mode == CXSOFT_NONE)) {
            if (cx_lookup_sym_in(p->scope, decl->name) == NULL) (void)cx_insert_sym(p, decl->name, cx_unknown_type(p), WASMICC_CXSYM_GLOBAL, decl->span);
            return 0;
        }
        decl->type = cx_complete_decl_type(p, ds, decl->type, &args, &acnt, &form, decl->span);
        sym = cx_lookup_sym_in(p->scope, decl->name);
        if (sym != NULL && is_class_name(sym)) sym = NULL;
        if (sym == NULL && decl->qual_ns != NULL) {
            cx_error_with(p, decl->span, "the namespace declares no variable '%1'", NULL, decl->name, NULL, NULL);
            p->panic = 1;
            return 1;
        }
        if (sym != NULL ? !check_same_variable(p, sym, decl, !ds->is_extern || has_init)
                        : !check_name_free(p, decl->name, WASMICC_CXSYM_GLOBAL, decl->type, decl->span)) return 0;
        if (sym == NULL) {
            sym = cx_insert_sym(p, decl->name, decl->type, WASMICC_CXSYM_GLOBAL, decl->span);
        } else {
            sym->type = decl->type;
        }
        if (sym != NULL) {
            sym->mangled_name = mname;
            cx_set_align(p, sym, ds);
            sym->is_static = ds->is_static || in_anon;
            sym->is_extern = ds->is_extern;
            sym->is_inline = ds->is_inline;
            sym->is_constexpr = ds->is_constexpr;
            if (ds->is_extern && !has_init) {
                cx_declare_global(p, sym, decl->span);
            } else {
                sym->is_defined = 1;
                cx_define_global(p, sym, args, acnt, form, decl->span);
            }
        }
    }
    return 0;
}

void cx_parse_top_decl(cx_parser *p, wasmicc_cx_tu *tu, size_t *tu_cap)
{
    cx_attrs first_attrs;
    memset(&first_attrs, 0, sizeof(first_attrs));
    parse_attributes(p, &first_attrs);
    if (cx_match_punct(p, WASMICC_CPPPUNCT_SEMI)) return;

    if (cx_at_kw(p, WASMICC_CPPKW_USING)) {
        parse_using(p);
        return;
    }
    if (cx_at_kw(p, WASMICC_CPPKW_STATIC_ASSERT)) {
        parse_static_assert(p);
        return;
    }
    if (cx_at_kw(p, WASMICC_CPPKW_TEMPLATE) ||
        (cx_at_kw(p, WASMICC_CPPKW_EXTERN) && cx_peek_n(p, 1u)->kind == WASMICC_TOK_KEYWORD &&
         cx_peek_n(p, 1u)->subkind == WASMICC_CPPKW_TEMPLATE)) {
        cx_parse_template_decl(p, tu, tu_cap);
        return;
    }

    if (cx_define_special_outside(p)) return;
    if (cx_parse_guide(p, NULL, 0u)) return;

    if (cx_at_kw(p, WASMICC_CPPKW_NAMESPACE) ||
        (cx_at_kw(p, WASMICC_CPPKW_INLINE) && cx_peek_n(p, 1u)->kind == WASMICC_TOK_KEYWORD &&
         cx_peek_n(p, 1u)->subkind == WASMICC_CPPKW_NAMESPACE)) {
        int is_inline_ns = cx_match_kw(p, WASMICC_CPPKW_INLINE);
        cx_namespace *saved_ns = p->cur_ns;
        cx_scope *saved_scope = p->scope;
        cx_namespace *cur = p->cur_ns;
        cx_advance(p); /* namespace */
        if (!is_inline_ns && cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
            cur = cx_get_or_create_ns(p, cur, NULL, 0, 1);
        } else if (!is_inline_ns && cx_peek(p)->kind == WASMICC_TOK_IDENT &&
                   cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                   cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_ASSIGN) {
            const char *aname = cx_advance(p)->text;
            cx_namespace *target;
            cx_advance(p); /* '=' */
            target = parse_ns_path(p);
            if (target != NULL) cx_scope_add_alias(p, p->scope, aname, target);
            cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after namespace alias", "insert ';'");
            return;
        } else {
            do {
                const char *seg;
                int more;
                if (cx_peek(p)->kind != WASMICC_TOK_IDENT) {
                    cx_error_at(p, cx_peek(p)->span, "expected the name of a namespace", NULL);
                    return;
                }
                seg = cx_advance(p)->text;
                more = cx_at_punct(p, WASMICC_CPPPUNCT_COLONCOLON);
                cur = cx_get_or_create_ns(p, cur, seg, (!more && is_inline_ns) ? 1 : 0, 0);
            } while (cx_match_punct(p, WASMICC_CPPPUNCT_COLONCOLON));
        }
        p->cur_ns = cur;
        p->scope = cur->scope;
        cx_expect_punct(p, WASMICC_CPPPUNCT_LBRACE, "expected '{' after namespace", "insert '{'");
        while (!cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_RBRACE)) {
            size_t loop_start = p->pos;
            p->is_quiet = 0;
            cx_parse_top_decl(p, tu, tu_cap);
            end_stmt(p, loop_start);
            if (p->pos == loop_start && !cx_at_eof(p)) cx_advance(p);
        }
        p->is_quiet = 0;
        cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACE,
                        cur->name != NULL ? cx_join(p, "expected '}' to close namespace '", cur->name, "'")
                                          : "expected '}' to close the namespace", "insert '}'");
        p->cur_ns = saved_ns;
        p->scope = saved_scope;
        return;
    }

    if (cx_at_kw(p, WASMICC_CPPKW_EXTERN) && cx_peek_n(p, 1u)->kind == WASMICC_TOK_STR_LIT) {
        cx_advance(p); /* extern */
        cx_advance(p); /* "C" */
        if (cx_match_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
            int saved = p->in_extern_c;
            p->in_extern_c = 1;
            while (!cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_RBRACE)) {
                size_t loop_start = p->pos;
                p->is_quiet = 0;
                cx_parse_top_decl(p, tu, tu_cap);
                end_stmt(p, loop_start);
                if (p->pos == loop_start && !cx_at_eof(p)) cx_advance(p);
            }
            p->in_extern_c = saved;
            p->is_quiet = 0;
            cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACE, "expected '}' to close the block", "insert '}'");
        } else {
            int saved = p->in_extern_c;
            p->in_extern_c = 1;
            cx_parse_top_decl(p, tu, tu_cap);
            p->in_extern_c = saved;
        }
        return;
    }

    {
        cx_decl_specs ds;
        cx_auto_part auto_part;
        memset(&auto_part, 0, sizeof(auto_part));
        p->holds_access = 1;
        cx_parse_decl_specs(p, &ds);
        if (first_attrs.export_name != NULL) ds.attrs.export_name = first_attrs.export_name;
        if (first_attrs.import_module != NULL) ds.attrs.import_module = first_attrs.import_module;
        if (first_attrs.import_name != NULL) ds.attrs.import_name = first_attrs.import_name;
        if (first_attrs.is_noreturn) ds.attrs.is_noreturn = 1;
        if (first_attrs.is_constructor) ds.attrs.is_constructor = 1;
        if (first_attrs.align > ds.attrs.align) ds.attrs.align = first_attrs.align;
        if (ends_type_decl(p, &ds) || (ds.has_no_type && report_no_type(p, p->pos))) {
            cx_check_held_access(p, NULL);
            return;
        }
        do {
            cx_declarator decl;
            cx_place place;
            cx_attrs attrs = ds.attrs;
            const uint32_t shared_align = ds.explicit_align;
            int ended;
            const wasmicc_cx_type *shape = cx_parse_declarator(p, ds.type, 0, &decl);
            if (decl.name == NULL) {
                cx_check_held_access(p, NULL);
                cx_error_at(p, cx_peek(p)->span, "expected a name to declare", NULL);
                return;
            }
            parse_attributes(p, &attrs);
            if (ds.is_typedef && attrs.align > decl.type->c_type->align) {
                cx_error_always(p, decl.span, "an alignment on a typedef is not supported", NULL);
            }
            take_align(&ds, &attrs, decl.type);
            cx_save_place(p, &place);
            if (decl.qual_rec != NULL || decl.qual_ns != NULL) cx_enter_place(p, decl.qual_ns, decl.qual_rec);
            cx_check_held_access(p, decl.name);
            cx_check_outside_specs(p, &ds, &decl);
            if (!ds.is_typedef && decl.qual_rec == NULL && decl.type != NULL && decl.type->kind == WASMICC_CX_FUNC) {
                cx_check_operator(p, &ds, &decl, 0);
            }
            ended = decl.qual_rec != NULL ? cx_define_member_outside(p, &ds, &decl)
                                          : parse_ns_member(p, tu, tu_cap, &ds, &decl, &attrs);
            ds.explicit_align = shared_align;
            cx_restore_place(p, &place);
            if (ended) return;
            check_same_auto(p, &ds, shape, &decl, &auto_part);
        } while (cx_match_punct(p, WASMICC_CPPPUNCT_COMMA));
        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after declaration", "insert ';'");
    }
}

static int has_matching_braces(const cx_parser *p)
{
    size_t k, depth = 0u;
    for (k = 0u; k < p->total; ++k) {
        if (cx_punct_at(p, k, WASMICC_CPPPUNCT_LBRACE)) depth++;
        else if (cx_punct_at(p, k, WASMICC_CPPPUNCT_RBRACE) && depth-- == 0u) return 0;
    }
    return depth == 0u;
}

int wasmicc_cx_parse(
    wasmicc_arena *arena,
    const wasmicc_source_mgr *src,
    wasmicc_diag_list *diags,
    wasmicc_tok *toks,
    size_t tok_count,
    int debug_info,
    wasmicc_cx_tu *out_tu
)
{
    cx_parser p;
    size_t cap = 0u;
    if (arena == NULL || toks == NULL || out_tu == NULL) return 0;

    memset(&p, 0, sizeof(p));
    p.arena = arena;
    p.src = src;
    p.diags = diags;
    p.toks = toks;
    p.count = tok_count;
    p.total = tok_count;
    p.debug_info = debug_info;
    p.pack_elem_cursor = -1;
    cx_push_scope(&p);
    p.global_scope = p.scope;
    p.global_ns = (cx_namespace *)wasmicc_arena_calloc(arena, 1u, sizeof(cx_namespace));
    p.global_ns->scope = p.global_scope;
    p.cur_ns = p.global_ns;
    p.is_unbalanced = !has_matching_braces(&p);
    cx_settle_name_attributes(&p);
    cx_settle_exception_heads(&p);

    memset(out_tu, 0, sizeof(*out_tu));
    out_tu->arena = arena;
    p.cur_tu = out_tu;
    p.cur_tu_cap = &cap;

    while (!cx_at_eof(&p)) {
        size_t loop_start = p.pos;
        p.is_quiet = 0;
        if (cx_at_punct(&p, WASMICC_CPPPUNCT_RBRACE)) {
            cx_error_always(&p, cx_peek(&p)->span, "this '}' closes nothing", "remove '}'");
            cx_advance(&p);
            continue;
        }
        cx_parse_top_decl(&p, out_tu, &cap);
        end_stmt(&p, loop_start);
        if (p.pos == loop_start && !cx_at_eof(&p)) cx_advance(&p);
    }

    cx_complete_used_fns(&p, out_tu);
    cx_warn_unused(&p);
    cx_finish_debug(&p, out_tu);

    if (p.init_stmt_count > 0u) {
        wasmicc_span sp = {0u, 0u, 0u};
        const char *iname = "__wasmicc_tu_init";
        const wasmicc_cx_type *vty = wasmicc_cx_type_func(
            arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), NULL, 0u, 0);
        wasmicc_cx_sym *isym = cx_insert_sym_in(&p, p.global_scope, iname, vty, WASMICC_CXSYM_FUNC, sp);
        wasmicc_cx_decl *d = (wasmicc_cx_decl *)wasmicc_arena_calloc(arena, 1u, sizeof(wasmicc_cx_decl));
        wasmicc_cx_stmt *blk = cx_alloc_stmt(&p, WASMICC_CXSTMT_BLOCK, sp);
        isym->is_static = 1;
        isym->mangled_name = iname;
        blk->as.block.stmts = p.init_stmts;
        blk->as.block.count = p.init_stmt_count;
        d->kind = WASMICC_CXDECL_FUNC;
        d->sym = isym;
        d->span = sp;
        d->body = blk;
        d->is_init = 1;
        cx_append_tu_decl(&p, out_tu, d, &cap);
    }

    return diags == NULL || wasmicc_diag_error_count(diags) == 0u;
}
