#include "cpp_parse.h"
#include "cpp_internal.h"
#include "cpp_mangle.h"

#include <string.h>

typedef struct cx_mem_init_entry {
    const char *name;
    wasmicc_cx_expr **args;
    size_t acnt;
    wasmicc_span span;
} cx_mem_init_entry;

typedef struct cx_decl_wrap {
    enum { WRAP_PTR = 0, WRAP_LREF, WRAP_RREF, WRAP_ARRAY, WRAP_FUNC, WRAP_MEMPTR } kind;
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

static wasmicc_cx_expr *parse_expr(cx_parser *p);
static wasmicc_cx_expr *cx_parse_assign(cx_parser *p);
static const wasmicc_cx_type *parse_record_spec(cx_parser *p, int is_union, int is_class);
static int peek_binop(const cx_parser *p, wasmicc_c_binop *out_op, int *out_prec);
static wasmicc_cx_expr *build_bin_node(
    cx_parser *p, wasmicc_c_binop op, wasmicc_cx_expr *l, wasmicc_cx_expr *r, wasmicc_span sp);
static wasmicc_cx_expr *parse_cast(cx_parser *p);
static void parse_decl_into(cx_parser *p, wasmicc_cx_stmt ***stmts, size_t *cnt, size_t *cap);

/* ---------- Token & Diagnostic Helpers ---------- */

const wasmicc_tok *cx_peek_n(const cx_parser *p, size_t off)
{
    static const wasmicc_tok eof_tok = { WASMICC_TOK_EOF, 0u, 0u, {0u, 0u, 0u}, {0u, 0u, 0u}, "", 0u };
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
        return p->count > 0u ? &p->toks[p->count - 1u] : &eof_tok;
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
    if (p->pos + 1u < p->count) p->pos++;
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

void cx_expect_punct(cx_parser *p, wasmicc_cpp_punct_id pu, const char *msg, const char *fix)
{
    if (cx_match_punct(p, pu)) return;
    cx_error_at(p, cx_peek(p)->span, msg, fix);
}

void cx_expect_tmpl_gt(cx_parser *p, const char *msg, const char *fix)
{
    if (cx_match_tmpl_gt(p)) return;
    cx_error_at(p, cx_peek(p)->span, msg, fix);
}

void cx_sync_stmt(cx_parser *p)
{
    p->panic = 0;
    while (!cx_at_eof(p)) {
        if (cx_at_punct(p, WASMICC_CPPPUNCT_SEMI)) {
            cx_advance(p);
            return;
        }
        if (cx_at_punct(p, WASMICC_CPPPUNCT_RBRACE)) {
            return;
        }
        cx_advance(p);
    }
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

static void skip_attributes(cx_parser *p)
{
    for (;;) {
        if (tok_is_ident_str(cx_peek(p), "__attribute__") || tok_is_ident_str(cx_peek(p), "__attribute")) {
            cx_advance(p);
            if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) cx_skip_balanced_parens(p);
        } else if (!p->pending_gt &&
                   cx_peek(p)->kind == WASMICC_TOK_PUNCT && cx_peek(p)->subkind == WASMICC_CPPPUNCT_LBRACKET &&
                   cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT && cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LBRACKET) {
            int bdepth = 0;
            cx_advance(p); /* '[' */
            cx_advance(p); /* '[' */
            bdepth = 2;
            while (!cx_at_eof(p) && bdepth > 0) {
                if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACKET)) bdepth++;
                else if (cx_at_punct(p, WASMICC_CPPPUNCT_RBRACKET)) bdepth--;
                cx_advance(p);
            }
        } else {
            break;
        }
    }
}

/* ---------- Literal Parsing ---------- */

static int hex_val(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static uint32_t decode_escape(const char *s, size_t end, size_t *pos)
{
    size_t i = *pos;
    unsigned char ch;
    if (i >= end) return 0u;
    ch = (unsigned char)s[i++];
    if (ch != '\\' || i >= end) {
        *pos = i;
        return ch;
    }
    ch = (unsigned char)s[i++];
    switch (ch) {
    case 'n':  *pos = i; return '\n';
    case 't':  *pos = i; return '\t';
    case 'r':  *pos = i; return '\r';
    case 'a':  *pos = i; return '\a';
    case 'b':  *pos = i; return '\b';
    case 'f':  *pos = i; return '\f';
    case 'v':  *pos = i; return '\v';
    case '\\': *pos = i; return '\\';
    case '\'': *pos = i; return '\'';
    case '"':  *pos = i; return '"';
    case '?':  *pos = i; return '?';
    case 'x': {
        uint32_t v = 0u;
        while (i < end && hex_val(s[i]) >= 0) {
            v = (v << 4u) | (uint32_t)hex_val(s[i++]);
        }
        *pos = i;
        return v;
    }
    case '0': case '1': case '2': case '3':
    case '4': case '5': case '6': case '7': {
        uint32_t v = (uint32_t)(ch - '0');
        int cnt = 1;
        while (cnt < 3 && i < end && s[i] >= '0' && s[i] <= '7') {
            v = (v << 3u) | (uint32_t)(s[i++] - '0');
            cnt++;
        }
        *pos = i;
        return v;
    }
    default:
        *pos = i;
        return ch;
    }
}

static wasmicc_cx_expr *parse_int_lit(cx_parser *p, const wasmicc_tok *t)
{
    wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
    const char *s = t->text;
    size_t n = t->text_len;
    size_t i = 0u;
    int base = 10;
    uint64_t val = 0u;
    int has_u = 0, l_cnt = 0;

    if (n >= 2u && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        base = 16;
        i = 2u;
    } else if (n >= 2u && s[0] == '0' && (s[1] == 'b' || s[1] == 'B')) {
        base = 2;
        i = 2u;
    } else if (n >= 2u && s[0] == '0' && s[1] >= '0' && s[1] <= '7') {
        base = 8;
        i = 1u;
    }
    while (i < n) {
        char c = s[i];
        int d;
        if (c == '\'') { i++; continue; }
        d = (base == 16) ? hex_val(c) : (c >= '0' && c <= '9' ? c - '0' : -1);
        if (d < 0 || d >= base) break;
        val = val * (uint64_t)base + (uint64_t)d;
        i++;
    }
    while (i < n) {
        if (s[i] == 'u' || s[i] == 'U') has_u = 1;
        else if (s[i] == 'l' || s[i] == 'L') l_cnt++;
        i++;
    }
    e->as.int_lit.val = (int64_t)val;
    e->is_null_const = (val == 0u);
    if (l_cnt >= 2) {
        e->type = wasmicc_cx_type_prim(has_u ? WASMICC_CX_ULLONG : WASMICC_CX_LLONG);
    } else if (l_cnt == 1) {
        if (!has_u && val > 0x7fffffffULL && base == 10) {
            e->type = wasmicc_cx_type_prim(WASMICC_CX_LLONG);
        } else if (!has_u && val > 0x7fffffffULL) {
            e->type = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
        } else {
            e->type = wasmicc_cx_type_prim(has_u ? WASMICC_CX_ULONG : WASMICC_CX_LONG);
        }
    } else if (has_u) {
        e->type = wasmicc_cx_type_prim(val > 0xffffffffULL ? WASMICC_CX_ULLONG : WASMICC_CX_UINT);
    } else {
        if (val <= 0x7fffffffULL) {
            e->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
        } else if (base != 10 && val <= 0xffffffffULL) {
            e->type = wasmicc_cx_type_prim(WASMICC_CX_UINT);
        } else {
            e->type = wasmicc_cx_type_prim((val > 0x7fffffffffffffffULL && base != 10) ? WASMICC_CX_ULLONG : WASMICC_CX_LLONG);
        }
    }
    return e;
}

static wasmicc_cx_expr *parse_float_lit(cx_parser *p, const wasmicc_tok *t)
{
    wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_FLOAT_LIT, t->span);
    const char *s = t->text;
    size_t n = t->text_len;
    size_t i = 0u;
    double val = 0.0, frac = 0.0, div = 1.0;
    int exp_sign = 1, exp_val = 0;
    int is_float = 0;

    if (n > 0u && (s[n - 1u] == 'f' || s[n - 1u] == 'F')) {
        is_float = 1;
        n--;
    } else if (n > 0u && (s[n - 1u] == 'l' || s[n - 1u] == 'L')) {
        n--;
    }
    if (n >= 2u && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        i = 2u;
        while (i < n) {
            char ch = s[i];
            int d = -1;
            if (ch == '\'') { i++; continue; }
            if (ch >= '0' && ch <= '9') d = ch - '0';
            else if (ch >= 'a' && ch <= 'f') d = 10 + (ch - 'a');
            else if (ch >= 'A' && ch <= 'F') d = 10 + (ch - 'A');
            else break;
            val = val * 16.0 + (double)d;
            i++;
        }
        if (i < n && s[i] == '.') {
            i++;
            div = 16.0;
            while (i < n) {
                char ch = s[i];
                int d = -1;
                if (ch == '\'') { i++; continue; }
                if (ch >= '0' && ch <= '9') d = ch - '0';
                else if (ch >= 'a' && ch <= 'f') d = 10 + (ch - 'a');
                else if (ch >= 'A' && ch <= 'F') d = 10 + (ch - 'A');
                else break;
                val += (double)d / div;
                div *= 16.0;
                i++;
            }
        }
        if (i < n && (s[i] == 'p' || s[i] == 'P')) {
            int k;
            i++;
            if (i < n && (s[i] == '+' || s[i] == '-')) {
                if (s[i] == '-') exp_sign = -1;
                i++;
            }
            while (i < n && ((s[i] >= '0' && s[i] <= '9') || s[i] == '\'')) {
                if (s[i] != '\'') exp_val = exp_val * 10 + (s[i] - '0');
                i++;
            }
            for (k = 0; k < exp_val; ++k) {
                val = (exp_sign < 0) ? (val * 0.5) : (val * 2.0);
            }
        }
        e->as.float_lit.val = is_float ? (double)(float)val : val;
        e->type = wasmicc_cx_type_prim(is_float ? WASMICC_CX_FLOAT : WASMICC_CX_DOUBLE);
        return e;
    }
    while (i < n && ((s[i] >= '0' && s[i] <= '9') || s[i] == '\'')) {
        if (s[i] != '\'') val = val * 10.0 + (double)(s[i] - '0');
        i++;
    }
    if (i < n && s[i] == '.') {
        i++;
        while (i < n && ((s[i] >= '0' && s[i] <= '9') || s[i] == '\'')) {
            if (s[i] != '\'') {
                frac = frac * 10.0 + (double)(s[i] - '0');
                div *= 10.0;
            }
            i++;
        }
        val += frac / div;
    }
    if (i < n && (s[i] == 'e' || s[i] == 'E')) {
        double p10 = 1.0;
        int k;
        i++;
        if (i < n && (s[i] == '+' || s[i] == '-')) {
            if (s[i] == '-') exp_sign = -1;
            i++;
        }
        while (i < n && s[i] >= '0' && s[i] <= '9') {
            exp_val = exp_val * 10 + (s[i] - '0');
            i++;
        }
        for (k = 0; k < exp_val; ++k) p10 *= 10.0;
        val = (exp_sign < 0) ? (val / p10) : (val * p10);
    }
    e->as.float_lit.val = val;
    e->type = wasmicc_cx_type_prim(is_float ? WASMICC_CX_FLOAT : WASMICC_CX_DOUBLE);
    return e;
}

static wasmicc_cx_expr *parse_char_lit(cx_parser *p, const wasmicc_tok *t)
{
    wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
    size_t pos = 0u;
    size_t end = t->text_len > 0u ? t->text_len - 1u : 0u;
    uint32_t ch = 0u;
    while (pos < t->text_len && t->text[pos] != '\'') pos++;
    if (pos < end) pos++;
    if (pos < end) ch = decode_escape(t->text, end, &pos);
    /* In C++, character literals have type char (signed on wasm32). */
    e->as.int_lit.val = (int8_t)(ch & 0xffu);
    e->type = wasmicc_cx_type_prim(WASMICC_CX_CHAR);
    return e;
}

static wasmicc_cx_expr *parse_str_lit(cx_parser *p)
{
    const wasmicc_tok *first = cx_peek(p);
    wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_STR_LIT, first->span);
    size_t cap = 64u, total = 0u;
    char *buf = (char *)wasmicc_arena_alloc(p->arena, cap);
    const wasmicc_cx_type *c_char;

    while (cx_peek(p)->kind == WASMICC_TOK_STR_LIT) {
        const wasmicc_tok *st = cx_advance(p);
        size_t pos = 0u;
        int is_raw = 0;
        while (pos < st->text_len && st->text[pos] != '"') pos++;
        if (pos > 0u && st->text[pos - 1u] == 'R') is_raw = 1;
        if (pos < st->text_len) pos++;
        if (is_raw) {
            size_t op = pos;
            while (op < st->text_len && st->text[op] != '(') op++;
            if (op < st->text_len) {
                size_t dlen = op - pos;
                size_t body_start = op + 1u;
                size_t body_end = st->text_len > (2u + dlen) ? st->text_len - 2u - dlen : body_start;
                if (body_end > body_start) {
                    size_t blen = body_end - body_start;
                    if (total + blen + 2u > cap) {
                        size_t nc = cap * 2u;
                        while (nc < total + blen + 2u) nc *= 2u;
                        {
                            char *nb = (char *)wasmicc_arena_alloc(p->arena, nc);
                            if (nb != NULL && buf != NULL && total > 0u) memcpy(nb, buf, total);
                            buf = nb;
                            cap = nc;
                        }
                    }
                    if (buf != NULL) memcpy(buf + total, st->text + body_start, blen);
                    total += blen;
                }
            }
        } else if (st->text_len > pos + 1u) {
            size_t end = st->text_len - 1u;
            while (pos < end) {
                uint32_t cp = decode_escape(st->text, end, &pos);
                if (total + 2u > cap) {
                    size_t nc = cap * 2u;
                    char *nb = (char *)wasmicc_arena_alloc(p->arena, nc);
                    if (nb != NULL && buf != NULL && total > 0u) memcpy(nb, buf, total);
                    buf = nb;
                    cap = nc;
                }
                if (buf != NULL) buf[total++] = (char)(cp & 0xffu);
            }
        }
    }
    if (buf != NULL) buf[total] = '\0';
    e->as.str_lit.bytes = buf != NULL ? buf : "";
    e->as.str_lit.len = total;
    c_char = wasmicc_cx_type_qual(p->arena, wasmicc_cx_type_prim(WASMICC_CX_CHAR), 1, 0);
    e->type = wasmicc_cx_type_array(p->arena, c_char, (uint32_t)(total + 1u));
    return e;
}

/* ---------- Forward Declarations ---------- */

static int cx_type_strict_equal(const wasmicc_cx_type *a, const wasmicc_cx_type *b)
{
    size_t i;
    if (a == b) return 1;
    if (a == NULL || b == NULL) return 0;
    if (a->kind != b->kind || a->is_const != b->is_const || a->is_volatile != b->is_volatile) return 0;
    switch (a->kind) {
    case WASMICC_CX_PTR:
    case WASMICC_CX_LREF:
    case WASMICC_CX_RREF:
        return cx_type_strict_equal(a->pointee, b->pointee);
    case WASMICC_CX_MEMPTR:
        return cx_type_strict_equal(a->owner_class, b->owner_class) &&
               cx_type_strict_equal(a->pointee, b->pointee);
    case WASMICC_CX_ARRAY:
        if (a->array_len != b->array_len || a->array_len_tparam_idx != b->array_len_tparam_idx) return 0;
        return cx_type_strict_equal(a->elem, b->elem);
    case WASMICC_CX_FUNC:
        if (a->param_count != b->param_count || a->is_variadic != b->is_variadic) return 0;
        if (!cx_type_strict_equal(a->ret, b->ret)) return 0;
        for (i = 0u; i < a->param_count; ++i) {
            if (!cx_type_strict_equal(a->params[i], b->params[i])) return 0;
        }
        return 1;
    case WASMICC_CX_STRUCT:
    case WASMICC_CX_UNION:
        if (a->cls != NULL && b->cls != NULL) return a->cls == b->cls;
        if (a->c_type != NULL && b->c_type != NULL) return a->c_type == b->c_type;
        return a->tag != NULL && b->tag != NULL && strcmp(a->tag, b->tag) == 0;
    case WASMICC_CX_ENUM:
        if (a->c_type != NULL && b->c_type != NULL) return a->c_type == b->c_type;
        return a->tag != NULL && b->tag != NULL && strcmp(a->tag, b->tag) == 0;
    case WASMICC_CX_TPARAM:
        return a->tparam_idx == b->tparam_idx && a->tmpl_def == b->tmpl_def &&
               a->tmpl_arg_count == b->tmpl_arg_count;
    default:
        return 1;
    }
}

static int cx_is_trivially_destructible_ty(const wasmicc_cx_type *t)
{
    if (t == NULL) return 0;
    if (t->unqual_self != NULL) t = t->unqual_self;
    if (t->kind == WASMICC_CX_VOID) return 0;
    if (t->kind == WASMICC_CX_ARRAY) {
        if (t->array_len == 0u) return 0;
        return cx_is_trivially_destructible_ty(t->elem);
    }
    if (t->kind == WASMICC_CX_STRUCT || t->kind == WASMICC_CX_UNION) {
        return !wasmicc_cx_type_has_dtor(t);
    }
    return 1;
}

static int cx_is_trivially_copyable_ty(const wasmicc_cx_type *t)
{
    if (t == NULL) return 0;
    if (t->unqual_self != NULL) t = t->unqual_self;
    if (t->kind == WASMICC_CX_VOID || wasmicc_cx_type_is_ref(t) || t->kind == WASMICC_CX_FUNC) return 0;
    if (t->kind == WASMICC_CX_ARRAY) {
        if (t->array_len == 0u) return 0;
        return cx_is_trivially_copyable_ty(t->elem);
    }
    if (t->kind == WASMICC_CX_STRUCT || t->kind == WASMICC_CX_UNION) {
        if (t->cls == NULL) return 1;
        if (t->cls->has_vtable || t->cls->has_user_dtor || t->cls->has_user_copy_ctor ||
            t->cls->has_user_move_ctor || t->cls->has_user_copy_assign || t->cls->has_user_move_assign) {
            return 0;
        }
        return !wasmicc_cx_type_has_dtor(t);
    }
    return 1;
}

static int is_type_start_at(const cx_parser *p, size_t off)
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
        case WASMICC_CPPKW_INLINE:
        case WASMICC_CPPKW_TYPEDEF:
        case WASMICC_CPPKW_CONSTEXPR:
        case WASMICC_CPPKW_AUTO:
        case WASMICC_CPPKW_DECLTYPE:
        case WASMICC_CPPKW_ALIGNAS:
        case WASMICC_CPPKW_TYPENAME:
            return 1;
        default:
            return 0;
        }
    }
    if (t->kind == WASMICC_TOK_IDENT ||
        (t->kind == WASMICC_TOK_PUNCT && t->subkind == WASMICC_CPPPUNCT_COLONCOLON)) {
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
            if (sym != NULL && sym->kind == WASMICC_CXSYM_TYPEDEF) return 1;
            if (cx_lookup_tpack(p, t->text) != NULL) return 1;
            {
                cx_template_def *td = cx_lookup_template(p, t->text);
                size_t after_gt = 0u;
                if (td != NULL && (td->kind == CXTMPL_CLASS || td->kind == CXTMPL_ALIAS) &&
                    cx_skip_tmpl_angle_pos(p, p->pos + off + 1u, &after_gt)) {
                    if (after_gt < p->count && p->toks[after_gt].kind == WASMICC_TOK_PUNCT &&
                        p->toks[after_gt].subkind == WASMICC_CPPPUNCT_COLONCOLON) {
                        cx_parser *mp = (cx_parser *)p;
                        size_t saved_pos = mp->pos;
                        int saved_pg = mp->pending_gt;
                        wasmicc_cx_type *ity;
                        mp->pos = p->pos + off + 1u;
                        mp->pending_gt = 0;
                        ity = cx_parse_and_instantiate_tmpl_type(mp, td, t->span);
                        mp->pos = saved_pos;
                        mp->pending_gt = saved_pg;
                        if (ity != NULL && ity->cls != NULL && after_gt + 1u < p->count &&
                            p->toks[after_gt + 1u].kind == WASMICC_TOK_IDENT) {
                            const char *mn = p->toks[after_gt + 1u].text;
                            const wasmicc_cx_type *owner = NULL;
                            const wasmicc_cx_member *cm = cx_find_member_in_hierarchy(ity, mn, -1, &owner, NULL);
                            return cm != NULL && cm->kind == WASMICC_CXMEM_TYPEDEF;
                        }
                        return 0;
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
                if (td != NULL && (td->kind == CXTMPL_CLASS || td->kind == CXTMPL_ALIAS) &&
                    cx_skip_tmpl_angle_pos(p, qpos + 1u, &after_gt)) {
                    if (after_gt < p->count && p->toks[after_gt].kind == WASMICC_TOK_PUNCT &&
                        p->toks[after_gt].subkind == WASMICC_CPPPUNCT_LPAREN) {
                        return 0;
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

int cx_is_type_start(const cx_parser *p) { return is_type_start_at(p, 0u); }

/* ---------- Class, Runtime & Scope-Exit Helpers ---------- */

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

static wasmicc_cx_sym *cx_get_rt_alloc(cx_parser *p, int is_arr)
{
    const wasmicc_cx_type *pt = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
    const wasmicc_cx_type *vp = wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID));
    return ensure_rt_func(p, is_arr ? &p->sym_znam : &p->sym_znwm, is_arr ? "_Znam" : "_Znwm", vp, &pt, 1u);
}

static wasmicc_cx_sym *cx_get_rt_free(cx_parser *p, int is_arr)
{
    const wasmicc_cx_type *vp = wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID));
    return ensure_rt_func(p, is_arr ? &p->sym_zda : &p->sym_zdl, is_arr ? "_ZdaPv" : "_ZdlPv",
                          wasmicc_cx_type_prim(WASMICC_CX_VOID), &vp, 1u);
}

static wasmicc_cx_sym *cx_get_rt_atexit(cx_parser *p)
{
    const wasmicc_cx_type *cb = wasmicc_cx_type_ptr(
        p->arena, wasmicc_cx_type_func(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), NULL, 0u, 0));
    return ensure_rt_func(p, &p->sym_atexit, "atexit", wasmicc_cx_type_prim(WASMICC_CX_INT), &cb, 1u);
}

static void cx_add_init_stmt(cx_parser *p, wasmicc_cx_stmt *s)
{
    if (s == NULL) return;
    cx_append_stmt(p, &p->init_stmts, &p->init_stmt_count, &p->init_stmt_cap, s);
}

wasmicc_cx_member *cx_add_class_member(cx_parser *p, wasmicc_cx_class_info *ci)
{
    if (ci->member_count == ci->member_cap) {
        size_t nc = ci->member_cap == 0u ? 16u : ci->member_cap * 2u;
        wasmicc_cx_member *nm = (wasmicc_cx_member *)wasmicc_arena_alloc(
            p->arena, nc * sizeof(wasmicc_cx_member));
        if (nm == NULL) return NULL;
        if (ci->member_count > 0u) memcpy(nm, ci->members, ci->member_count * sizeof(wasmicc_cx_member));
        ci->members = nm;
        ci->member_cap = nc;
    }
    memset(&ci->members[ci->member_count], 0, sizeof(wasmicc_cx_member));
    ci->members[ci->member_count].vslot = -1;
    return &ci->members[ci->member_count++];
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

wasmicc_cx_expr *cx_make_addr_of(cx_parser *p, wasmicc_cx_expr *lv, wasmicc_span sp)
{
    wasmicc_cx_expr *a = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
    a->as.unary.op = WASMICC_CUNOP_ADDR;
    a->as.unary.operand = lv;
    a->type = wasmicc_cx_type_ptr(p->arena, lv->type);
    return a;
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

static wasmicc_cx_expr *cx_emit_vptr_store_expr(
    cx_parser *p, wasmicc_cx_expr *this_ptr, const wasmicc_cx_type *rec, wasmicc_span sp)
{
    const wasmicc_cx_type *vp = wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID));
    const wasmicc_cx_type *vpp = wasmicc_cx_type_ptr(p->arena, vp);
    const wasmicc_cx_type *vppp = wasmicc_cx_type_ptr(p->arena, vpp);
    wasmicc_cx_expr *lhs = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
    wasmicc_cx_expr *vt_id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    wasmicc_cx_expr *asn = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
    if (rec == NULL || rec->cls == NULL || rec->cls->vtable_sym == NULL) return NULL;
    lhs->as.unary.op = WASMICC_CUNOP_DEREF;
    lhs->as.unary.operand = cx_make_cast(p, vppp, this_ptr, sp);
    lhs->type = vpp;
    vt_id->as.ident.sym = rec->cls->vtable_sym;
    vt_id->type = rec->cls->vtable_sym->type;
    asn->as.binary.op = WASMICC_CBIN_ASSIGN;
    asn->as.binary.lhs = lhs;
    asn->as.binary.rhs = cx_make_cast(p, vpp, vt_id, sp);
    asn->type = vpp;
    return asn;
}

wasmicc_cx_expr *cx_emit_virtual_call_expr(
    cx_parser *p, int vslot, const wasmicc_cx_type *fty, wasmicc_cx_expr **args, size_t acnt, wasmicc_span sp)
{
    const wasmicc_cx_type *vp = wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID));
    const wasmicc_cx_type *vpp = wasmicc_cx_type_ptr(p->arena, vp);
    const wasmicc_cx_type *vppp = wasmicc_cx_type_ptr(p->arena, vpp);
    wasmicc_cx_sym *th_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    wasmicc_cx_stmt *vd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
    wasmicc_cx_expr *th_id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    wasmicc_cx_expr *vptr_d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
    wasmicc_cx_expr *slot_i = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
    wasmicc_cx_expr *fn_raw = cx_alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
    wasmicc_cx_expr *fn_cast;
    wasmicc_cx_expr *call = cx_alloc_expr(p, WASMICC_CXEXPR_CALL, sp);
    wasmicc_cx_expr **cargs;
    wasmicc_cx_stmt **bstmts = (wasmicc_cx_stmt **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_stmt *));
    wasmicc_cx_expr *se = cx_alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);

    th_sym->name = cx_fmt_temp_name(p, "_vthis", p->temp_counter++);
    th_sym->mangled_name = th_sym->name;
    th_sym->type = (acnt > 0u && args[0]->type != NULL) ? args[0]->type : vp;
    th_sym->kind = WASMICC_CXSYM_LOCAL;
    vd->as.var_decl.sym = th_sym;
    vd->as.var_decl.init = acnt > 0u ? args[0] : cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
    bstmts[0] = vd;

    th_id->as.ident.sym = th_sym;
    th_id->type = th_sym->type;
    vptr_d->as.unary.op = WASMICC_CUNOP_DEREF;
    vptr_d->as.unary.operand = cx_make_cast(p, vppp, th_id, sp);
    vptr_d->type = vpp;
    slot_i->as.int_lit.val = (int64_t)vslot;
    slot_i->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
    fn_raw->as.index_op.base = vptr_d;
    fn_raw->as.index_op.index = slot_i;
    fn_raw->type = vp;
    fn_cast = cx_make_cast(p, wasmicc_cx_type_ptr(p->arena, fty), fn_raw, sp);

    cargs = acnt > 0u ? (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, acnt * sizeof(wasmicc_cx_expr *)) : NULL;
    if (acnt > 0u) {
        cargs[0] = th_id;
        if (acnt > 1u) memcpy(cargs + 1, args + 1, (acnt - 1u) * sizeof(wasmicc_cx_expr *));
    }
    call->as.call.callee = fn_cast;
    call->as.call.args = cargs;
    call->as.call.arg_count = acnt;
    call->type = (fty != NULL && fty->ret != NULL) ? fty->ret : wasmicc_cx_type_prim(WASMICC_CX_VOID);

    se->as.stmt_expr.stmts = bstmts;
    se->as.stmt_expr.count = 1u;
    se->as.stmt_expr.value = call;
    se->type = call->type;
    return se;
}

static wasmicc_cx_stmt *cx_emit_dtor_call_stmt(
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

static void cx_register_scope_dtor(cx_parser *p, wasmicc_cx_sym *sym, const wasmicc_cx_type *ty)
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

static void cx_emit_dtor_var_list(
    cx_parser *p, const cx_scope *s, wasmicc_cx_stmt ***stmts, size_t *cnt, size_t *cap, wasmicc_span sp)
{
    emit_dtor_var_list_skip(p, s, NULL, stmts, cnt, cap, sp);
}

static int cx_has_active_dtors_to_func(const cx_parser *p)
{
    const cx_scope *s;
    for (s = p->scope; s != NULL; s = s->parent) {
        if (s->dtor_count > 0u) return 1;
        if (s->kind == CXSCOPE_FUNC) break;
    }
    return 0;
}

static void cx_emit_unwind_dtors_skip(
    cx_parser *p, int target_mask, const wasmicc_cx_sym *skip_sym,
    wasmicc_cx_stmt ***stmts, size_t *cnt, size_t *cap, wasmicc_span sp)
{
    const cx_scope *s;
    for (s = p->scope; s != NULL; s = s->parent) {
        emit_dtor_var_list_skip(p, s, skip_sym, stmts, cnt, cap, sp);
        if (((int)s->kind & target_mask) != 0 || s->kind == CXSCOPE_FUNC) break;
    }
}

static void cx_emit_unwind_dtors(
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
        if (ctor_ty != NULL && k < ctor_ty->param_count && ctor_ty->params[k] != NULL &&
            wasmicc_cx_type_is_ref(ctor_ty->params[k])) {
            call_args[k + 1u] = cx_bind_ref_arg(p, ctor_ty->params[k], args[k], args[k]->span);
        } else {
            call_args[k + 1u] = cx_decay(p, args[k]);
        }
    }
    return cx_make_call_expr(p, ctor_sym, call_args, acnt + 1u, sp);
}

static wasmicc_cx_sym *cx_synth_global_dtor_fn(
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
            wasmicc_cx_sym *csym = cm != NULL ? cm->sym : ty->cls->def_ctor_sym;
            const wasmicc_cx_type *cty = cm != NULL ? cm->type : NULL;
            if (csym != NULL) {
                wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
                es->as.expr_stmt.expr = cx_make_ctor_call_with_this(p, csym, cty, obj_addr, args, acnt, sp);
                return es;
            }
        }
    }
    return NULL;
}

wasmicc_cx_stmt *cx_emit_object_init_stmts(
    cx_parser *p, wasmicc_cx_expr *obj_addr, const wasmicc_cx_type *ty,
    wasmicc_cx_expr **args, size_t acnt, wasmicc_span sp)
{
    return cx_emit_object_init_stmts_ex(p, obj_addr, ty, args, acnt, 1, sp);
}

static wasmicc_cx_expr *cx_wrap_full_expr_temps(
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

static wasmicc_cx_expr *parse_full_expr(cx_parser *p)
{
    size_t mark = p->full_temp_count;
    wasmicc_span sp = cx_peek(p)->span;
    wasmicc_cx_expr *e = parse_expr(p);
    return cx_wrap_full_expr_temps(p, e, mark, sp);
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

int cx_type_is_record(const wasmicc_cx_type *ty)
{
    return ty != NULL && (ty->kind == WASMICC_CX_STRUCT || ty->kind == WASMICC_CX_UNION);
}

int cx_is_derived(const wasmicc_cx_type *derived, const wasmicc_cx_type *base)
{
    return wasmicc_cx_is_derived_from(derived, base, NULL, NULL);
}

static int cx_type_equal_strict(const wasmicc_cx_type *a, const wasmicc_cx_type *b)
{
    if (a == b) return 1;
    if (a == NULL || b == NULL) return 0;
    if (a->is_const != b->is_const || a->is_volatile != b->is_volatile) return 0;
    return wasmicc_cx_type_equal_unqual(a, b);
}

static int is_pure_zero_tok(const wasmicc_tok *t)
{
    return t != NULL && t->kind == WASMICC_TOK_INT_LIT && t->text != NULL && strcmp(t->text, "0") == 0;
}

static int type_same_param_unqual_top(const wasmicc_cx_type *a, const wasmicc_cx_type *b)
{
    if (a == b) return 1;
    if (a == NULL || b == NULL) return 0;
    if (a->unqual_self != NULL) a = a->unqual_self;
    if (b->unqual_self != NULL) b = b->unqual_self;
    return cx_type_equal_strict(a, b);
}

static int is_covariant_return_ok(const wasmicc_cx_type *der_ret, const wasmicc_cx_type *base_ret)
{
    if (der_ret == NULL || base_ret == NULL) return 0;
    if (cx_type_equal_strict(der_ret, base_ret)) return 1;
    if (der_ret->kind == WASMICC_CX_PTR && base_ret->kind == WASMICC_CX_PTR) {
        if (cx_type_is_record(der_ret->pointee) && cx_type_is_record(base_ret->pointee)) {
            return cx_is_derived(der_ret->pointee, base_ret->pointee) &&
                   !(der_ret->pointee->is_const && !base_ret->pointee->is_const);
        }
    }
    if (der_ret->kind == WASMICC_CX_RREF && base_ret->kind == WASMICC_CX_RREF) {
        if (cx_type_is_record(der_ret->pointee) && cx_type_is_record(base_ret->pointee)) {
            return cx_is_derived(der_ret->pointee, base_ret->pointee) &&
                   !(der_ret->pointee->is_const && !base_ret->pointee->is_const);
        }
    }
    if (der_ret->kind == WASMICC_CX_LREF && base_ret->kind == WASMICC_CX_LREF) {
        if (cx_type_is_record(der_ret->pointee) && cx_type_is_record(base_ret->pointee)) {
            return cx_is_derived(der_ret->pointee, base_ret->pointee) &&
                   !(der_ret->pointee->is_const && !base_ret->pointee->is_const);
        }
    }
    return 0;
}

static int methods_override_match(const wasmicc_cx_member *bm, const wasmicc_cx_member *dm)
{
    size_t k;
    if (bm == NULL || dm == NULL) return 0;
    if (bm->kind == WASMICC_CXMEM_DTOR && dm->kind == WASMICC_CXMEM_DTOR) return 1;
    if (bm->kind != WASMICC_CXMEM_METHOD || dm->kind != WASMICC_CXMEM_METHOD) return 0;
    if (bm->is_static || dm->is_static) return 0;
    if (bm->name == NULL || dm->name == NULL || strcmp(bm->name, dm->name) != 0) return 0;
    if (bm->is_const_method != dm->is_const_method || bm->ref_qual != dm->ref_qual) return 0;
    if (bm->type == NULL || dm->type == NULL) return 0;
    if (bm->type->param_count != dm->type->param_count || bm->type->is_variadic != dm->type->is_variadic) return 0;
    for (k = 0u; k < bm->type->param_count; ++k) {
        if (!type_same_param_unqual_top(bm->type->params[k], dm->type->params[k])) return 0;
    }
    if (strcmp(bm->name, "operator$conv") == 0) {
        return cx_type_equal_strict(dm->type->ret, bm->type->ret);
    }
    return 1;
}

static void cx_build_class_vtable(cx_parser *p, wasmicc_cx_type *rec, int has_vt, wasmicc_span sp)
{
    wasmicc_cx_class_info *ci = rec != NULL ? rec->cls : NULL;
    wasmicc_cx_sym **entries = NULL;
    wasmicc_cx_member **vmembers = NULL;
    size_t sz = 0u, cap = 0u, i, k;
    if (ci == NULL) return;
    if (ci->base_class != NULL && ci->base_class->cls != NULL && ci->base_class->cls->vtable_size > 0u) {
        const wasmicc_cx_class_info *bci = ci->base_class->cls;
        sz = bci->vtable_size;
        cap = sz + 8u;
        entries = (wasmicc_cx_sym **)wasmicc_arena_alloc(p->arena, cap * sizeof(wasmicc_cx_sym *));
        vmembers = (wasmicc_cx_member **)wasmicc_arena_alloc(p->arena, cap * sizeof(wasmicc_cx_member *));
        memcpy(entries, bci->vtable_entries, sz * sizeof(wasmicc_cx_sym *));
        memcpy(vmembers, bci->vtable_members, sz * sizeof(wasmicc_cx_member *));
    }
    for (i = 0u; i < ci->member_count; ++i) {
        wasmicc_cx_member *m = &ci->members[i];
        int found_slot = -1;
        if (m->kind != WASMICC_CXMEM_METHOD && m->kind != WASMICC_CXMEM_DTOR) continue;
        if (m->is_static || m->owner_class != NULL) continue;
        for (k = 0u; k < sz; ++k) {
            if (methods_override_match(vmembers[k], m)) {
                found_slot = (int)k;
                break;
            }
        }
        if (found_slot >= 0) {
            wasmicc_cx_member *bm = vmembers[found_slot];
            if (m->kind == WASMICC_CXMEM_METHOD && !is_covariant_return_ok(m->type->ret, bm->type->ret)) {
                cx_error_always(p, m->sym != NULL ? m->sym->span : sp,
                             "virtual function overrides with an incompatible return type", NULL);
            }
            if (bm->is_final) {
                cx_error_always(p, m->sym != NULL ? m->sym->span : sp,
                             "cannot override 'final' function", NULL);
            }
            m->is_virtual = 1;
            m->vslot = (int32_t)found_slot;
            if (m->sym != NULL) {
                m->sym->is_virtual = 1;
                m->sym->vslot = (int32_t)found_slot;
            }
            entries[found_slot] = m->is_pure_virtual ? NULL : m->sym;
            vmembers[found_slot] = m;
            has_vt = 1;
        } else {
            if (m->is_override) {
                cx_error_always(p, m->sym != NULL ? m->sym->span : sp,
                             "function marked 'override' does not override any base class member", NULL);
            }
            if (m->is_virtual) {
                if (sz == cap) {
                    size_t nc = cap == 0u ? 8u : cap * 2u;
                    wasmicc_cx_sym **ne = (wasmicc_cx_sym **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_sym *));
                    wasmicc_cx_member **nm = (wasmicc_cx_member **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_member *));
                    if (sz > 0u) {
                        memcpy(ne, entries, sz * sizeof(wasmicc_cx_sym *));
                        memcpy(nm, vmembers, sz * sizeof(wasmicc_cx_member *));
                    }
                    entries = ne; vmembers = nm; cap = nc;
                }
                m->vslot = (int32_t)sz;
                if (m->sym != NULL) {
                    m->sym->is_virtual = 1;
                    m->sym->vslot = (int32_t)sz;
                }
                entries[sz] = m->is_pure_virtual ? NULL : m->sym;
                vmembers[sz] = m;
                sz++;
                has_vt = 1;
            }
        }
    }
    for (k = 0u; k < sz; ++k) {
        if (vmembers[k] != NULL && vmembers[k]->is_pure_virtual) {
            ci->is_abstract = 1;
            break;
        }
    }
    ci->has_vtable = (has_vt || sz > 0u) ? 1 : 0;
    ci->vtable_size = sz;
    ci->vtable_entries = entries;
    ci->vtable_members = vmembers;
    if (ci->has_vtable && sz > 0u && p->cur_tu != NULL && p->cur_tu_cap != NULL) {
        const wasmicc_cx_type *vp = wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID));
        const wasmicc_cx_type *vt_ty = wasmicc_cx_type_array(p->arena, vp, (uint32_t)sz);
        uint32_t ptr_sz = (vp->c_type != NULL && vp->c_type->size > 0u) ? vp->c_type->size : 4u;
        wasmicc_cx_sym *vsym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        wasmicc_cx_init_item *items = (wasmicc_cx_init_item *)wasmicc_arena_calloc(
            p->arena, sz, sizeof(wasmicc_cx_init_item));
        wasmicc_cx_expr *init_e = cx_alloc_expr(p, WASMICC_CXEXPR_INIT_LIST, sp);
        wasmicc_cx_decl *d = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
        vsym->name = cx_fmt_temp_name(p, "__wasmicc_vt_", p->temp_counter++);
        vsym->mangled_name = vsym->name;
        vsym->type = vt_ty;
        vsym->kind = WASMICC_CXSYM_GLOBAL;
        vsym->is_static = 1;
        for (k = 0u; k < sz; ++k) {
            wasmicc_cx_expr *slot_e;
            if (entries[k] != NULL) {
                wasmicc_cx_expr *fn = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                fn->as.ident.sym = entries[k];
                fn->type = entries[k]->type;
                slot_e = cx_make_cast(p, vp, cx_decay(p, fn), sp);
            } else {
                wasmicc_cx_expr *z = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                z->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                slot_e = cx_make_cast(p, vp, z, sp);
            }
            items[k].offset = (uint32_t)(k * (size_t)ptr_sz);
            items[k].target_type = vp;
            items[k].value = slot_e;
        }
        init_e->as.init_list.items = items;
        init_e->as.init_list.item_count = sz;
        init_e->type = vt_ty;
        d->kind = WASMICC_CXDECL_GLOBAL_VAR;
        d->sym = vsym;
        d->span = sp;
        d->init = init_e;
        cx_append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
        ci->vtable_sym = vsym;
    }
}

static void cx_ensure_implicit_dtor(cx_parser *p, wasmicc_cx_type *rec, wasmicc_span sp)
{
    wasmicc_cx_class_info *ci = rec->cls;
    size_t i;
    int need = 0;
    int base_virt = 0;
    (void)sp;
    if (ci == NULL || ci->has_user_dtor || ci->dtor_sym != NULL) return;
    if (ci->base_class != NULL && ci->base_class->cls != NULL && ci->base_class->cls->dtor_sym != NULL) {
        need = 1;
        base_virt = ci->base_class->cls->dtor_sym->is_virtual;
    }
    if (!need) {
        for (i = 0u; i < ci->member_count; ++i) {
            if (ci->members[i].kind == WASMICC_CXMEM_FIELD &&
                wasmicc_cx_type_has_dtor(ci->members[i].type)) {
                need = 1;
                break;
            }
        }
    }
    if (!need) return;
    {
        const wasmicc_cx_type *this_pt = wasmicc_cx_type_ptr(p->arena, rec);
        const wasmicc_cx_type *c_fty = wasmicc_cx_type_func(
            p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), &this_pt, 1u, 0);
        const wasmicc_cx_type *u_fty = wasmicc_cx_type_func(
            p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), NULL, 0u, 0);
        wasmicc_cx_sym *dsym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        wasmicc_cx_member *cm;
        dsym->name = rec->tag != NULL ? rec->tag : "~";
        dsym->mangled_name = wasmicc_cx_mangle_method(
            p->arena, ci->ns_parts, ci->ns_count, 0, 2, dsym->name, NULL);
        dsym->type = c_fty;
        dsym->kind = WASMICC_CXSYM_FUNC;
        dsym->is_inline = 1;
        dsym->is_virtual = base_virt;
        cm = cx_add_class_member(p, ci);
        if (cm != NULL) {
            cm->kind = WASMICC_CXMEM_DTOR;
            cm->access = WASMICC_CXACC_PUBLIC;
            cm->name = dsym->name;
            cm->type = u_fty;
            cm->sym = dsym;
            cm->is_virtual = base_virt;
            cm->is_defaulted = 1;
        }
        ci->dtor_sym = dsym;
    }
}

uint32_t cx_compute_base_offset(const wasmicc_cx_type *derived, const wasmicc_cx_type *base)
{
    uint32_t off = 0u;
    const wasmicc_cx_type *cur = derived;
    if (cur != NULL && cur->unqual_self != NULL) cur = cur->unqual_self;
    if (base != NULL && base->unqual_self != NULL) base = base->unqual_self;
    while (cur != NULL && cur != base &&
           !(cur->c_type != NULL && base != NULL && cur->c_type == base->c_type)) {
        if (cur->cls == NULL || cur->cls->base_class == NULL) break;
        off += cur->cls->base_offset;
        cur = cur->cls->base_class;
        if (cur->unqual_self != NULL) cur = cur->unqual_self;
    }
    return off;
}

static uint32_t cx_compute_member_offset_in_class(const wasmicc_cx_type *rec, const char *name)
{
    const wasmicc_cx_type *owner = NULL;
    wasmicc_cx_access comb = WASMICC_CXACC_PUBLIC;
    const wasmicc_cx_member *cm = cx_find_member_in_hierarchy(rec, name, WASMICC_CXMEM_FIELD, &owner, &comb);
    uint32_t boff = 0u;
    const wasmicc_c_field *cf = NULL;
    (void)comb;
    if (cm == NULL || owner == NULL) return 0u;
    boff = cx_compute_base_offset(rec, owner);
    if (owner->c_type != NULL) cf = wasmicc_c_type_find_field(owner->c_type, name);
    return boff + (cf != NULL ? cf->offset : 0u);
}

static void cx_collect_hierarchy_methods(
    const wasmicc_cx_type *rec, const char *name,
    wasmicc_cx_sym ***cands, size_t *cnt, size_t *cap, wasmicc_arena *arena)
{
    const wasmicc_cx_type *cur = rec;
    int depth = 0;
    while (cur != NULL && depth < 32) {
        size_t i;
        if (cur->unqual_self != NULL) cur = cur->unqual_self;
        if (cur->cls == NULL) break;
        for (i = 0u; i < cur->cls->member_count; ++i) {
            const wasmicc_cx_member *m = &cur->cls->members[i];
            if (m->kind == WASMICC_CXMEM_METHOD && m->name != NULL &&
                strcmp(m->name, name) == 0 && m->sym != NULL) {
                cx_add_cand_sym(cands, cnt, cap, arena, m->sym);
            }
        }
        if (*cnt > 0u) break;
        cur = cur->cls->base_class;
        depth++;
    }
}

static void cx_populate_implicit_dtor_body(cx_parser *p, wasmicc_cx_type *rec, wasmicc_span sp)
{
    wasmicc_cx_class_info *ci = rec->cls;
    size_t i;
    int is_def_dtor = 0;
    wasmicc_cx_sym *dsym, *this_sym;
    wasmicc_cx_stmt **stmts = NULL;
    size_t cnt = 0u, cap = 0u;
    wasmicc_cx_decl *d;
    wasmicc_cx_stmt *blk;
    const wasmicc_cx_type *this_pt;
    if (ci == NULL || ci->dtor_sym == NULL) return;
    if (!ci->has_user_dtor) {
        is_def_dtor = 1;
    } else {
        for (i = 0u; i < ci->member_count; ++i) {
            const wasmicc_cx_member *m = &ci->members[i];
            if (m->kind == WASMICC_CXMEM_DTOR && m->is_defaulted && m->body_end == m->body_start) {
                is_def_dtor = 1;
                break;
            }
        }
    }
    if (!is_def_dtor) return;
    dsym = ci->dtor_sym;
    this_pt = wasmicc_cx_type_ptr(p->arena, rec);
    this_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    this_sym->name = "this";
    this_sym->mangled_name = "this";
    this_sym->type = this_pt;
    this_sym->kind = WASMICC_CXSYM_PARAM;
    if (ci->has_vtable && ci->vtable_sym != NULL) {
        wasmicc_cx_expr *th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        wasmicc_cx_stmt *vs = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
        th->as.ident.sym = this_sym;
        th->type = this_pt;
        vs->as.expr_stmt.expr = cx_emit_vptr_store_expr(p, th, rec, sp);
        if (vs->as.expr_stmt.expr != NULL) cx_append_stmt(p, &stmts, &cnt, &cap, vs);
    }
    for (i = ci->member_count; i > 0u; --i) {
        const wasmicc_cx_member *fm = &ci->members[i - 1u];
        if (fm->kind == WASMICC_CXMEM_FIELD && wasmicc_cx_type_has_dtor(fm->type)) {
            wasmicc_cx_expr *th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
            wasmicc_cx_expr *mem = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
            wasmicc_cx_stmt *fd;
            th->as.ident.sym = this_sym;
            th->type = this_pt;
            mem->as.member.base = th;
            mem->as.member.field_name = fm->name;
            mem->as.member.field = wasmicc_c_type_find_field(rec->c_type, fm->name);
            mem->as.member.is_arrow = 1;
            mem->type = fm->type;
            fd = cx_emit_dtor_call_stmt(p, cx_make_addr_of(p, mem, sp), fm->type, sp);
            if (fd != NULL) cx_append_stmt(p, &stmts, &cnt, &cap, fd);
        }
    }
    if (ci->base_class != NULL && ci->base_class->cls != NULL && ci->base_class->cls->dtor_sym != NULL) {
        wasmicc_cx_expr *th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        wasmicc_cx_expr *bptr;
        wasmicc_cx_expr **args = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_expr *));
        wasmicc_cx_stmt *bd = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
        th->as.ident.sym = this_sym;
        th->type = this_pt;
        bptr = cx_adjust_ptr_offset(p, th, wasmicc_cx_type_ptr(p->arena, ci->base_class),
                                 (int32_t)ci->base_offset, sp);
        args[0] = bptr;
        bd->as.expr_stmt.expr = cx_make_call_expr(p, ci->base_class->cls->dtor_sym, args, 1u, sp);
        cx_append_stmt(p, &stmts, &cnt, &cap, bd);
    }
    blk = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
    blk->as.block.stmts = stmts;
    blk->as.block.count = cnt;
    d = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
    d->kind = WASMICC_CXDECL_FUNC;
    d->sym = dsym;
    d->span = sp;
    d->param_count = 1u;
    d->params = (wasmicc_cx_sym **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_sym *));
    d->params[0] = this_sym;
    d->body = blk;
    if (p->cur_tu != NULL && p->cur_tu_cap != NULL) cx_append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
}

static void cx_emit_ctor_prologue(
    cx_parser *p, wasmicc_cx_type *rec, wasmicc_cx_sym *this_sym,
    size_t init_start, size_t init_end,
    wasmicc_cx_stmt ***stmts, size_t *cnt, size_t *cap, wasmicc_span sp)
{
    wasmicc_cx_class_info *ci = rec->cls;
    cx_mem_init_entry *entries = NULL;
    size_t ecnt = 0u, ecap = 0u, i, j;
    int delegating = 0;

    if (init_start < init_end) {
        size_t saved = p->pos;
        p->pos = init_start;
        while (p->pos < init_end && !cx_at_eof(p)) {
            if (cx_peek(p)->kind != WASMICC_TOK_IDENT) break;
            {
                const char *mname = cx_advance(p)->text;
                wasmicc_span msp = cx_peek_n(p, -1)->span;
                wasmicc_cx_expr **margs = NULL;
                size_t macnt = 0u, macap = 0u;
                wasmicc_cpp_punct_id close_tok = WASMICC_CPPPUNCT_RPAREN;
                if (cx_match_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
                    close_tok = WASMICC_CPPPUNCT_RPAREN;
                } else if (cx_match_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                    close_tok = WASMICC_CPPPUNCT_RBRACE;
                } else {
                    break;
                }
                while (p->pos < init_end && !cx_at_eof(p) && !cx_at_punct(p, close_tok)) {
                    wasmicc_cx_expr *a = cx_parse_assign(p);
                    if (macnt == macap) {
                        size_t nc = macap == 0u ? 4u : macap * 2u;
                        wasmicc_cx_expr **na = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_expr *));
                        if (macnt > 0u) memcpy(na, margs, macnt * sizeof(wasmicc_cx_expr *));
                        margs = na; macap = nc;
                    }
                    margs[macnt++] = a;
                    if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
                }
                cx_expect_punct(p, close_tok, "expected closing delimiter in member initializer", NULL);
                if (ecnt == 0u && rec->tag != NULL && strcmp(mname, rec->tag) == 0) {
                    wasmicc_cx_member *cm = cx_select_class_ctor(p, rec, &margs, &macnt, msp);
                    if (cm != NULL && cm->sym != NULL) {
                        wasmicc_cx_expr *th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, msp);
                        wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, msp);
                        th->as.ident.sym = this_sym;
                        th->type = this_sym->type;
                        es->as.expr_stmt.expr = cx_make_ctor_call_with_this(
                            p, cm->sym, cm->type, th, margs, macnt, msp);
                        cx_append_stmt(p, stmts, cnt, cap, es);
                    }
                    delegating = 1;
                    break;
                }
                if (ecnt == ecap) {
                    size_t nc = ecap == 0u ? 8u : ecap * 2u;
                    cx_mem_init_entry *ne = (cx_mem_init_entry *)wasmicc_arena_alloc(p->arena, nc * sizeof(cx_mem_init_entry));
                    if (ecnt > 0u) memcpy(ne, entries, ecnt * sizeof(cx_mem_init_entry));
                    entries = ne; ecap = nc;
                }
                entries[ecnt].name = mname;
                entries[ecnt].args = margs;
                entries[ecnt].acnt = macnt;
                entries[ecnt].span = msp;
                ecnt++;
                if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
            }
        }
        p->pos = saved;
    }

    if (delegating) return;

    if (ci->base_class != NULL && ci->base_class->cls != NULL) {
        wasmicc_cx_expr **bargs = NULL;
        size_t bacnt = 0u;
        wasmicc_span bsp = sp;
        wasmicc_cx_expr *th_b = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        wasmicc_cx_expr *bptr;
        wasmicc_cx_stmt *bos;
        if (ci->base_class->tag != NULL) {
            for (j = 0u; j < ecnt; ++j) {
                if (strcmp(entries[j].name, ci->base_class->tag) == 0) {
                    bargs = entries[j].args;
                    bacnt = entries[j].acnt;
                    bsp = entries[j].span;
                    break;
                }
            }
        }
        th_b->as.ident.sym = this_sym;
        th_b->type = this_sym->type;
        bptr = cx_adjust_ptr_offset(p, th_b, wasmicc_cx_type_ptr(p->arena, ci->base_class),
                                 (int32_t)ci->base_offset, bsp);
        bos = cx_emit_object_init_stmts(p, bptr, ci->base_class, bargs, bacnt, bsp);
        if (bos != NULL) cx_append_stmt(p, stmts, cnt, cap, bos);
    }

    if (ci->has_vtable && ci->vtable_sym != NULL) {
        wasmicc_cx_expr *th_v = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        wasmicc_cx_expr *vstore;
        th_v->as.ident.sym = this_sym;
        th_v->type = this_sym->type;
        vstore = cx_emit_vptr_store_expr(p, th_v, rec, sp);
        if (vstore != NULL) {
            wasmicc_cx_stmt *vs = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
            vs->as.expr_stmt.expr = vstore;
            cx_append_stmt(p, stmts, cnt, cap, vs);
        }
    }

    for (i = 0u; i < ci->member_count; ++i) {
        const wasmicc_cx_member *fm = &ci->members[i];
        const cx_mem_init_entry *mi = NULL;
        wasmicc_cx_expr *val = NULL;
        if (fm->kind != WASMICC_CXMEM_FIELD || fm->name == NULL || fm->owner_class != NULL) continue;
        for (j = 0u; j < ecnt; ++j) {
            if (strcmp(entries[j].name, fm->name) == 0) { mi = &entries[j]; break; }
        }
        if (mi != NULL && fm->type != NULL &&
            (fm->type->kind == WASMICC_CX_STRUCT || fm->type->kind == WASMICC_CX_UNION) &&
            fm->type->cls != NULL && fm->type->cls->has_user_ctor) {
            wasmicc_cx_expr *th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, mi->span);
            wasmicc_cx_expr *mem = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, mi->span);
            wasmicc_cx_stmt *os;
            th->as.ident.sym = this_sym;
            th->type = this_sym->type;
            mem->as.member.base = th;
            mem->as.member.field_name = fm->name;
            mem->as.member.field = wasmicc_c_type_find_field(rec->c_type, fm->name);
            mem->as.member.is_arrow = 1;
            mem->type = fm->type;
            os = cx_emit_object_init_stmts(p, cx_make_addr_of(p, mem, mi->span), fm->type, mi->args, mi->acnt, mi->span);
            if (os != NULL) cx_append_stmt(p, stmts, cnt, cap, os);
            continue;
        }
        if (mi != NULL && mi->acnt >= 1u) {
            val = wasmicc_cx_type_is_ref(fm->type)
                ? cx_bind_ref_arg(p, fm->type, mi->args[0], mi->span) : cx_decay(p, mi->args[0]);
        } else if (fm->default_init != NULL) {
            if (fm->default_init->kind == WASMICC_CXEXPR_BRACED_INIT && fm->type != NULL &&
                (fm->type->kind == WASMICC_CX_STRUCT || fm->type->kind == WASMICC_CX_UNION) &&
                fm->type->cls != NULL && (fm->type->cls->has_user_ctor || fm->type->cls->def_ctor_sym != NULL)) {
                wasmicc_cx_expr *th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                wasmicc_cx_expr *mem = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
                wasmicc_cx_stmt *os;
                th->as.ident.sym = this_sym;
                th->type = this_sym->type;
                mem->as.member.base = th;
                mem->as.member.field_name = fm->name;
                mem->as.member.field = wasmicc_c_type_find_field(rec->c_type, fm->name);
                mem->as.member.is_arrow = 1;
                mem->type = fm->type;
                os = cx_emit_object_init_stmts(
                    p, cx_make_addr_of(p, mem, sp), fm->type,
                    fm->default_init->as.braced_init.elems, fm->default_init->as.braced_init.elem_count, sp);
                if (os != NULL) cx_append_stmt(p, stmts, cnt, cap, os);
                continue;
            }
            val = fm->default_init->kind == WASMICC_CXEXPR_BRACED_INIT
                ? cx_materialize_braced_arg(p, fm->default_init, fm->type) : fm->default_init;
        } else if (fm->type != NULL &&
                   (fm->type->kind == WASMICC_CX_STRUCT || fm->type->kind == WASMICC_CX_UNION) &&
                   fm->type->cls != NULL && (fm->type->cls->has_user_ctor || fm->type->cls->def_ctor_sym != NULL)) {
            wasmicc_cx_expr *th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
            wasmicc_cx_expr *mem = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
            wasmicc_cx_stmt *os;
            th->as.ident.sym = this_sym;
            th->type = this_sym->type;
            mem->as.member.base = th;
            mem->as.member.field_name = fm->name;
            mem->as.member.field = wasmicc_c_type_find_field(rec->c_type, fm->name);
            mem->as.member.is_arrow = 1;
            mem->type = fm->type;
            os = cx_emit_object_init_stmts(p, cx_make_addr_of(p, mem, sp), fm->type, NULL, 0u, sp);
            if (os != NULL) cx_append_stmt(p, stmts, cnt, cap, os);
            continue;
        }
        if (val != NULL) {
            wasmicc_cx_expr *th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
            wasmicc_cx_expr *mem = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
            wasmicc_cx_expr *asn = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
            th->as.ident.sym = this_sym;
            th->type = this_sym->type;
            mem->as.member.base = th;
            mem->as.member.field_name = fm->name;
            mem->as.member.field = wasmicc_c_type_find_field(rec->c_type, fm->name);
            mem->as.member.is_arrow = 1;
            mem->type = fm->type;
            asn->as.binary.op = WASMICC_CBIN_ASSIGN;
            asn->as.binary.lhs = mem;
            asn->as.binary.rhs = val;
            asn->type = fm->type;
            es->as.expr_stmt.expr = asn;
            cx_append_stmt(p, stmts, cnt, cap, es);
        }
    }
}

static void parse_method_body(cx_parser *p, wasmicc_cx_type *rec, wasmicc_cx_member *m)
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
    p->cur_func_name = m->name;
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

    if (m->kind == WASMICC_CXMEM_CTOR && params != NULL) {
        cx_emit_ctor_prologue(p, rec, params[0], m->init_start, m->init_end,
                           &pre_stmts, &pre_cnt, &pre_cap, sym->span);
    }

    p->pos = m->body_start;
    if (m->is_auto_ret) {
        p->deduce_ret_auto = m->is_decltype_auto ? 2 : 1;
        p->deduced_ret_type = NULL;
        p->cur_ret_type = NULL;
    } else {
        p->deduce_ret_auto = 0;
        p->deduced_ret_type = NULL;
        p->cur_ret_type = (m->kind == WASMICC_CXMEM_CTOR || m->kind == WASMICC_CXMEM_DTOR)
            ? wasmicc_cx_type_prim(WASMICC_CX_VOID) : fty->ret;
    }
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
            if (fm->kind == WASMICC_CXMEM_FIELD && fm->owner_class == NULL &&
                wasmicc_cx_type_has_dtor(fm->type) && params != NULL) {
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
    if (sym != NULL && sym->is_constexpr) sym->constexpr_decl = d;
    if (p->cur_tu != NULL && p->cur_tu_cap != NULL) cx_append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
}

static void cx_ensure_implicit_ctor(cx_parser *p, wasmicc_cx_type *rec, wasmicc_span sp)
{
    wasmicc_cx_class_info *ci = rec->cls;
    size_t i;
    int need = 0;
    wasmicc_cx_member *def_user_ctor = NULL;
    if (ci == NULL) return;
    if (ci->has_user_ctor) {
        for (i = 0u; i < ci->member_count; ++i) {
            wasmicc_cx_member *cm = &ci->members[i];
            if (cm->kind == WASMICC_CXMEM_CTOR && cm->is_defaulted && cm->body_end == cm->body_start &&
                cm->type != NULL && cm->type->param_count == 0u && cm->sym != NULL) {
                def_user_ctor = cm;
                break;
            }
        }
        if (def_user_ctor == NULL) return;
        need = 1;
    } else if (ci->def_ctor_sym != NULL) {
        return;
    }
    if (!need && ci->has_vtable) need = 1;
    if (!need && ci->base_class != NULL && ci->base_class->cls != NULL &&
        (ci->base_class->cls->def_ctor_sym != NULL || ci->base_class->cls->has_user_ctor ||
         ci->base_class->cls->has_vtable)) {
        need = 1;
    }
    if (!need) {
        for (i = 0u; i < ci->member_count; ++i) {
            const wasmicc_cx_member *fm = &ci->members[i];
            if (fm->kind == WASMICC_CXMEM_FIELD && fm->owner_class == NULL) {
                if (fm->default_init != NULL) { need = 1; break; }
                if (fm->type != NULL && (fm->type->kind == WASMICC_CX_STRUCT || fm->type->kind == WASMICC_CX_UNION) &&
                    fm->type->cls != NULL && (fm->type->cls->has_user_ctor || fm->type->cls->def_ctor_sym != NULL)) {
                    need = 1;
                    break;
                }
            }
        }
    }
    if (!need) return;
    {
        const wasmicc_cx_type *this_pt = wasmicc_cx_type_ptr(p->arena, rec);
        const wasmicc_cx_type *u_fty = wasmicc_cx_type_func(
            p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), NULL, 0u, 0);
        const wasmicc_cx_type *c_fty = wasmicc_cx_type_func(
            p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), &this_pt, 1u, 0);
        wasmicc_cx_sym *csym = def_user_ctor != NULL ? def_user_ctor->sym
            : (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        wasmicc_cx_sym *this_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        wasmicc_cx_stmt **stmts = NULL;
        size_t cnt = 0u, cap = 0u;
        wasmicc_cx_stmt *blk;
        wasmicc_cx_decl *d;
        wasmicc_cx_member *cm;
        const char *cname = rec->tag != NULL ? rec->tag : "_ctor";
        if (def_user_ctor == NULL) {
            csym->name = cname;
            csym->mangled_name = wasmicc_cx_mangle_method(
                p->arena, ci->ns_parts, ci->ns_count, 0, 1, cname, u_fty);
            csym->type = c_fty;
            csym->kind = WASMICC_CXSYM_FUNC;
            csym->is_inline = 1;
        }
        this_sym->name = "this";
        this_sym->mangled_name = "this";
        this_sym->type = this_pt;
        this_sym->kind = WASMICC_CXSYM_PARAM;
        cx_emit_ctor_prologue(p, rec, this_sym, 0u, 0u, &stmts, &cnt, &cap, sp);
        blk = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
        blk->as.block.stmts = stmts;
        blk->as.block.count = cnt;
        d = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
        d->kind = WASMICC_CXDECL_FUNC;
        d->sym = csym;
        d->span = sp;
        d->param_count = 1u;
        d->params = (wasmicc_cx_sym **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_sym *));
        d->params[0] = this_sym;
        d->body = blk;
        if (p->cur_tu != NULL && p->cur_tu_cap != NULL) cx_append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
        if (def_user_ctor == NULL) {
            ci->def_ctor_sym = csym;
            cm = cx_add_class_member(p, ci);
            if (cm != NULL) {
                cm->kind = WASMICC_CXMEM_CTOR;
                cm->access = WASMICC_CXACC_PUBLIC;
                cm->name = cname;
                cm->type = u_fty;
                cm->sym = csym;
                cm->is_defaulted = 1;
            }
        }
    }
}

int cx_type_needs_copy_move_ctor(const wasmicc_cx_type *ty, int is_move)
{
    size_t i;
    if (ty == NULL) return 0;
    if (ty->unqual_self != NULL) ty = ty->unqual_self;
    if (ty->kind == WASMICC_CX_ARRAY) return cx_type_needs_copy_move_ctor(ty->elem, is_move);
    if ((ty->kind != WASMICC_CX_STRUCT && ty->kind != WASMICC_CX_UNION) || ty->cls == NULL) return 0;
    if (ty->cls->has_vtable) return 1;
    if (is_move) {
        if (ty->cls->has_user_move_ctor || ty->cls->move_ctor_sym != NULL ||
            ty->cls->has_user_copy_ctor || ty->cls->copy_ctor_sym != NULL) return 1;
    } else {
        if (ty->cls->has_user_copy_ctor || ty->cls->copy_ctor_sym != NULL) return 1;
    }
    if (ty->cls->base_class != NULL && cx_type_needs_copy_move_ctor(ty->cls->base_class, is_move)) return 1;
    for (i = 0u; i < ty->cls->member_count; ++i) {
        const wasmicc_cx_member *m = &ty->cls->members[i];
        if (m->kind == WASMICC_CXMEM_FIELD && m->owner_class == NULL &&
            cx_type_needs_copy_move_ctor(m->type, is_move)) {
            return 1;
        }
    }
    return 0;
}

static int type_needs_copy_move_assign(const wasmicc_cx_type *ty, int is_move)
{
    size_t i;
    if (ty == NULL) return 0;
    if (ty->unqual_self != NULL) ty = ty->unqual_self;
    if (ty->kind == WASMICC_CX_ARRAY) return type_needs_copy_move_assign(ty->elem, is_move);
    if ((ty->kind != WASMICC_CX_STRUCT && ty->kind != WASMICC_CX_UNION) || ty->cls == NULL) return 0;
    if (is_move) {
        if (ty->cls->has_user_move_assign || ty->cls->move_assign_sym != NULL ||
            ty->cls->has_user_copy_assign || ty->cls->copy_assign_sym != NULL) return 1;
    } else {
        if (ty->cls->has_user_copy_assign || ty->cls->copy_assign_sym != NULL) return 1;
    }
    if (ty->cls->base_class != NULL && type_needs_copy_move_assign(ty->cls->base_class, is_move)) return 1;
    for (i = 0u; i < ty->cls->member_count; ++i) {
        const wasmicc_cx_member *m = &ty->cls->members[i];
        if (m->kind == WASMICC_CXMEM_FIELD && m->owner_class == NULL &&
            type_needs_copy_move_assign(m->type, is_move)) {
            return 1;
        }
    }
    return 0;
}

static wasmicc_cx_expr *cx_make_xvalue_wrap(cx_parser *p, wasmicc_cx_expr *lval, wasmicc_span sp)
{
    wasmicc_cx_expr *d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
    d->as.unary.op = WASMICC_CUNOP_DEREF;
    d->as.unary.operand = cx_make_addr_of(p, lval, sp);
    d->type = lval->type;
    d->is_xvalue = 1;
    return d;
}

static void emit_special_ctor_body(
    cx_parser *p, wasmicc_cx_type *rec, wasmicc_cx_sym *csym, int is_move, wasmicc_span sp)
{
    wasmicc_cx_class_info *ci = rec->cls;
    const wasmicc_cx_type *this_pt = wasmicc_cx_type_ptr(p->arena, rec);
    const wasmicc_cx_type *o_ref = is_move
        ? wasmicc_cx_type_rref(p->arena, rec)
        : wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_qual(p->arena, rec, 1, 0));
    wasmicc_cx_sym *this_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    wasmicc_cx_sym *o_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    wasmicc_cx_stmt **stmts = NULL;
    size_t cnt = 0u, cap = 0u, i;
    wasmicc_cx_stmt *blk;
    wasmicc_cx_decl *d;
    this_sym->name = "this"; this_sym->mangled_name = "this";
    this_sym->type = this_pt; this_sym->kind = WASMICC_CXSYM_PARAM;
    o_sym->name = "o"; o_sym->mangled_name = "o";
    o_sym->type = o_ref; o_sym->kind = WASMICC_CXSYM_PARAM;

    if (ci->base_class != NULL && ci->base_class->cls != NULL) {
        wasmicc_cx_expr *th_b = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        wasmicc_cx_expr *o_id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        wasmicc_cx_expr *o_dr = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
        wasmicc_cx_expr *bm = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
        wasmicc_cx_expr *bptr, *rhs_arg;
        wasmicc_cx_stmt *bos;
        th_b->as.ident.sym = this_sym; th_b->type = this_pt;
        o_id->as.ident.sym = o_sym; o_id->type = o_ref;
        o_dr->as.unary.op = WASMICC_CUNOP_DEREF; o_dr->as.unary.operand = o_id; o_dr->type = o_ref->pointee;
        bm->as.member.base = o_dr; bm->as.member.field_name = "__base";
        bm->as.member.field = wasmicc_c_type_find_field(rec->c_type, "__base");
        bm->type = ci->base_class;
        rhs_arg = is_move ? cx_make_xvalue_wrap(p, bm, sp) : bm;
        bptr = cx_adjust_ptr_offset(p, th_b, wasmicc_cx_type_ptr(p->arena, ci->base_class),
                                 (int32_t)ci->base_offset, sp);
        bos = cx_emit_object_init_stmts_ex(p, bptr, ci->base_class, &rhs_arg, 1u, 1, sp);
        if (bos != NULL) cx_append_stmt(p, &stmts, &cnt, &cap, bos);
    }
    if (ci->has_vtable && ci->vtable_sym != NULL) {
        wasmicc_cx_expr *th_v = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        wasmicc_cx_expr *vstore;
        th_v->as.ident.sym = this_sym; th_v->type = this_pt;
        vstore = cx_emit_vptr_store_expr(p, th_v, rec, sp);
        if (vstore != NULL) {
            wasmicc_cx_stmt *vs = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
            vs->as.expr_stmt.expr = vstore;
            cx_append_stmt(p, &stmts, &cnt, &cap, vs);
        }
    }
    for (i = 0u; i < ci->member_count; ++i) {
        const wasmicc_cx_member *fm = &ci->members[i];
        const wasmicc_c_field *cf;
        wasmicc_cx_expr *th, *lhs_m, *o_id, *o_dr, *rhs_m;
        if (fm->kind != WASMICC_CXMEM_FIELD || fm->name == NULL || fm->owner_class != NULL) continue;
        cf = wasmicc_c_type_find_field(rec->c_type, fm->name);
        if (cf == NULL) continue;
        th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        th->as.ident.sym = this_sym; th->type = this_pt;
        lhs_m = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
        lhs_m->as.member.base = th; lhs_m->as.member.field_name = fm->name;
        lhs_m->as.member.field = cf; lhs_m->as.member.is_arrow = 1; lhs_m->type = fm->type;

        o_id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        o_id->as.ident.sym = o_sym; o_id->type = o_ref;
        o_dr = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
        o_dr->as.unary.op = WASMICC_CUNOP_DEREF; o_dr->as.unary.operand = o_id; o_dr->type = o_ref->pointee;
        rhs_m = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
        rhs_m->as.member.base = o_dr; rhs_m->as.member.field_name = fm->name;
        rhs_m->as.member.field = cf; rhs_m->type = fm->type;

        if (fm->type != NULL && cx_type_is_record(fm->type) && cx_type_needs_copy_move_ctor(fm->type, is_move)) {
            wasmicc_cx_expr *arg = is_move ? cx_make_xvalue_wrap(p, rhs_m, sp) : rhs_m;
            wasmicc_cx_stmt *os = cx_emit_object_init_stmts_ex(
                p, cx_make_addr_of(p, lhs_m, sp), fm->type, &arg, 1u, 1, sp);
            if (os != NULL) cx_append_stmt(p, &stmts, &cnt, &cap, os);
        } else if (fm->type != NULL && fm->type->kind == WASMICC_CX_ARRAY &&
                   fm->type->elem != NULL && cx_type_is_record(fm->type->elem) &&
                   cx_type_needs_copy_move_ctor(fm->type->elem, is_move)) {
            uint32_t k;
            for (k = 0u; k < fm->type->array_len; ++k) {
                wasmicc_cx_expr *idx = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                wasmicc_cx_expr *le = cx_alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
                wasmicc_cx_expr *re = cx_alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
                wasmicc_cx_expr *arg;
                wasmicc_cx_stmt *os;
                idx->as.int_lit.val = (int64_t)k; idx->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                le->as.index_op.base = lhs_m; le->as.index_op.index = idx; le->type = fm->type->elem;
                re->as.index_op.base = rhs_m; re->as.index_op.index = idx; re->type = fm->type->elem;
                arg = is_move ? cx_make_xvalue_wrap(p, re, sp) : re;
                os = cx_emit_object_init_stmts_ex(
                    p, cx_make_addr_of(p, le, sp), fm->type->elem, &arg, 1u, 1, sp);
                if (os != NULL) cx_append_stmt(p, &stmts, &cnt, &cap, os);
            }
        } else if (fm->type != NULL && fm->type->kind != WASMICC_CX_ARRAY) {
            wasmicc_cx_expr *asn = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
            asn->as.binary.op = WASMICC_CBIN_ASSIGN;
            asn->as.binary.lhs = lhs_m; asn->as.binary.rhs = rhs_m; asn->type = fm->type;
            es->as.expr_stmt.expr = asn;
            cx_append_stmt(p, &stmts, &cnt, &cap, es);
        }
    }
    blk = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
    blk->as.block.stmts = stmts; blk->as.block.count = cnt;
    d = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
    d->kind = WASMICC_CXDECL_FUNC;
    d->sym = csym;
    d->span = sp;
    d->param_count = 2u;
    d->params = (wasmicc_cx_sym **)wasmicc_arena_alloc(p->arena, 2u * sizeof(wasmicc_cx_sym *));
    d->params[0] = this_sym;
    d->params[1] = o_sym;
    d->body = blk;
    if (p->cur_tu != NULL && p->cur_tu_cap != NULL) cx_append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
}

static void emit_special_assign_body(
    cx_parser *p, wasmicc_cx_type *rec, wasmicc_cx_sym *msym, int is_move, wasmicc_span sp)
{
    wasmicc_cx_class_info *ci = rec->cls;
    const wasmicc_cx_type *this_pt = wasmicc_cx_type_ptr(p->arena, rec);
    const wasmicc_cx_type *o_ref = is_move
        ? wasmicc_cx_type_rref(p->arena, rec)
        : wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_qual(p->arena, rec, 1, 0));
    wasmicc_cx_sym *this_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    wasmicc_cx_sym *o_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    wasmicc_cx_stmt **stmts = NULL;
    size_t cnt = 0u, cap = 0u, i;
    wasmicc_cx_expr *ret_th;
    wasmicc_cx_stmt *ret_s, *blk;
    wasmicc_cx_decl *d;
    this_sym->name = "this"; this_sym->mangled_name = "this";
    this_sym->type = this_pt; this_sym->kind = WASMICC_CXSYM_PARAM;
    o_sym->name = "o"; o_sym->mangled_name = "o";
    o_sym->type = o_ref; o_sym->kind = WASMICC_CXSYM_PARAM;

    if (ci->base_class != NULL && ci->base_class->cls != NULL) {
        wasmicc_cx_expr *th_b = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        wasmicc_cx_expr *bptr, *lb, *o_id, *o_dr, *rb, *rhs_arg, *op_args[2], *res;
        wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
        th_b->as.ident.sym = this_sym; th_b->type = this_pt;
        bptr = cx_adjust_ptr_offset(p, th_b, wasmicc_cx_type_ptr(p->arena, ci->base_class),
                                 (int32_t)ci->base_offset, sp);
        lb = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
        lb->as.unary.op = WASMICC_CUNOP_DEREF; lb->as.unary.operand = bptr; lb->type = ci->base_class;
        o_id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp); o_id->as.ident.sym = o_sym; o_id->type = o_ref;
        o_dr = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
        o_dr->as.unary.op = WASMICC_CUNOP_DEREF; o_dr->as.unary.operand = o_id; o_dr->type = o_ref->pointee;
        rb = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
        rb->as.member.base = o_dr; rb->as.member.field_name = "__base";
        rb->as.member.field = wasmicc_c_type_find_field(rec->c_type, "__base");
        rb->type = ci->base_class;
        rhs_arg = is_move ? cx_make_xvalue_wrap(p, rb, sp) : rb;
        op_args[0] = lb; op_args[1] = rhs_arg;
        res = cx_try_overloaded_op(p, "operator=", op_args, 2u, sp);
        if (res == NULL) {
            res = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            res->as.binary.op = WASMICC_CBIN_ASSIGN; res->as.binary.lhs = lb; res->as.binary.rhs = rb;
            res->type = ci->base_class;
        }
        es->as.expr_stmt.expr = res;
        cx_append_stmt(p, &stmts, &cnt, &cap, es);
    }

    for (i = 0u; i < ci->member_count; ++i) {
        const wasmicc_cx_member *fm = &ci->members[i];
        const wasmicc_c_field *cf;
        wasmicc_cx_expr *th, *lhs_m, *o_id, *o_dr, *rhs_m;
        if (fm->kind != WASMICC_CXMEM_FIELD || fm->name == NULL || fm->owner_class != NULL) continue;
        cf = wasmicc_c_type_find_field(rec->c_type, fm->name);
        if (cf == NULL || fm->type == NULL || wasmicc_cx_type_is_ref(fm->type)) continue;
        th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp); th->as.ident.sym = this_sym; th->type = this_pt;
        lhs_m = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
        lhs_m->as.member.base = th; lhs_m->as.member.field_name = fm->name;
        lhs_m->as.member.field = cf; lhs_m->as.member.is_arrow = 1; lhs_m->type = fm->type;

        o_id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp); o_id->as.ident.sym = o_sym; o_id->type = o_ref;
        o_dr = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
        o_dr->as.unary.op = WASMICC_CUNOP_DEREF; o_dr->as.unary.operand = o_id; o_dr->type = o_ref->pointee;
        rhs_m = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
        rhs_m->as.member.base = o_dr; rhs_m->as.member.field_name = fm->name;
        rhs_m->as.member.field = cf; rhs_m->type = fm->type;

        if (cx_type_is_record(fm->type)) {
            wasmicc_cx_expr *op_args[2], *res;
            wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
            op_args[0] = lhs_m;
            op_args[1] = is_move ? cx_make_xvalue_wrap(p, rhs_m, sp) : rhs_m;
            res = cx_try_overloaded_op(p, "operator=", op_args, 2u, sp);
            if (res == NULL) {
                res = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
                res->as.binary.op = WASMICC_CBIN_ASSIGN; res->as.binary.lhs = lhs_m; res->as.binary.rhs = rhs_m;
                res->type = fm->type;
            }
            es->as.expr_stmt.expr = res;
            cx_append_stmt(p, &stmts, &cnt, &cap, es);
        } else if (fm->type->kind == WASMICC_CX_ARRAY && fm->type->elem != NULL &&
                   fm->type->elem->kind != WASMICC_CX_ARRAY) {
            uint32_t k;
            for (k = 0u; k < fm->type->array_len; ++k) {
                wasmicc_cx_expr *idx = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                wasmicc_cx_expr *le = cx_alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
                wasmicc_cx_expr *re = cx_alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
                wasmicc_cx_expr *op_args[2], *res;
                wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
                idx->as.int_lit.val = (int64_t)k; idx->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                le->as.index_op.base = lhs_m; le->as.index_op.index = idx; le->type = fm->type->elem;
                re->as.index_op.base = rhs_m; re->as.index_op.index = idx; re->type = fm->type->elem;
                if (cx_type_is_record(fm->type->elem)) {
                    op_args[0] = le; op_args[1] = is_move ? cx_make_xvalue_wrap(p, re, sp) : re;
                    res = cx_try_overloaded_op(p, "operator=", op_args, 2u, sp);
                } else {
                    res = NULL;
                }
                if (res == NULL) {
                    res = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
                    res->as.binary.op = WASMICC_CBIN_ASSIGN; res->as.binary.lhs = le; res->as.binary.rhs = re;
                    res->type = fm->type->elem;
                }
                es->as.expr_stmt.expr = res;
                cx_append_stmt(p, &stmts, &cnt, &cap, es);
            }
        } else {
            wasmicc_cx_expr *asn = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
            asn->as.binary.op = WASMICC_CBIN_ASSIGN; asn->as.binary.lhs = lhs_m; asn->as.binary.rhs = rhs_m;
            asn->type = fm->type;
            es->as.expr_stmt.expr = asn;
            cx_append_stmt(p, &stmts, &cnt, &cap, es);
        }
    }

    ret_th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    ret_th->as.ident.sym = this_sym; ret_th->type = this_pt;
    ret_s = cx_alloc_stmt(p, WASMICC_CXSTMT_RETURN, sp);
    ret_s->as.ret_stmt.expr = ret_th;
    cx_append_stmt(p, &stmts, &cnt, &cap, ret_s);

    blk = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
    blk->as.block.stmts = stmts; blk->as.block.count = cnt;
    d = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
    d->kind = WASMICC_CXDECL_FUNC;
    d->sym = msym;
    d->span = sp;
    d->param_count = 2u;
    d->params = (wasmicc_cx_sym **)wasmicc_arena_alloc(p->arena, 2u * sizeof(wasmicc_cx_sym *));
    d->params[0] = this_sym;
    d->params[1] = o_sym;
    d->body = blk;
    if (p->cur_tu != NULL && p->cur_tu_cap != NULL) cx_append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
}

static void cx_ensure_implicit_special_members(cx_parser *p, wasmicc_cx_type *rec, wasmicc_span sp)
{
    wasmicc_cx_class_info *ci = rec->cls;
    size_t i;
    const char *cname;
    const wasmicc_cx_type *this_pt;
    const wasmicc_cx_type *ret_lref;
    if (ci == NULL) return;
    cname = rec->tag != NULL ? rec->tag : "_ctor";
    this_pt = wasmicc_cx_type_ptr(p->arena, rec);
    ret_lref = wasmicc_cx_type_lref(p->arena, rec);

    /* 1. Emit bodies for user-declared =default copy/move ctors and copy/move assigns */
    for (i = 0u; i < ci->member_count; ++i) {
        wasmicc_cx_member *m = &ci->members[i];
        if (!m->is_defaulted || m->is_deleted || m->body_end > m->body_start || m->sym == NULL) continue;
        if (m->kind == WASMICC_CXMEM_CTOR && m->type != NULL && m->type->param_count == 1u) {
            const wasmicc_cx_type *p0 = m->type->params[0];
            if (p0 != NULL && p0->kind == WASMICC_CX_RREF &&
                wasmicc_cx_type_equal_unqual(p0->pointee, rec)) {
                emit_special_ctor_body(p, rec, m->sym, 1, sp);
            } else if (p0 != NULL && p0->kind == WASMICC_CX_LREF &&
                       wasmicc_cx_type_equal_unqual(p0->pointee, rec)) {
                emit_special_ctor_body(p, rec, m->sym, 0, sp);
            }
        } else if (m->kind == WASMICC_CXMEM_METHOD && !m->is_static && m->name != NULL &&
                   strcmp(m->name, "operator=") == 0 && m->type != NULL && m->type->param_count == 1u) {
            const wasmicc_cx_type *p0 = m->type->params[0];
            if (p0 != NULL && p0->kind == WASMICC_CX_RREF &&
                wasmicc_cx_type_equal_unqual(p0->pointee, rec)) {
                emit_special_assign_body(p, rec, m->sym, 1, sp);
            } else if (p0 != NULL && p0->kind == WASMICC_CX_LREF &&
                       wasmicc_cx_type_equal_unqual(p0->pointee, rec)) {
                emit_special_assign_body(p, rec, m->sym, 0, sp);
            }
        }
    }

    /* 2. Implicit copy constructor */
    if (!ci->has_user_copy_ctor) {
        const wasmicc_cx_type *pt = wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_qual(p->arena, rec, 1, 0));
        const wasmicc_cx_type *u_fty = wasmicc_cx_type_func(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), &pt, 1u, 0);
        if (ci->has_user_move_ctor || ci->has_user_move_assign) {
            wasmicc_cx_member *cm = cx_add_class_member(p, ci);
            if (cm != NULL) {
                cm->kind = WASMICC_CXMEM_CTOR; cm->access = WASMICC_CXACC_PUBLIC;
                cm->name = cname; cm->type = u_fty; cm->is_deleted = 1;
            }
        } else if (cx_type_needs_copy_move_ctor(rec, 0)) {
            const wasmicc_cx_type *c_ptys[2];
            const wasmicc_cx_type *c_fty;
            wasmicc_cx_sym *csym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
            wasmicc_cx_member *cm;
            c_ptys[0] = this_pt; c_ptys[1] = pt;
            c_fty = wasmicc_cx_type_func(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), c_ptys, 2u, 0);
            csym->name = cname;
            csym->mangled_name = wasmicc_cx_mangle_method(p->arena, ci->ns_parts, ci->ns_count, 0, 1, cname, u_fty);
            csym->type = c_fty; csym->kind = WASMICC_CXSYM_FUNC; csym->is_inline = 1;
            emit_special_ctor_body(p, rec, csym, 0, sp);
            ci->copy_ctor_sym = csym;
            cm = cx_add_class_member(p, ci);
            if (cm != NULL) {
                cm->kind = WASMICC_CXMEM_CTOR; cm->access = WASMICC_CXACC_PUBLIC;
                cm->name = cname; cm->type = u_fty; cm->sym = csym; cm->is_defaulted = 1;
            }
        }
    }

    /* 3. Implicit move constructor */
    if (!ci->has_user_move_ctor && !ci->has_user_copy_ctor &&
        !ci->has_user_copy_assign && !ci->has_user_move_assign && !ci->has_user_dtor &&
        cx_type_needs_copy_move_ctor(rec, 1)) {
        const wasmicc_cx_type *pt = wasmicc_cx_type_rref(p->arena, rec);
        const wasmicc_cx_type *u_fty = wasmicc_cx_type_func(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), &pt, 1u, 0);
        const wasmicc_cx_type *c_ptys[2];
        const wasmicc_cx_type *c_fty;
        wasmicc_cx_sym *csym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        wasmicc_cx_member *cm;
        c_ptys[0] = this_pt; c_ptys[1] = pt;
        c_fty = wasmicc_cx_type_func(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), c_ptys, 2u, 0);
        csym->name = cname;
        csym->mangled_name = wasmicc_cx_mangle_method(p->arena, ci->ns_parts, ci->ns_count, 0, 1, cname, u_fty);
        csym->type = c_fty; csym->kind = WASMICC_CXSYM_FUNC; csym->is_inline = 1;
        emit_special_ctor_body(p, rec, csym, 1, sp);
        ci->move_ctor_sym = csym;
        cm = cx_add_class_member(p, ci);
        if (cm != NULL) {
            cm->kind = WASMICC_CXMEM_CTOR; cm->access = WASMICC_CXACC_PUBLIC;
            cm->name = cname; cm->type = u_fty; cm->sym = csym; cm->is_defaulted = 1;
        }
    }

    /* 4. Implicit copy assignment */
    if (!ci->has_user_copy_assign) {
        const wasmicc_cx_type *pt = wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_qual(p->arena, rec, 1, 0));
        const wasmicc_cx_type *u_fty = wasmicc_cx_type_func(p->arena, ret_lref, &pt, 1u, 0);
        if (ci->has_user_move_ctor || ci->has_user_move_assign) {
            const wasmicc_cx_type *c_ptys[2];
            const wasmicc_cx_type *c_fty;
            wasmicc_cx_sym *msym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
            wasmicc_cx_member *cm;
            c_ptys[0] = this_pt; c_ptys[1] = pt;
            c_fty = wasmicc_cx_type_func(p->arena, ret_lref, c_ptys, 2u, 0);
            msym->name = "operator=";
            msym->mangled_name = wasmicc_cx_mangle_method(p->arena, ci->ns_parts, ci->ns_count, 0, 0, "operator=", u_fty);
            msym->type = c_fty; msym->kind = WASMICC_CXSYM_FUNC; msym->is_member_func = 1; msym->is_deleted = 1;
            cm = cx_add_class_member(p, ci);
            if (cm != NULL) {
                cm->kind = WASMICC_CXMEM_METHOD; cm->access = WASMICC_CXACC_PUBLIC;
                cm->name = "operator="; cm->type = u_fty; cm->sym = msym; cm->is_deleted = 1;
            }
        } else if (type_needs_copy_move_assign(rec, 0)) {
            const wasmicc_cx_type *c_ptys[2];
            const wasmicc_cx_type *c_fty;
            wasmicc_cx_sym *msym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
            wasmicc_cx_member *cm;
            c_ptys[0] = this_pt; c_ptys[1] = pt;
            c_fty = wasmicc_cx_type_func(p->arena, ret_lref, c_ptys, 2u, 0);
            msym->name = "operator=";
            msym->mangled_name = wasmicc_cx_mangle_method(p->arena, ci->ns_parts, ci->ns_count, 0, 0, "operator=", u_fty);
            msym->type = c_fty; msym->kind = WASMICC_CXSYM_FUNC; msym->is_inline = 1; msym->is_member_func = 1;
            emit_special_assign_body(p, rec, msym, 0, sp);
            ci->copy_assign_sym = msym;
            cm = cx_add_class_member(p, ci);
            if (cm != NULL) {
                cm->kind = WASMICC_CXMEM_METHOD; cm->access = WASMICC_CXACC_PUBLIC;
                cm->name = "operator="; cm->type = u_fty; cm->sym = msym; cm->is_defaulted = 1;
            }
        }
    }

    /* 5. Implicit move assignment */
    if (!ci->has_user_move_assign && !ci->has_user_copy_ctor &&
        !ci->has_user_copy_assign && !ci->has_user_move_ctor && !ci->has_user_dtor &&
        type_needs_copy_move_assign(rec, 1)) {
        const wasmicc_cx_type *pt = wasmicc_cx_type_rref(p->arena, rec);
        const wasmicc_cx_type *u_fty = wasmicc_cx_type_func(p->arena, ret_lref, &pt, 1u, 0);
        const wasmicc_cx_type *c_ptys[2];
        const wasmicc_cx_type *c_fty;
        wasmicc_cx_sym *msym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        wasmicc_cx_member *cm;
        c_ptys[0] = this_pt; c_ptys[1] = pt;
        c_fty = wasmicc_cx_type_func(p->arena, ret_lref, c_ptys, 2u, 0);
        msym->name = "operator=";
        msym->mangled_name = wasmicc_cx_mangle_method(p->arena, ci->ns_parts, ci->ns_count, 0, 0, "operator=", u_fty);
        msym->type = c_fty; msym->kind = WASMICC_CXSYM_FUNC; msym->is_inline = 1; msym->is_member_func = 1;
        emit_special_assign_body(p, rec, msym, 1, sp);
        ci->move_assign_sym = msym;
        cm = cx_add_class_member(p, ci);
        if (cm != NULL) {
            cm->kind = WASMICC_CXMEM_METHOD; cm->access = WASMICC_CXACC_PUBLIC;
            cm->name = "operator="; cm->type = u_fty; cm->sym = msym; cm->is_defaulted = 1;
        }
    }
}

/* ---------- Type & Declarator Parsing ---------- */

const wasmicc_cx_type *cx_parse_record_spec_into(
    cx_parser *p, int is_union, int is_class, wasmicc_cx_type *pre_rec)
{
    wasmicc_span sp = cx_peek(p)->span;
    const char *tag = NULL;
    const char *short_tag = NULL;
    wasmicc_cx_type *ty = NULL;
    const wasmicc_cx_type *base_ty = NULL;
    wasmicc_cx_access base_acc = is_class ? WASMICC_CXACC_PRIVATE : WASMICC_CXACC_PUBLIC;
    int cls_final = 0;

    if (pre_rec != NULL) {
        ty = pre_rec;
        tag = pre_rec->tag;
        short_tag = pre_rec->tmpl_def != NULL
            ? ((const cx_template_def *)pre_rec->tmpl_def)->name : tag;
    } else if (cx_peek(p)->kind == WASMICC_TOK_IDENT) {
        tag = cx_advance(p)->text;
        short_tag = tag;
    }
    if (tok_is_ident_str(cx_peek(p), "final") &&
        (cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
         (cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_COLON ||
          cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LBRACE))) {
        cx_advance(p);
        cls_final = 1;
    }
    if (cx_at_punct(p, WASMICC_CPPPUNCT_COLON)) {
        cx_advance(p);
        if (cx_match_kw(p, WASMICC_CPPKW_VIRTUAL)) {
            cx_error_always(p, cx_peek(p)->span, "virtual inheritance is not supported", NULL);
        } else {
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
                if (cx_match_kw(p, WASMICC_CPPKW_VIRTUAL)) {
                    cx_error_always(p, cx_peek(p)->span, "virtual inheritance is not supported", NULL);
                    break;
                }
                if (cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) {
                    base_cnt++;
                    continue;
                }
                if (cx_peek(p)->kind == WASMICC_TOK_IDENT || cx_at_punct(p, WASMICC_CPPPUNCT_COLONCOLON)) {
                    wasmicc_cx_sym *qsym = NULL;
                    const wasmicc_cx_type *qet = NULL;
                    int64_t qev = 0;
                    int qiev = 0;
                    size_t qend = 0u;
                    int qgt = 0;
                    const wasmicc_cx_type *bt = NULL;
                    size_t b_start = p->pos;
                    if (cx_resolve_qualified_mut(p, p->pos, &qend, &qgt, &qsym, &qet, &qev, &qiev) &&
                        qsym != NULL && qsym->kind == WASMICC_CXSYM_TYPEDEF) {
                        bt = qsym->type;
                        p->pos = qend;
                        p->pending_gt = qgt;
                    } else if (cx_peek(p)->kind == WASMICC_TOK_IDENT) {
                        const cx_tpack_binding *btp = cx_lookup_tpack(p, cx_peek(p)->text);
                        cx_template_def *btd = cx_lookup_template(p, cx_peek(p)->text);
                        if (btp != NULL && cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                            cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_ELLIPSIS) {
                            cx_advance(p);
                            cx_advance(p);
                            if (btp->count > 1u) base_cnt = (int)btp->count;
                            else if (btp->count == 1u) {
                                bt = btp->elems[0].type;
                                if (bt != NULL && bt->unqual_self != NULL) bt = bt->unqual_self;
                                if (base_cnt == 0) { base_cnt = 1; base_ty = bt; }
                            }
                            continue;
                        }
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
                    if (cx_match_punct(p, WASMICC_CPPPUNCT_ELLIPSIS) && p->pack_elem_cursor < 0) {
                        size_t b_end = p->pos - 1u;
                        size_t n = 0u, ei;
                        int saved_cur = p->pack_elem_cursor;
                        if (cx_find_pack_len_in_range(p, b_start, b_end, &n)) {
                            for (ei = 0u; ei < n; ++ei) {
                                const wasmicc_cx_type *ebt;
                                p->pos = b_start;
                                p->pack_elem_cursor = (int)ei;
                                ebt = cx_parse_typename(p);
                                if (ebt != NULL && ebt->unqual_self != NULL) ebt = ebt->unqual_self;
                                if (base_cnt == 0) { base_cnt = 1; base_ty = ebt; }
                                else base_cnt++;
                            }
                            p->pack_elem_cursor = saved_cur;
                            p->pos = b_end + 1u;
                            continue;
                        }
                        p->pack_elem_cursor = saved_cur;
                        p->pos = b_end + 1u;
                    }
                    if (bt != NULL && bt->unqual_self != NULL) bt = bt->unqual_self;
                    if (base_cnt == 0) {
                        base_cnt = 1;
                        base_ty = bt;
                        if (base_ty != NULL && base_ty->cls != NULL && base_ty->cls->is_final) {
                            cx_error_always(p, sp, "cannot derive from 'final' base class", NULL);
                        }
                    }
                } else {
                    cx_advance(p);
                }
            }
            if (base_cnt > 1) {
                cx_error_always(p, sp, "multiple inheritance is not supported", NULL);
            }
        }
    }

    if (ty == NULL && tag != NULL) {
        ty = cx_lookup_tag(p, tag);
    }
    if (ty == NULL) {
        ty = wasmicc_cx_type_record(p->arena, tag, is_union);
        if (tag != NULL) cx_insert_tag(p, tag, ty, sp);
    }
    if (ty->cls == NULL) {
        wasmicc_cx_class_info *ci = (wasmicc_cx_class_info *)wasmicc_arena_calloc(
            p->arena, 1u, sizeof(wasmicc_cx_class_info));
        const char *outer[16];
        size_t ocnt = 0u, k;
        ci->is_class = is_class;
        if (p->cur_class != NULL && p->cur_class->cls != NULL) {
            for (k = 0u; k < p->cur_class->cls->ns_count && ocnt < 15u; ++k) {
                outer[ocnt++] = p->cur_class->cls->ns_parts[k];
            }
        } else {
            cx_collect_ns_parts(p->cur_ns, outer, &ocnt);
        }
        if (p->cur_func_name != NULL && p->cur_class == NULL && ocnt < 15u) {
            outer[ocnt++] = cx_fmt_temp_name(p, p->cur_func_name, p->temp_counter++);
        }
        ci->ns_count = ocnt + 1u;
        ci->ns_parts = (const char **)wasmicc_arena_alloc(p->arena, ci->ns_count * sizeof(const char *));
        for (k = 0u; k < ocnt; ++k) ci->ns_parts[k] = outer[k];
        ci->ns_parts[ocnt] = ty->mangled_tag != NULL ? ty->mangled_tag : (tag != NULL ? tag : "_anon");
        ty->cls = ci;
        if (ocnt > 0u) {
            ty->ns_parts = ci->ns_parts;
            ty->ns_count = ocnt;
        }
    }
    if (cls_final) ty->cls->is_final = 1;
    if (base_ty != NULL) {
        ty->cls->base_class = base_ty;
        ty->cls->base_access = base_acc;
    }

    if (cx_match_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        wasmicc_c_field *c_fields = NULL;
        const wasmicc_cx_type **f_cx = NULL;
        size_t fcnt = 0u, fcap = 0u;
        wasmicc_cx_access access = is_class ? WASMICC_CXACC_PRIVATE : WASMICC_CXACC_PUBLIC;
        const wasmicc_cx_type *saved_cls = p->cur_class;
        size_t i;

        p->cur_class = ty;
        cx_push_scope(p);
        p->scope->class_scope = ty;
        if (short_tag != NULL && ty->tmpl_def != NULL) {
            cx_insert_sym(p, short_tag, ty, WASMICC_CXSYM_TYPEDEF, sp);
        }

        while (!cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_RBRACE)) {
            size_t loop_start = p->pos;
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
                if (cx_match_kw(p, WASMICC_CPPKW_CLASS) || cx_match_kw(p, WASMICC_CPPKW_STRUCT)) {
                    int f_is_cls = (cx_peek_n(p, -1)->subkind == WASMICC_CPPKW_CLASS);
                    cx_scope *saved_sc = p->scope;
                    const wasmicc_cx_type *ft;
                    while (p->scope->class_scope != NULL && p->scope->parent != NULL) {
                        p->scope = p->scope->parent;
                    }
                    ft = parse_record_spec(p, 0, f_is_cls);
                    p->scope = saved_sc;
                    if (ft != NULL && ty->cls != NULL) {
                        size_t nc = ty->cls->friend_class_count + 1u;
                        const wasmicc_cx_type **nf = (const wasmicc_cx_type **)wasmicc_arena_alloc(
                            p->arena, nc * sizeof(const wasmicc_cx_type *));
                        if (ty->cls->friend_class_count > 0u) {
                            memcpy(nf, ty->cls->friend_classes, ty->cls->friend_class_count * sizeof(const wasmicc_cx_type *));
                        }
                        nf[ty->cls->friend_class_count++] = ft;
                        ty->cls->friend_classes = nf;
                    }
                    cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                } else {
                    cx_decl_specs fds;
                    cx_declarator fdecl;
                    cx_parse_decl_specs(p, &fds);
                    cx_parse_declarator(p, fds.type, 0, &fdecl);
                    if (fdecl.name != NULL && ty->cls != NULL) {
                        size_t nc = ty->cls->friend_func_count + 1u;
                        const char **nf = (const char **)wasmicc_arena_alloc(p->arena, nc * sizeof(const char *));
                        if (ty->cls->friend_func_count > 0u) {
                            memcpy(nf, ty->cls->friend_funcs, ty->cls->friend_func_count * sizeof(const char *));
                        }
                        nf[ty->cls->friend_func_count++] = fdecl.name;
                        ty->cls->friend_funcs = nf;
                    }
                    if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                        size_t bs = 0u, be = 0u;
                        cx_skip_braced_range(p, &bs, &be);
                    } else {
                        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                    }
                }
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
                } else if (cx_peek(p)->kind == WASMICC_TOK_IDENT && cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                           cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_COLONCOLON &&
                           cx_peek_n(p, 2u)->kind == WASMICC_TOK_IDENT) {
                    const char *bname = cx_advance(p)->text;
                    const char *mname;
                    const wasmicc_cx_type *bty = cx_lookup_tag(p, bname);
                    cx_advance(p); /* '::' */
                    mname = cx_advance(p)->text;
                    cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                    if (bty != NULL && bty->cls != NULL && cx_is_derived(ty, bty)) {
                        size_t k;
                        for (k = 0u; k < bty->cls->member_count; ++k) {
                            const wasmicc_cx_member *bm = &bty->cls->members[k];
                            if (bm->name != NULL && strcmp(bm->name, mname) == 0 &&
                                bm->kind != WASMICC_CXMEM_CTOR && bm->kind != WASMICC_CXMEM_DTOR) {
                                wasmicc_cx_member *cm = cx_add_class_member(p, ty->cls);
                                if (cm != NULL) {
                                    *cm = *bm;
                                    cm->access = access;
                                    cm->body_start = 0u;
                                    cm->body_end = 0u;
                                    if (cm->owner_class == NULL) cm->owner_class = bty;
                                }
                            }
                        }
                    }
                } else {
                    cx_sync_stmt(p);
                }
                continue;
            }

            /* Destructor: ~Tag() */
            if (cx_at_punct(p, WASMICC_CPPPUNCT_TILDE) ||
                (cx_at_kw(p, WASMICC_CPPKW_VIRTUAL) && cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                 cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_TILDE)) {
                wasmicc_span dsp = cx_peek(p)->span;
                wasmicc_cx_type *this_pt;
                const wasmicc_cx_type *c_fty, *u_fty;
                wasmicc_cx_sym *dsym;
                wasmicc_cx_member *cm;
                int dtor_virt = cx_match_kw(p, WASMICC_CPPKW_VIRTUAL);
                int dtor_ov = 0, dtor_fin = 0;
                cx_advance(p); /* '~' */
                if (cx_peek(p)->kind == WASMICC_TOK_IDENT) cx_advance(p);
                cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
                if (cx_at_kw(p, WASMICC_CPPKW_VOID)) cx_advance(p);
                cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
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

            /* Conversion operator: [explicit] operator Type() [const] [&|&&] */
            if (cx_at_kw(p, WASMICC_CPPKW_OPERATOR) ||
                (cx_at_kw(p, WASMICC_CPPKW_EXPLICIT) && cx_peek_n(p, 1u)->kind == WASMICC_TOK_KEYWORD &&
                 cx_peek_n(p, 1u)->subkind == WASMICC_CPPKW_OPERATOR)) {
                int saw_exp = cx_match_kw(p, WASMICC_CPPKW_EXPLICIT);
                wasmicc_span osp = cx_advance(p)->span; /* 'operator' */
                cx_decl_specs cds;
                const wasmicc_cx_type *target_ty;
                int is_const_m = 0, rq = 0;
                const wasmicc_cx_type *rt, *this_pt, *u_fty, *c_fty;
                wasmicc_cx_sym *msym;
                wasmicc_cx_member *cm;
                cx_parse_decl_specs(p, &cds);
                target_ty = cds.type;
                while (cx_at_punct(p, WASMICC_CPPPUNCT_STAR) || cx_at_punct(p, WASMICC_CPPPUNCT_AMP) ||
                       cx_at_punct(p, WASMICC_CPPPUNCT_ANDAND)) {
                    if (cx_match_punct(p, WASMICC_CPPPUNCT_AMP)) {
                        target_ty = wasmicc_cx_type_lref(p->arena, target_ty);
                    } else if (cx_match_punct(p, WASMICC_CPPPUNCT_ANDAND)) {
                        target_ty = wasmicc_cx_type_rref(p->arena, target_ty);
                    } else {
                        int pc = 0, pv = 0;
                        cx_advance(p);
                        while (cx_at_kw(p, WASMICC_CPPKW_CONST) || cx_at_kw(p, WASMICC_CPPKW_VOLATILE)) {
                            if (cx_match_kw(p, WASMICC_CPPKW_CONST)) pc = 1;
                            if (cx_match_kw(p, WASMICC_CPPKW_VOLATILE)) pv = 1;
                        }
                        target_ty = wasmicc_cx_type_ptr(p->arena, target_ty);
                        if (pc || pv) target_ty = wasmicc_cx_type_qual(p->arena, target_ty, pc, pv);
                    }
                }
                cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
                if (cx_at_kw(p, WASMICC_CPPKW_VOID)) cx_advance(p);
                cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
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
                cm->is_conversion = 1;
                if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                    cx_skip_braced_range(p, &cm->body_start, &cm->body_end);
                } else {
                    cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                }
                continue;
            }

            /* Constructor: [constexpr] [explicit] Tag(params...) */
            {
                size_t ctor_off = 0u;
                int saw_exp = 0, saw_ce = 0;
                int is_ctor = 0;
                while (ctor_off < 2u) {
                    const wasmicc_tok *ptk = cx_peek_n(p, ctor_off);
                    if (ptk->kind == WASMICC_TOK_KEYWORD && ptk->subkind == WASMICC_CPPKW_EXPLICIT && !saw_exp) {
                        saw_exp = 1; ctor_off++;
                    } else if (ptk->kind == WASMICC_TOK_KEYWORD && ptk->subkind == WASMICC_CPPKW_CONSTEXPR && !saw_ce) {
                        saw_ce = 1; ctor_off++;
                    } else {
                        break;
                    }
                }
                is_ctor = (short_tag != NULL &&
                           cx_peek_n(p, ctor_off)->kind == WASMICC_TOK_IDENT &&
                           strcmp(cx_peek_n(p, ctor_off)->text, short_tag) == 0 &&
                           cx_peek_n(p, ctor_off + 1u)->kind == WASMICC_TOK_PUNCT &&
                           cx_peek_n(p, ctor_off + 1u)->subkind == WASMICC_CPPPUNCT_LPAREN);
                if (is_ctor) {
                    wasmicc_span csp = cx_peek(p)->span;
                    cx_declarator cdecl;
                    const wasmicc_cx_type *this_pt = wasmicc_cx_type_ptr(p->arena, ty);
                    const wasmicc_cx_type **c_ptys;
                    const wasmicc_cx_type *u_fty, *c_fty;
                    wasmicc_cx_sym *csym;
                    wasmicc_cx_member *cm;
                    size_t k;
                    for (k = 0u; k < ctor_off; ++k) cx_advance(p);
                    cx_parse_declarator(p, wasmicc_cx_type_prim(WASMICC_CX_VOID), 0, &cdecl);
                    u_fty = cdecl.type;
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
                    csym->default_args = cdecl.default_args;
                    csym->default_arg_count = cdecl.param_count;
                    ty->cls->has_user_ctor = 1;
                    cm = cx_add_class_member(p, ty->cls);
                    cm->kind = WASMICC_CXMEM_CTOR;
                    cm->access = access;
                    cm->name = short_tag;
                    cm->type = u_fty;
                    cm->sym = csym;
                    cm->is_explicit = saw_exp;
                    cm->param_names = cdecl.param_names;
                    cm->param_count = cdecl.param_count;
                    if (u_fty->param_count == 0u && ty->cls->def_ctor_sym == NULL) {
                        ty->cls->def_ctor_sym = csym;
                    }
                    if (cx_match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
                        if (cx_match_kw(p, WASMICC_CPPKW_DEFAULT)) cm->is_defaulted = 1;
                        else if (cx_match_kw(p, WASMICC_CPPKW_DELETE)) { cm->is_deleted = 1; csym->is_deleted = 1; }
                        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                    } else {
                        if (cx_match_punct(p, WASMICC_CPPPUNCT_COLON)) {
                            cm->init_start = p->pos;
                            while (!cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                                if (cx_peek(p)->kind == WASMICC_TOK_IDENT) cx_advance(p);
                                if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
                                    skip_balanced_any_parens(p, WASMICC_CPPPUNCT_LPAREN, WASMICC_CPPPUNCT_RPAREN);
                                } else if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                                    skip_balanced_any_parens(p, WASMICC_CPPPUNCT_LBRACE, WASMICC_CPPPUNCT_RBRACE);
                                } else if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) {
                                    cx_advance(p);
                                }
                                if (cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) continue;
                            }
                            cm->init_end = p->pos;
                        }
                        if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                            cx_skip_braced_range(p, &cm->body_start, &cm->body_end);
                        } else {
                            cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                        }
                    }
                    if (u_fty->param_count == 1u ||
                        (u_fty->param_count > 1u && cdecl.default_args != NULL && cdecl.default_args[1] != NULL)) {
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
                cx_parse_decl_specs(p, &fds);
                if (cx_match_punct(p, WASMICC_CPPPUNCT_SEMI)) {
                    /* Nested struct/union/enum or anonymous struct/union field */
                    if (fds.type != NULL && (fds.type->kind == WASMICC_CX_STRUCT || fds.type->kind == WASMICC_CX_UNION)) {
                        if (fds.type->tag != NULL) {
                            wasmicc_cx_member *cm = cx_add_class_member(p, ty->cls);
                            if (cm != NULL) {
                                cm->kind = WASMICC_CXMEM_TYPEDEF;
                                cm->access = access;
                                cm->name = fds.type->tag;
                                cm->type = fds.type;
                                cm->sym = cx_lookup_sym_in(p->scope, fds.type->tag);
                            }
                        } else {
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
                        }
                    }
                    continue;
                }
                for (;;) {
                    cx_declarator mdecl;
                    cx_parse_declarator(p, fds.type, 0, &mdecl);
                    if (fds.is_typedef) {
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
                        int rq = 0, is_ov = 0, is_fin = 0;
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
                        msym->is_virtual = fds.is_virtual;
                        msym->vslot = -1;
                        msym->default_args = mdecl.default_args;
                        msym->default_arg_count = mdecl.param_count;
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
                        wasmicc_cx_expr *sinit = NULL;
                        const wasmicc_cx_type *sty = mdecl.type;
                        wasmicc_cx_sym *ssym = (wasmicc_cx_sym *)wasmicc_arena_calloc(
                            p->arena, 1u, sizeof(wasmicc_cx_sym));
                        wasmicc_cx_member *cm;
                        if (cx_match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
                            sinit = cx_parse_initializer(p, &sty);
                        }
                        ssym->name = mdecl.name;
                        ssym->mangled_name = wasmicc_cx_mangle_var(
                            p->arena, ty->cls->ns_parts, ty->cls->ns_count, mdecl.name);
                        ssym->type = sty;
                        ssym->kind = WASMICC_CXSYM_GLOBAL;
                        ssym->span = mdecl.span;
                        ssym->is_inline = fds.is_inline || fds.is_constexpr || ssym->has_const_int;
                        ssym->is_constexpr = fds.is_constexpr;
                        if (sty != NULL && sty->is_const && sinit != NULL && cx_eval_int(sinit, &ssym->const_int_val)) {
                            ssym->has_const_int = 1;
                            ssym->is_inline = 1;
                        }
                        if ((fds.is_inline || fds.is_constexpr || ssym->has_const_int) &&
                            p->cur_tu != NULL && p->cur_tu_cap != NULL) {
                            wasmicc_cx_decl *d = (wasmicc_cx_decl *)wasmicc_arena_calloc(
                                p->arena, 1u, sizeof(wasmicc_cx_decl));
                            d->kind = WASMICC_CXDECL_GLOBAL_VAR;
                            d->sym = ssym;
                            d->span = mdecl.span;
                            if (ssym->has_const_int) {
                                wasmicc_cx_expr *ci = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, mdecl.span);
                                ci->as.int_lit.val = ssym->const_int_val;
                                ci->type = sty;
                                d->init = ci;
                            } else {
                                d->init = sinit;
                            }
                            cx_append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
                        }
                        cm = cx_add_class_member(p, ty->cls);
                        cm->kind = WASMICC_CXMEM_STATIC_VAR;
                        cm->access = access;
                        cm->name = mdecl.name;
                        cm->type = sty;
                        cm->sym = ssym;
                        cm->is_static = 1;
                        cm->default_init = sinit;
                    } else {
                        int is_bf = 0;
                        uint8_t bw = 0u;
                        wasmicc_cx_expr *dinit = NULL;
                        wasmicc_cx_member *cm;
                        if (cx_match_punct(p, WASMICC_CPPPUNCT_COLON)) {
                            int64_t bval = 0;
                            wasmicc_cx_expr *be = cx_parse_cond(p);
                            (void)cx_eval_int(be, &bval);
                            is_bf = 1;
                            bw = (uint8_t)bval;
                        } else if (cx_match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
                            dinit = cx_parse_assign(p);
                        } else if (cx_match_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                            wasmicc_span bsp = cx_peek_n(p, -1)->span;
                            wasmicc_cx_expr **elems = NULL;
                            size_t ecnt = 0u, ecap = 0u;
                            while (!cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_RBRACE)) {
                                wasmicc_cx_expr *el = cx_parse_assign(p);
                                if (ecnt == ecap) {
                                    size_t nc = ecap == 0u ? 4u : ecap * 2u;
                                    wasmicc_cx_expr **ne = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_expr *));
                                    if (ecnt > 0u) memcpy(ne, elems, ecnt * sizeof(wasmicc_cx_expr *));
                                    elems = ne; ecap = nc;
                                }
                                elems[ecnt++] = el;
                                if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
                            }
                            cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACE, "expected '}'", "insert '}'");
                            dinit = cx_alloc_expr(p, WASMICC_CXEXPR_BRACED_INIT, bsp);
                            dinit->as.braced_init.elems = elems;
                            dinit->as.braced_init.elem_count = ecnt;
                        }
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
                        c_fields[fcnt].explicit_align = fds.explicit_align;
                        c_fields[fcnt].is_bitfield = is_bf;
                        c_fields[fcnt].bit_width = bw;
                        f_cx[fcnt] = mdecl.type;
                        fcnt++;
                        cm = cx_add_class_member(p, ty->cls);
                        cm->kind = WASMICC_CXMEM_FIELD;
                        cm->access = access;
                        cm->name = mdecl.name;
                        cm->type = mdecl.type;
                        cm->default_init = dinit;
                    }
                    if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
                }
                cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after class member", "insert ';'");
            }
next_class_member:
            if (p->panic) cx_sync_stmt(p);
            if (p->pos == loop_start && !cx_at_eof(p)) cx_advance(p);
        }
        cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACE, "expected '}'", "insert '}'");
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
            wasmicc_cx_type_layout_record(p->arena, ty, all_fields, all_cx, tot_cnt);
            if (base_ty != NULL && ty->c_type != NULL) {
                const wasmicc_c_field *bf = wasmicc_c_type_find_field(ty->c_type, "__base");
                if (bf != NULL) ty->cls->base_offset = bf->offset;
            }
            cx_ensure_implicit_dtor(p, ty, sp);
            cx_build_class_vtable(p, ty, any_virt, sp);
            cx_ensure_implicit_ctor(p, ty, sp);
            cx_ensure_implicit_special_members(p, ty, sp);
            cx_populate_implicit_dtor_body(p, ty, sp);
            for (i = 0u; i < ty->cls->member_count; ++i) {
                if (ty->cls->members[i].body_end > ty->cls->members[i].body_start) {
                    parse_method_body(p, ty, &ty->cls->members[i]);
                }
            }
        }
        cx_pop_scope(p);
        p->cur_class = saved_cls;
    }
    return ty;
}

static const wasmicc_cx_type *parse_record_spec(cx_parser *p, int is_union, int is_class)
{
    return cx_parse_record_spec_into(p, is_union, is_class, NULL);
}

static const wasmicc_cx_type *parse_enum_spec(cx_parser *p)
{
    wasmicc_span sp = cx_peek(p)->span;
    int is_scoped = 0;
    const char *tag = NULL;
    wasmicc_cx_type *ty = NULL;
    const wasmicc_cx_type *underlying = wasmicc_cx_type_prim(WASMICC_CX_INT);

    if (cx_match_kw(p, WASMICC_CPPKW_CLASS) || cx_match_kw(p, WASMICC_CPPKW_STRUCT)) {
        is_scoped = 1;
    }
    if (cx_peek(p)->kind == WASMICC_TOK_IDENT) {
        tag = cx_advance(p)->text;
    }
    if (cx_match_punct(p, WASMICC_CPPPUNCT_COLON)) {
        underlying = cx_parse_typename(p);
    }
    if (tag != NULL) {
        ty = cx_lookup_tag(p, tag);
    }
    if (ty == NULL || ty->kind != WASMICC_CX_ENUM) {
        const char *ns_p[16];
        size_t ns_c = 0u;
        cx_collect_ns_parts(p->cur_ns, ns_p, &ns_c);
        ty = wasmicc_cx_type_enum(p->arena, tag, underlying, is_scoped);
        if (ns_c > 0u) {
            const char **cp = (const char **)wasmicc_arena_alloc(p->arena, ns_c * sizeof(const char *));
            memcpy(cp, ns_p, ns_c * sizeof(const char *));
            ty->ns_parts = cp;
            ty->ns_count = ns_c;
        }
        if (tag != NULL) cx_insert_tag(p, tag, ty, sp);
    }
    if (cx_match_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        int64_t next_val = 0;
        const char **enames = NULL;
        int64_t *evals = NULL;
        size_t ecnt = 0u, ecap = 0u;
        if (is_scoped) cx_push_scope(p);
        while (!cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_RBRACE)) {
            const wasmicc_tok *et;
            wasmicc_cx_sym *esym;
            if (cx_peek(p)->kind != WASMICC_TOK_IDENT) {
                cx_error_at(p, cx_peek(p)->span, "expected enumerator name", NULL);
                break;
            }
            et = cx_advance(p);
            if (cx_match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
                wasmicc_cx_expr *ve = cx_parse_cond(p);
                if (!cx_eval_int(ve, &next_val)) {
                    cx_error_always(p, ve->span, "enumerator value is not an integer constant", NULL);
                }
            }
            esym = cx_insert_sym(p, et->text, ty, WASMICC_CXSYM_ENUM_CONST, et->span);
            if (esym != NULL) {
                esym->enum_val = next_val;
                esym->has_const_int = 1;
                esym->const_int_val = next_val;
            }
            if (ecnt == ecap) {
                size_t nc = ecap == 0u ? 8u : ecap * 2u;
                const char **nn = (const char **)wasmicc_arena_alloc(p->arena, nc * sizeof(const char *));
                int64_t *nv = (int64_t *)wasmicc_arena_alloc(p->arena, nc * sizeof(int64_t));
                if (ecnt > 0u) {
                    memcpy(nn, enames, ecnt * sizeof(const char *));
                    memcpy(nv, evals, ecnt * sizeof(int64_t));
                }
                enames = nn; evals = nv; ecap = nc;
            }
            enames[ecnt] = et->text;
            evals[ecnt] = next_val;
            ecnt++;
            next_val++;
            if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
        }
        if (is_scoped) cx_pop_scope(p);
        ty->enum_names = enames;
        ty->enum_vals = evals;
        ty->enum_count = ecnt;
        cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACE, "expected '}' after enum", "insert '}'");
    }
    return ty;
}

void cx_parse_decl_specs(cx_parser *p, cx_decl_specs *ds)
{
    int is_const = 0, is_vol = 0;
    int saw_void = 0, saw_bool = 0, saw_char = 0, saw_short = 0, saw_int = 0;
    int long_cnt = 0, saw_signed = 0, saw_unsigned = 0, saw_float = 0, saw_double = 0;
    const wasmicc_cx_type *base = NULL;

    memset(ds, 0, sizeof(*ds));
    for (;;) {
        skip_attributes(p);
        if (cx_at_kw(p, WASMICC_CPPKW_STATIC)) { ds->is_static = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_EXTERN)) { ds->is_extern = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_INLINE)) { ds->is_inline = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_TYPEDEF)) { ds->is_typedef = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_CONSTEXPR)) { ds->is_constexpr = 1; is_const = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_EXPLICIT)) { ds->is_explicit = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_VIRTUAL)) { ds->is_virtual = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_MUTABLE)) { cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_AUTO)) {
            if (p->auto_param_types != NULL && p->auto_param_cursor < p->auto_param_count) {
                base = p->auto_param_types[p->auto_param_cursor++];
            } else {
                ds->is_auto = 1;
            }
            cx_advance(p);
        }
        else if (cx_at_kw(p, WASMICC_CPPKW_CONST)) { is_const = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_VOLATILE)) { is_vol = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_VOID)) { saw_void = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_BOOL)) { saw_bool = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_CHAR)) { saw_char = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_WCHAR_T)) { saw_int = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_CHAR16_T)) { saw_short = 1; saw_unsigned = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_CHAR32_T)) { saw_int = 1; saw_unsigned = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_SHORT)) { saw_short = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_INT)) { saw_int = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_LONG)) { long_cnt++; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_SIGNED)) { saw_signed = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_UNSIGNED)) { saw_unsigned = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_FLOAT)) { saw_float = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_DOUBLE)) { saw_double = 1; cx_advance(p); }
        else if (cx_at_kw(p, WASMICC_CPPKW_ALIGNAS) || tok_is_ident_str(cx_peek(p), "_Alignas")) {
            cx_advance(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '(' after alignas", "insert '('");
            if (cx_is_type_start(p)) {
                const wasmicc_cx_type *at = cx_parse_typename(p);
                if (at != NULL && at->c_type != NULL) ds->explicit_align = at->c_type->align;
            } else {
                int64_t av = 0;
                wasmicc_cx_expr *ae = cx_parse_cond(p);
                if (cx_eval_int(ae, &av) && av > 0) ds->explicit_align = (uint32_t)av;
            }
            cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
        } else if (cx_match_kw(p, WASMICC_CPPKW_STRUCT) || cx_match_kw(p, WASMICC_CPPKW_CLASS)) {
            int is_cls = (cx_peek_n(p, -1)->subkind == WASMICC_CPPKW_CLASS);
            base = parse_record_spec(p, 0, is_cls);
        } else if (cx_match_kw(p, WASMICC_CPPKW_UNION)) {
            base = parse_record_spec(p, 1, 0);
        } else if (cx_match_kw(p, WASMICC_CPPKW_ENUM)) {
            base = parse_enum_spec(p);
        } else if (cx_match_kw(p, WASMICC_CPPKW_TYPENAME)) {
            continue;
        } else if (cx_match_kw(p, WASMICC_CPPKW_DECLTYPE)) {
            cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '(' after 'decltype'", "insert '('");
            if (cx_match_kw(p, WASMICC_CPPKW_AUTO)) {
                ds->is_auto = 1;
                ds->is_decltype_auto = 1;
            } else {
                int is_paren = cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN);
                wasmicc_cx_expr *de;
                size_t mark_ft = p->full_temp_count;
                int saved_ita = p->in_tmpl_args;
                p->in_unevaluated++;
                p->in_tmpl_args = 0;
                de = parse_expr(p);
                p->in_tmpl_args = saved_ita;
                p->in_unevaluated--;
                p->full_temp_count = mark_ft;
                if (de != NULL && de->type != NULL) {
                    if (de->is_xvalue) {
                        base = wasmicc_cx_type_rref(p->arena, de->type);
                    } else if ((is_paren || (de->kind != WASMICC_CXEXPR_IDENT && de->kind != WASMICC_CXEXPR_MEMBER)) &&
                               cx_is_lvalue_expr(de)) {
                        base = wasmicc_cx_type_lref(p->arena, de->type);
                    } else {
                        base = de->type;
                    }
                } else {
                    base = wasmicc_cx_type_prim(WASMICC_CX_INT);
                }
            }
            cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')' closing 'decltype'", "insert ')'");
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
        } else if (base == NULL && !saw_void && !saw_bool && !saw_char && !saw_short &&
                   !saw_int && long_cnt == 0 && !saw_signed && !saw_unsigned &&
                   !saw_float && !saw_double &&
                   (cx_peek(p)->kind == WASMICC_TOK_IDENT ||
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
                    base = wasmicc_cx_type_prim(WASMICC_CX_INT);
                } else if (cx_peek(p)->kind == WASMICC_TOK_IDENT) {
                    cx_template_def *td = cx_lookup_template(p, cx_peek(p)->text);
                    wasmicc_cx_sym *lsym = cx_lookup_sym(p, cx_peek(p)->text);
                    if (td != NULL && (td->kind == CXTMPL_CLASS || td->kind == CXTMPL_ALIAS) &&
                        cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                        cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LT) {
                        wasmicc_span tsp = cx_advance(p)->span;
                        base = cx_parse_and_instantiate_tmpl_type(p, td, tsp);
                    } else if (lsym != NULL && lsym->kind == WASMICC_CXSYM_TYPEDEF) {
                        base = lsym->type;
                        cx_advance(p);
                    } else if (td != NULL && td->kind == CXTMPL_CLASS &&
                               !(cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                                 cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LT)) {
                        cx_advance(p);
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
        else if (saw_double) base = wasmicc_cx_type_prim(WASMICC_CX_DOUBLE);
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
            base = wasmicc_cx_type_prim(WASMICC_CX_INT);
        }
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
    }
    return "operator";
}

static void parse_decl_inner_v2(
    cx_parser *p, int allow_abstract, cx_decl_wrap *wraps, size_t *wcnt,
    const char **out_name, wasmicc_span *out_span)
{
    cx_decl_wrap ptrs[16];
    size_t pcnt = 0u, k;

    while (cx_at_punct(p, WASMICC_CPPPUNCT_STAR) || cx_at_punct(p, WASMICC_CPPPUNCT_AMP) ||
           cx_at_punct(p, WASMICC_CPPPUNCT_ANDAND) ||
           (cx_peek(p)->kind == WASMICC_TOK_IDENT &&
            cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
            cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_COLONCOLON &&
            cx_peek_n(p, 2u)->kind == WASMICC_TOK_PUNCT &&
            cx_peek_n(p, 2u)->subkind == WASMICC_CPPPUNCT_STAR)) {
        if (cx_match_punct(p, WASMICC_CPPPUNCT_AMP)) {
            if (pcnt < 16u) {
                memset(&ptrs[pcnt], 0, sizeof(ptrs[pcnt]));
                ptrs[pcnt].kind = WRAP_LREF;
                pcnt++;
            }
        } else if (cx_match_punct(p, WASMICC_CPPPUNCT_ANDAND)) {
            if (pcnt < 16u) {
                memset(&ptrs[pcnt], 0, sizeof(ptrs[pcnt]));
                ptrs[pcnt].kind = WRAP_RREF;
                pcnt++;
            }
        } else if (cx_peek(p)->kind == WASMICC_TOK_IDENT) {
            const char *cname = cx_advance(p)->text;
            const wasmicc_cx_type *cty = cx_lookup_tag(p, cname);
            int pc = 0, pv = 0;
            if (cty == NULL) {
                wasmicc_cx_sym *cs = cx_lookup_sym(p, cname);
                if (cs != NULL && cs->kind == WASMICC_CXSYM_TYPEDEF) cty = cs->type;
            }
            if (cty != NULL && cty->unqual_self != NULL) cty = cty->unqual_self;
            cx_advance(p); /* '::' */
            cx_advance(p); /* '*' */
            while (cx_at_kw(p, WASMICC_CPPKW_CONST) || cx_at_kw(p, WASMICC_CPPKW_VOLATILE)) {
                if (cx_match_kw(p, WASMICC_CPPKW_CONST)) pc = 1;
                if (cx_match_kw(p, WASMICC_CPPKW_VOLATILE)) pv = 1;
            }
            if (pcnt < 16u) {
                memset(&ptrs[pcnt], 0, sizeof(ptrs[pcnt]));
                ptrs[pcnt].kind = WRAP_MEMPTR;
                ptrs[pcnt].owner_class = cty;
                ptrs[pcnt].is_const = pc;
                ptrs[pcnt].is_volatile = pv;
                pcnt++;
            }
        } else {
            int pc = 0, pv = 0;
            cx_advance(p); /* '*' */
            while (cx_at_kw(p, WASMICC_CPPKW_CONST) || cx_at_kw(p, WASMICC_CPPKW_VOLATILE)) {
                if (cx_match_kw(p, WASMICC_CPPKW_CONST)) pc = 1;
                if (cx_match_kw(p, WASMICC_CPPKW_VOLATILE)) pv = 1;
            }
            if (pcnt < 16u) {
                memset(&ptrs[pcnt], 0, sizeof(ptrs[pcnt]));
                ptrs[pcnt].kind = WRAP_PTR;
                ptrs[pcnt].is_const = pc;
                ptrs[pcnt].is_volatile = pv;
                pcnt++;
            }
        }
    }

    if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN) &&
        (!allow_abstract ||
         (cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
          (cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_STAR ||
           cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_AMP ||
           cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_ANDAND ||
           cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LBRACKET ||
           cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LPAREN)) ||
         (cx_peek_n(p, 1u)->kind == WASMICC_TOK_IDENT &&
          cx_peek_n(p, 2u)->kind == WASMICC_TOK_PUNCT &&
          cx_peek_n(p, 2u)->subkind == WASMICC_CPPPUNCT_COLONCOLON))) {
        cx_advance(p);
        parse_decl_inner_v2(p, allow_abstract, wraps, wcnt, out_name, out_span);
        cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
    } else if (cx_match_kw(p, WASMICC_CPPKW_OPERATOR)) {
        *out_span = cx_peek_n(p, -1)->span;
        *out_name = cx_parse_operator_name(p);
    } else {
        if (cx_match_punct(p, WASMICC_CPPPUNCT_ELLIPSIS)) {}
        if (cx_peek(p)->kind == WASMICC_TOK_IDENT) {
            const wasmicc_tok *t = cx_advance(p);
            *out_name = t->text;
            *out_span = t->span;
        }
    }

    for (;;) {
        if (cx_match_punct(p, WASMICC_CPPPUNCT_LBRACKET)) {
            int64_t len = 0;
            int len_tp = -1;
            int saved_ita = p->in_tmpl_args;
            p->in_tmpl_args = 0;
            if (!cx_at_punct(p, WASMICC_CPPPUNCT_RBRACKET)) {
                wasmicc_cx_expr *le = cx_parse_cond(p);
                if (le->kind == WASMICC_CXEXPR_IDENT && le->as.ident.sym != NULL &&
                    le->as.ident.sym->is_tparam_nontype) {
                    len_tp = le->as.ident.sym->tparam_idx;
                } else if (!cx_eval_int(le, &len) || len < 0) {
                    cx_error_always(p, le->span, "array bound is not a non-negative integer constant", NULL);
                    len = 1;
                }
            }
            p->in_tmpl_args = saved_ita;
            cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACKET, "expected ']'", "insert ']'");
            if (*wcnt < 32u) {
                wraps[*wcnt].kind = WRAP_ARRAY;
                wraps[*wcnt].array_len = (uint32_t)len;
                wraps[*wcnt].array_len_tparam_idx = len_tp;
                (*wcnt)++;
            }
        } else if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN) &&
                   (pcnt > 0u || *wcnt > 0u || *out_name == NULL ||
                    (cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                     (cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_RPAREN ||
                      cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_ELLIPSIS)) ||
                    is_type_start_at(p, 1u))) {
            const wasmicc_cx_type **ptys = NULL;
            const char **pnames = NULL;
            wasmicc_span *pspans = NULL;
            wasmicc_cx_expr **pdargs = NULL;
            size_t param_cnt = 0u, param_cap = 0u;
            int is_var = 0;
            int pk_idx = -1;
            const char *pk_name = NULL;
            const char *ppk_name = NULL;
            size_t ppk_start = 0u, ppk_count = 0u;

            cx_advance(p); /* '(' */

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
                            if (stk->subkind == WASMICC_CPPPUNCT_LPAREN) scan_pd++;
                            else if (stk->subkind == WASMICC_CPPPUNCT_RPAREN && scan_pd > 0) scan_pd--;
                            else if (stk->subkind == WASMICC_CPPPUNCT_LT) scan_ad++;
                            else if (stk->subkind == WASMICC_CPPPUNCT_GT && scan_ad > 0) scan_ad--;
                            else if (scan_pd == 0 && scan_ad == 0 && stk->subkind == WASMICC_CPPPUNCT_ELLIPSIS) {
                                scan_ell = 1;
                                scan_ell_pos = scan_p;
                            }
                        }
                        scan_p++;
                    }
                    scan_end = scan_p;
                    if (scan_ell && p->pack_elem_cursor < 0 &&
                        cx_find_pack_len_in_range(p, p_start, scan_end, &pk_len)) {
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
                            p->pack_elem_cursor = -1;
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
                    pty = cx_parse_declarator(p, pds.type, 1, &pdecl);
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
                        darg = cx_parse_assign(p);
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
                for (wi = 0u; wi < *wcnt; ++wi) {
                    if (wraps[wi].kind == WRAP_MEMPTR) { has_mp = 1; break; }
                }
                if (has_mp) {
                    fn_c = cx_match_kw(p, WASMICC_CPPKW_CONST);
                    if (cx_match_punct(p, WASMICC_CPPPUNCT_ANDAND)) {}
                    else cx_match_punct(p, WASMICC_CPPPUNCT_AMP);
                }
                /* Trailing return type: [const] [&|&&] [noexcept] -> Type */
                {
                    size_t lp = p->pos;
                    int lpg = p->pending_gt;
                    int maybe_tr = 0;
                    if (cx_at_punct(p, WASMICC_CPPPUNCT_ARROW)) {
                        maybe_tr = 1;
                    } else if (!has_mp && (cx_at_kw(p, WASMICC_CPPKW_CONST) || cx_at_punct(p, WASMICC_CPPPUNCT_AMP) ||
                                           cx_at_punct(p, WASMICC_CPPPUNCT_ANDAND))) {
                        while (cx_match_kw(p, WASMICC_CPPKW_CONST) || cx_match_punct(p, WASMICC_CPPPUNCT_AMP) ||
                               cx_match_punct(p, WASMICC_CPPPUNCT_ANDAND) || cx_match_kw(p, WASMICC_CPPKW_NOEXCEPT)) {}
                        if (cx_at_punct(p, WASMICC_CPPPUNCT_ARROW)) maybe_tr = 1;
                        p->pos = lp;
                        p->pending_gt = lpg;
                    }
                    if (maybe_tr) {
                        if (!has_mp) {
                            while (cx_match_kw(p, WASMICC_CPPKW_CONST) || cx_match_punct(p, WASMICC_CPPPUNCT_AMP) ||
                                   cx_match_punct(p, WASMICC_CPPPUNCT_ANDAND)) {
                                if (cx_peek_n(p, -1)->kind == WASMICC_TOK_KEYWORD &&
                                    cx_peek_n(p, -1)->subkind == WASMICC_CPPKW_CONST) fn_c = 1;
                            }
                            if (cx_match_kw(p, WASMICC_CPPKW_NOEXCEPT)) {
                                if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
                                    skip_balanced_any_parens(p, WASMICC_CPPPUNCT_LPAREN, WASMICC_CPPPUNCT_RPAREN);
                                }
                            }
                        }
                        if (cx_match_punct(p, WASMICC_CPPPUNCT_ARROW)) {
                            size_t pi;
                            cx_push_scope(p);
                            for (pi = 0u; pi < param_cnt; ++pi) {
                                if (pnames != NULL && pnames[pi] != NULL) {
                                    cx_insert_sym(p, pnames[pi], ptys[pi], WASMICC_CXSYM_PARAM, pspans[pi]);
                                }
                            }
                            tret = cx_parse_typename(p);
                            cx_pop_scope(p);
                        }
                    }
                }
                if (*wcnt < 32u) {
                    memset(&wraps[*wcnt], 0, sizeof(wraps[*wcnt]));
                    wraps[*wcnt].kind = WRAP_FUNC;
                    wraps[*wcnt].is_const = fn_c;
                    wraps[*wcnt].params = ptys;
                    wraps[*wcnt].param_names = pnames;
                    wraps[*wcnt].param_spans = pspans;
                    wraps[*wcnt].default_args = pdargs;
                    wraps[*wcnt].trailing_ret = tret;
                    wraps[*wcnt].param_count = param_cnt;
                    wraps[*wcnt].is_variadic = is_var;
                    wraps[*wcnt].pack_param_idx = pk_idx;
                    wraps[*wcnt].pack_param_name = pk_name;
                    wraps[*wcnt].ppack_name = ppk_name;
                    wraps[*wcnt].ppack_start = ppk_start;
                    wraps[*wcnt].ppack_count = ppk_count;
                    (*wcnt)++;
                }
            }
        } else {
            break;
        }
    }

    for (k = pcnt; k > 0u; --k) {
        if (*wcnt < 32u) {
            wraps[*wcnt] = ptrs[k - 1u];
            (*wcnt)++;
        }
    }
}

const wasmicc_cx_type *cx_parse_declarator(
    cx_parser *p, const wasmicc_cx_type *base, int allow_abstract, cx_declarator *out)
{
    cx_decl_wrap wraps[32];
    size_t wcnt = 0u, i;
    const char *name = NULL;
    wasmicc_span sp = cx_peek(p)->span;
    const wasmicc_cx_type *ty = base;

    memset(out, 0, sizeof(*out));
    out->pack_param_idx = -1;
    parse_decl_inner_v2(p, allow_abstract, wraps, &wcnt, &name, &sp);
    for (i = wcnt; i > 0u; --i) {
        const cx_decl_wrap *w = &wraps[i - 1u];
        if (w->kind == WRAP_PTR) {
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
            ty = wasmicc_cx_type_lref(p->arena, ty);
        } else if (w->kind == WRAP_RREF) {
            ty = wasmicc_cx_type_rref(p->arena, ty);
        } else if (w->kind == WRAP_ARRAY) {
            ty = (w->array_len_tparam_idx >= 0)
                ? wasmicc_cx_type_array_tparam(p->arena, ty, w->array_len_tparam_idx)
                : wasmicc_cx_type_array(p->arena, ty, w->array_len);
        } else {
            const wasmicc_cx_type *ret_use = (w->trailing_ret != NULL) ? w->trailing_ret : ty;
            if (w->trailing_ret != NULL) out->has_trailing_ret = 1;
            ty = wasmicc_cx_type_func(p->arena, ret_use, w->params, w->param_count, w->is_variadic);
            if (w->is_const) {
                ty = wasmicc_cx_type_qual(p->arena, ty, 1, 0);
            }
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

const wasmicc_cx_type *cx_parse_typename(cx_parser *p)
{
    cx_decl_specs ds;
    cx_declarator decl;
    cx_parse_decl_specs(p, &ds);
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

static void append_agg_init_item(
    cx_parser *p, wasmicc_cx_init_item **items, size_t *icnt, size_t *icap,
    uint32_t offset, const wasmicc_c_field *fld, const wasmicc_cx_type *tty, wasmicc_cx_expr *val)
{
    if (*icnt == *icap) {
        size_t nc = *icap == 0u ? 8u : *icap * 2u;
        wasmicc_cx_init_item *ni = (wasmicc_cx_init_item *)wasmicc_arena_alloc(
            p->arena, nc * sizeof(wasmicc_cx_init_item));
        if (*icnt > 0u) memcpy(ni, *items, *icnt * sizeof(wasmicc_cx_init_item));
        *items = ni; *icap = nc;
    }
    (*items)[*icnt].offset = offset;
    (*items)[*icnt].field = fld;
    (*items)[*icnt].target_type = tty;
    (*items)[*icnt].value = val;
    (*icnt)++;
}

void cx_append_agg_init_flat(
    cx_parser *p, const wasmicc_cx_type *ty, wasmicc_cx_expr **args, size_t acnt, size_t *arg_i,
    uint32_t base_off, wasmicc_cx_init_item **items, size_t *icnt, size_t *icap)
{
    size_t k;
    if (ty == NULL || *arg_i >= acnt) return;
    if (ty->kind == WASMICC_CX_ARRAY) {
        uint32_t esz = (ty->elem != NULL && ty->elem->c_type != NULL && ty->elem->c_type->size > 0u)
            ? ty->elem->c_type->size : 1u;
        for (k = 0u; k < (size_t)ty->array_len && *arg_i < acnt; ++k) {
            cx_append_agg_init_flat(
                p, ty->elem, args, acnt, arg_i, base_off + (uint32_t)(k * esz), items, icnt, icap);
        }
        return;
    }
    if ((ty->kind == WASMICC_CX_STRUCT || ty->kind == WASMICC_CX_UNION) && ty->c_type != NULL) {
        const wasmicc_cx_expr *cur = args[*arg_i];
        if (cur->kind == WASMICC_CXEXPR_INIT_LIST ||
            (cur->type != NULL && wasmicc_cx_type_equal_unqual(cur->type, ty))) {
            append_agg_init_item(p, items, icnt, icap, base_off, NULL, ty, cx_decay(p, args[(*arg_i)++]));
            return;
        }
        for (k = 0u; k < ty->c_type->field_count && k < ty->field_count && *arg_i < acnt; ++k) {
            const wasmicc_c_field *fld = &ty->c_type->fields[k];
            const wasmicc_cx_type *ft = ty->field_types[k];
            if (ft != NULL && (ft->kind == WASMICC_CX_ARRAY ||
                               ft->kind == WASMICC_CX_STRUCT || ft->kind == WASMICC_CX_UNION)) {
                cx_append_agg_init_flat(p, ft, args, acnt, arg_i, base_off + fld->offset, items, icnt, icap);
            } else {
                append_agg_init_item(p, items, icnt, icap, base_off + fld->offset, fld, ft,
                                     cx_decay(p, args[(*arg_i)++]));
            }
            if (ty->kind == WASMICC_CX_UNION) break;
        }
        return;
    }
    append_agg_init_item(p, items, icnt, icap, base_off, NULL, ty, cx_decay(p, args[(*arg_i)++]));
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
            if (cx_is_derived(e->type->pointee, ty->pointee)) {
                uint32_t off = cx_compute_base_offset(e->type->pointee, ty->pointee);
                if (off != 0u) return adjust_ptr_null_safe(p, e, ty, (int32_t)off, sp);
            } else if (cx_is_derived(ty->pointee, e->type->pointee)) {
                uint32_t off = cx_compute_base_offset(ty->pointee, e->type->pointee);
                if (off != 0u) return adjust_ptr_null_safe(p, e, ty, -(int32_t)off, sp);
            }
        }
        if (cx_type_is_record(ty) && cx_type_is_record(e->type) &&
            !wasmicc_cx_type_equal_unqual(e->type, ty) &&
            cx_is_derived(e->type, ty)) {
            return cx_step_to_owner_expr(p, e, 0, e->type, ty, sp);
        }
        if (ty->kind == WASMICC_CX_MEMPTR && e->type->kind == WASMICC_CX_MEMPTR &&
            ty->owner_class != NULL && e->type->owner_class != NULL &&
            !wasmicc_cx_type_equal_unqual(ty->owner_class, e->type->owner_class) &&
            cx_is_derived(ty->owner_class, e->type->owner_class) &&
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

static void check_assign_types(
    cx_parser *p, const wasmicc_cx_type *dst, wasmicc_cx_expr *rhs, wasmicc_span sp)
{
    if (dst == NULL || rhs == NULL || rhs->type == NULL) return;
    if (dst->kind == WASMICC_CX_PTR) {
        const wasmicc_cx_type *st = wasmicc_cx_type_decay(p->arena, rhs->type);
        if (!wasmicc_cx_can_convert_ptr(dst, st, rhs->is_null_const)) {
            if (st->kind == WASMICC_CX_PTR && st->pointee != NULL && st->pointee->kind == WASMICC_CX_VOID) {
                cx_error_always(p, sp, "cannot implicitly convert 'void *' to typed pointer in C++",
                             "add an explicit cast");
            }
        }
    }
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

static wasmicc_cx_expr *parse_temp_or_cast(cx_parser *p, const wasmicc_cx_type *ty, wasmicc_span sp)
{
    wasmicc_cpp_punct_id close_p = cx_match_punct(p, WASMICC_CPPPUNCT_LBRACE)
        ? WASMICC_CPPPUNCT_RBRACE : (cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('"), WASMICC_CPPPUNCT_RPAREN);
    if (ty != NULL && (ty->kind == WASMICC_CX_STRUCT || ty->kind == WASMICC_CX_UNION)) {
        wasmicc_cx_expr **args = NULL;
        size_t acnt = 0u, acap = 0u;
        wasmicc_cx_sym *tmp;
        wasmicc_cx_stmt **stmts = NULL;
        size_t cnt = 0u, cap = 0u;
        wasmicc_cx_stmt *vd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
        wasmicc_cx_expr *rid, *se;
        if (ty->cls != NULL && ty->cls->is_abstract) {
            cx_error_always(p, sp, "cannot instantiate abstract class", NULL);
        }
        while (!cx_at_eof(p) && !cx_at_punct(p, close_p)) {
            wasmicc_cx_expr *a = cx_parse_assign(p);
            if (acnt == acap) {
                size_t nc = acap == 0u ? 4u : acap * 2u;
                wasmicc_cx_expr **na = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_expr *));
                if (acnt > 0u) memcpy(na, args, acnt * sizeof(wasmicc_cx_expr *));
                args = na; acap = nc;
            }
            args[acnt++] = a;
            if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
        }
        cx_expect_punct(p, close_p, "expected closing delimiter", NULL);
        tmp = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        tmp->name = cx_fmt_temp_name(p, "_ctmp", p->temp_counter++);
        tmp->mangled_name = tmp->name;
        tmp->type = ty;
        tmp->kind = WASMICC_CXSYM_LOCAL;
        if (wasmicc_cx_type_has_dtor(ty)) {
            wasmicc_cx_sym *asym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
            wasmicc_cx_stmt *sa = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
            wasmicc_cx_expr *ae = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            wasmicc_cx_expr *aid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
            wasmicc_cx_expr *one = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
            asym->name = cx_fmt_temp_name(p, "_tact", p->temp_counter++);
            asym->mangled_name = asym->name;
            asym->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
            asym->kind = WASMICC_CXSYM_LOCAL;
            aid->as.ident.sym = asym;
            aid->type = asym->type;
            one->as.int_lit.val = 1;
            one->type = asym->type;
            ae->as.binary.op = WASMICC_CBIN_ASSIGN;
            ae->as.binary.lhs = aid;
            ae->as.binary.rhs = one;
            ae->type = asym->type;
            sa->as.expr_stmt.expr = ae;
            cx_append_stmt(p, &stmts, &cnt, &cap, sa);
            if (p->full_temp_count == p->full_temp_cap) {
                size_t nc = p->full_temp_cap == 0u ? 8u : p->full_temp_cap * 2u;
                cx_temp_item *nt = (cx_temp_item *)wasmicc_arena_alloc(p->arena, nc * sizeof(cx_temp_item));
                if (p->full_temp_count > 0u) memcpy(nt, p->full_temps, p->full_temp_count * sizeof(cx_temp_item));
                p->full_temps = nt; p->full_temp_cap = nc;
            }
            p->full_temps[p->full_temp_count].sym = tmp;
            p->full_temps[p->full_temp_count].active_sym = asym;
            p->full_temps[p->full_temp_count].ty = ty;
            p->full_temp_count++;
        } else {
            vd->as.var_decl.sym = tmp;
            cx_append_stmt(p, &stmts, &cnt, &cap, vd);
        }
        if (ty->cls != NULL && (ty->cls->has_user_ctor || ty->cls->def_ctor_sym != NULL)) {
            wasmicc_cx_expr *tid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
            wasmicc_cx_stmt *inits;
            tid->as.ident.sym = tmp;
            tid->type = ty;
            inits = cx_emit_object_init_stmts(p, cx_make_addr_of(p, tid, sp), ty, args, acnt, sp);
            if (inits != NULL) cx_append_stmt(p, &stmts, &cnt, &cap, inits);
        } else if (acnt == 1u && args[0]->type != NULL && wasmicc_cx_type_equal_unqual(args[0]->type, ty)) {
            vd->as.var_decl.init = args[0];
        } else {
            wasmicc_cx_expr *il = cx_alloc_expr(p, WASMICC_CXEXPR_INIT_LIST, sp);
            wasmicc_cx_init_item *items = NULL;
            size_t icnt_l = 0u, icap_l = 0u, ai = 0u;
            if (acnt > 0u && ty->c_type != NULL) {
                cx_append_agg_init_flat(p, ty, args, acnt, &ai, 0u, &items, &icnt_l, &icap_l);
                il->as.init_list.item_count = icnt_l;
            }
            il->as.init_list.items = items;
            il->type = ty;
            if (!wasmicc_cx_type_has_dtor(ty)) {
                vd->as.var_decl.init = il;
            } else {
                wasmicc_cx_stmt *asn_s = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
                wasmicc_cx_expr *asn = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
                wasmicc_cx_expr *tid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                tid->as.ident.sym = tmp;
                tid->type = ty;
                asn->as.binary.op = WASMICC_CBIN_ASSIGN;
                asn->as.binary.lhs = tid;
                asn->as.binary.rhs = il;
                asn->type = ty;
                asn_s->as.expr_stmt.expr = asn;
                cx_append_stmt(p, &stmts, &cnt, &cap, asn_s);
            }
        }
        rid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        rid->as.ident.sym = tmp;
        rid->type = ty;
        se = cx_alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
        se->as.stmt_expr.stmts = stmts;
        se->as.stmt_expr.count = cnt;
        se->as.stmt_expr.value = rid;
        se->type = ty;
        return se;
    }
    {
        wasmicc_cx_expr *arg;
        if (cx_match_punct(p, close_p)) {
            arg = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
            arg->as.int_lit.val = 0;
            arg->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
        } else {
            arg = parse_expr(p);
            cx_expect_punct(p, close_p, "expected ')'", "insert ')'");
        }
        return cx_make_cast(p, ty, cx_decay(p, arg), sp);
    }
}

static wasmicc_cx_expr *parse_primary(cx_parser *p)
{
    const wasmicc_tok *t = cx_peek(p);
    if (t->kind == WASMICC_TOK_INT_LIT) {
        cx_advance(p);
        return parse_int_lit(p, t);
    }
    if (t->kind == WASMICC_TOK_FLOAT_LIT) {
        cx_advance(p);
        return parse_float_lit(p, t);
    }
    if (t->kind == WASMICC_TOK_CHAR_LIT) {
        cx_advance(p);
        return parse_char_lit(p, t);
    }
    if (t->kind == WASMICC_TOK_STR_LIT) {
        return parse_str_lit(p);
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
        e->type = wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID));
        return e;
    }
    if (cx_match_kw(p, WASMICC_CPPKW_THIS)) {
        wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
        if (p->cur_this_sym == NULL) {
            cx_error_always(p, t->span, "invalid use of 'this' outside member function", NULL);
            e->type = wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID));
            return e;
        }
        if (p->cur_class != NULL && p->cur_class->cls != NULL) {
            const wasmicc_cx_member *tm = cx_find_class_member(p->cur_class, "__this", WASMICC_CXMEM_FIELD);
            if (tm != NULL) {
                wasmicc_cx_expr *th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                wasmicc_cx_expr *me = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, t->span);
                th->as.ident.sym = p->cur_this_sym; th->type = p->cur_this_sym->type;
                me->as.member.base = th; me->as.member.field_name = tm->name;
                me->as.member.field = wasmicc_c_type_find_field(p->cur_class->c_type, tm->name);
                me->as.member.is_arrow = 1; me->type = tm->type;
                return me;
            }
            tm = cx_find_class_member(p->cur_class, "__self", WASMICC_CXMEM_FIELD);
            if (tm != NULL) {
                wasmicc_cx_expr *th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                wasmicc_cx_expr *me = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, t->span);
                th->as.ident.sym = p->cur_this_sym; th->type = p->cur_this_sym->type;
                me->as.member.base = th; me->as.member.field_name = tm->name;
                me->as.member.field = wasmicc_c_type_find_field(p->cur_class->c_type, tm->name);
                me->as.member.is_arrow = 1; me->type = tm->type;
                return cx_make_addr_of(p, me, t->span);
            }
        }
        e->as.ident.sym = p->cur_this_sym;
        e->type = p->cur_this_sym->type;
        return e;
    }
    if (cx_at_kw(p, WASMICC_CPPKW_THROW)) {
        cx_advance(p);
        cx_error_always(p, t->span, "C++ exceptions are not supported (-fno-exceptions)", NULL);
        return cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
    }
    if (cx_at_kw(p, WASMICC_CPPKW_TYPEID) || cx_at_kw(p, WASMICC_CPPKW_DYNAMIC_CAST)) {
        cx_advance(p);
        cx_error_always(p, t->span, "RTTI is not supported (-fno-rtti)", NULL);
        return cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
    }
    if (cx_match_kw(p, WASMICC_CPPKW_STATIC_CAST) ||
        cx_match_kw(p, WASMICC_CPPKW_CONST_CAST) ||
        cx_match_kw(p, WASMICC_CPPKW_REINTERPRET_CAST)) {
        const wasmicc_cx_type *ty;
        wasmicc_cx_expr *arg;
        cx_expect_punct(p, WASMICC_CPPPUNCT_LT, "expected '<' after cast", "insert '<'");
        ty = cx_parse_typename(p);
        cx_expect_punct(p, WASMICC_CPPPUNCT_GT, "expected '>' after type in cast", "insert '>'");
        cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '(' after '>'", "insert '('");
        arg = parse_expr(p);
        cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
        if (ty != NULL && wasmicc_cx_type_is_ref(ty)) {
            wasmicc_cx_expr *b;
            if (ty->kind == WASMICC_CX_RREF && (cx_is_lvalue_expr(arg) || arg->is_xvalue)) {
                const wasmicc_cx_type *at = arg->type;
                const wasmicc_cx_type *pt = ty->pointee != NULL ? ty->pointee : wasmicc_cx_type_prim(WASMICC_CX_INT);
                wasmicc_cx_expr *addr = (arg->is_xvalue && arg->kind == WASMICC_CXEXPR_UNARY &&
                                         arg->as.unary.op == WASMICC_CUNOP_DEREF)
                    ? arg->as.unary.operand
                    : cx_make_addr_of(p, arg, t->span);
                if (at != NULL && cx_type_is_record(at) && cx_type_is_record(pt) &&
                    !wasmicc_cx_type_equal_unqual(at, pt)) {
                    if (cx_is_derived(at, pt)) {
                        uint32_t off = cx_compute_base_offset(at, pt);
                        addr = cx_adjust_ptr_offset(p, addr, wasmicc_cx_type_ptr(p->arena, pt), (int32_t)off, t->span);
                    } else if (cx_is_derived(pt, at)) {
                        uint32_t off = cx_compute_base_offset(pt, at);
                        addr = cx_adjust_ptr_offset(p, addr, wasmicc_cx_type_ptr(p->arena, pt), -(int32_t)off, t->span);
                    }
                }
                b = cx_make_cast(p, wasmicc_cx_type_ptr(p->arena, pt), addr, t->span);
            } else {
                b = cx_bind_ref_arg(p, ty, arg, t->span);
            }
            wasmicc_cx_expr *d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, t->span);
            d->as.unary.op = WASMICC_CUNOP_DEREF;
            d->as.unary.operand = cx_make_cast(p, wasmicc_cx_type_ptr(p->arena, ty->pointee), b, t->span);
            d->type = ty->pointee;
            if (ty->kind == WASMICC_CX_RREF) d->is_xvalue = 1;
            return d;
        }
        return cx_make_cast(p, ty, cx_decay(p, arg), t->span);
    }
    if (is_simple_type_kw(t)) {
        cx_decl_specs ds;
        wasmicc_cx_expr *arg;
        cx_parse_decl_specs(p, &ds);
        cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '(' after type name", "insert '('");
        if (cx_match_punct(p, WASMICC_CPPPUNCT_RPAREN)) {
            arg = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
            arg->as.int_lit.val = 0;
            arg->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
        } else {
            arg = parse_expr(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
        }
        return cx_make_cast(p, ds.type, cx_decay(p, arg), t->span);
    }
    if (cx_match_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
        int saved_ita = p->in_tmpl_args;
        size_t expr_start = p->pos;
        size_t scan = expr_start, ell_pos = 0u, rparen_pos = 0u;
        int pd = 0, found_fold = 0;
        while (scan < p->count && p->toks[scan].kind != WASMICC_TOK_EOF) {
            const wasmicc_tok *tk = &p->toks[scan];
            if (tk->kind == WASMICC_TOK_PUNCT) {
                if (tk->subkind == WASMICC_CPPPUNCT_LPAREN ||
                    tk->subkind == WASMICC_CPPPUNCT_LBRACKET ||
                    tk->subkind == WASMICC_CPPPUNCT_LBRACE) {
                    pd++;
                } else if (tk->subkind == WASMICC_CPPPUNCT_RPAREN ||
                           tk->subkind == WASMICC_CPPPUNCT_RBRACKET ||
                           tk->subkind == WASMICC_CPPPUNCT_RBRACE) {
                    if (pd == 0 && tk->subkind == WASMICC_CPPPUNCT_RPAREN) {
                        rparen_pos = scan;
                        break;
                    }
                    if (pd > 0) pd--;
                } else if (pd == 0 && tk->subkind == WASMICC_CPPPUNCT_ELLIPSIS) {
                    ell_pos = scan;
                    found_fold = 1;
                }
            }
            scan++;
        }
        if (found_fold && rparen_pos > expr_start) {
            wasmicc_c_binop fop = WASMICC_CBIN_ADD;
            int is_unary_left = (ell_pos == expr_start);
            int is_unary_right = (ell_pos + 1u == rparen_pos);
            size_t op_pos = is_unary_left ? (ell_pos + 1u) : (ell_pos - 1u);
            size_t pat_start = 0u, pat_end = 0u, init_start = 0u, n = 0u;
            int has_init = (!is_unary_left && !is_unary_right);
            int fold_right = is_unary_right;
            p->pos = op_pos;
            p->pending_gt = 0;
            {
                int pr = 0;
                (void)peek_binop(p, &fop, &pr);
            }
            if (is_unary_left) {
                pat_start = ell_pos + 2u; pat_end = rparen_pos; fold_right = 0;
                (void)cx_find_pack_len_in_range(p, pat_start, pat_end, &n);
            } else if (is_unary_right) {
                pat_start = expr_start; pat_end = ell_pos - 1u; fold_right = 1;
                (void)cx_find_pack_len_in_range(p, pat_start, pat_end, &n);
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
                    if (fop == WASMICC_CBIN_LOGAND) {
                        res->as.int_lit.val = 1; res->type = wasmicc_cx_type_prim(WASMICC_CX_BOOL);
                    } else if (fop == WASMICC_CBIN_LOGOR) {
                        res->as.int_lit.val = 0; res->type = wasmicc_cx_type_prim(WASMICC_CX_BOOL);
                    } else {
                        res->as.int_lit.val = 0; res->type = wasmicc_cx_type_prim(WASMICC_CX_VOID);
                    }
                }
                p->in_tmpl_args = saved_ita;
                p->pos = rparen_pos + 1u;
                return res;
            } else {
                wasmicc_cx_expr *acc = NULL;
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
                if (fold_right) {
                    for (ei = n; ei > 0u; --ei) {
                        wasmicc_cx_expr *elem;
                        p->pack_elem_cursor = (int)(ei - 1u);
                        p->pos = pat_start;
                        p->count = pat_end;
                        elem = cx_parse_assign(p);
                        p->count = sc;
                        acc = (acc == NULL) ? elem : build_bin_node(p, fop, elem, acc, t->span);
                    }
                } else {
                    for (ei = 0u; ei < n; ++ei) {
                        wasmicc_cx_expr *elem;
                        p->pack_elem_cursor = (int)ei;
                        p->pos = pat_start;
                        p->count = pat_end;
                        elem = cx_parse_assign(p);
                        p->count = sc;
                        acc = (acc == NULL) ? elem : build_bin_node(p, fop, acc, elem, t->span);
                    }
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
            wasmicc_cx_expr *e = parse_expr(p);
            p->in_tmpl_args = saved_ita;
            cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            return e;
        }
    }
    if (cx_at_punct(p, WASMICC_CPPPUNCT_COLONCOLON) ||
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
            if ((qsym != NULL && qsym->kind == WASMICC_CXSYM_FUNC) || qftd != NULL) {
                const char *fn_name = qftd != NULL ? qftd->name : qsym->name;
                wasmicc_cx_sym **cands = NULL;
                size_t cnt = 0u, cap = 0u;
                wasmicc_cx_expr *oe = cx_alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, t->span);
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
            if (qsym != NULL) {
                wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                e->as.ident.sym = qsym;
                e->type = qsym->type;
                if (qsym->type != NULL && wasmicc_cx_type_is_ref(qsym->type)) {
                    wasmicc_cx_expr *d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, t->span);
                    d->as.unary.op = WASMICC_CUNOP_DEREF;
                    d->as.unary.operand = e;
                    d->type = qsym->type->pointee;
                    return d;
                }
                return e;
            }
        } else if (t->kind == WASMICC_TOK_IDENT && p->cur_class != NULL) {
            const wasmicc_cx_type *rec = cx_lookup_tag(p, t->text);
            if (rec != NULL && rec->cls != NULL && cx_is_derived(p->cur_class, rec) &&
                (cx_peek_n(p, 2u)->kind == WASMICC_TOK_IDENT ||
                 (cx_peek_n(p, 2u)->kind == WASMICC_TOK_KEYWORD &&
                  cx_peek_n(p, 2u)->subkind == WASMICC_CPPKW_OPERATOR))) {
                const char *mname;
                const wasmicc_cx_type *owner = NULL;
                wasmicc_cx_access comb_acc = WASMICC_CXACC_PUBLIC;
                const wasmicc_cx_member *cm;
                cx_advance(p); /* Base */
                cx_advance(p); /* :: */
                mname = cx_match_kw(p, WASMICC_CPPKW_OPERATOR) ? cx_parse_operator_name(p) : cx_advance(p)->text;
                cm = cx_find_member_in_hierarchy(rec, mname, -1, &owner, &comb_acc);
                if (cm != NULL) {
                    cx_check_member_access_combined(p, owner, cm, comb_acc, t->span);
                    if (cm->kind == WASMICC_CXMEM_FIELD && p->cur_this_sym != NULL) {
                        wasmicc_cx_expr *th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                        wasmicc_cx_expr *base_obj;
                        wasmicc_cx_expr *me = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, t->span);
                        int same_cls;
                        th->as.ident.sym = p->cur_this_sym;
                        th->type = p->cur_this_sym->type;
                        base_obj = cx_step_to_owner_expr(p, th, 1, p->cur_class, owner, t->span);
                        same_cls = (base_obj == th);
                        me->as.member.base = base_obj;
                        me->as.member.field_name = cm->name;
                        me->as.member.field = wasmicc_c_type_find_field(owner->c_type, cm->name);
                        me->as.member.is_arrow = same_cls ? 1 : 0;
                        me->type = cm->type;
                        return me;
                    }
                    if (cm->kind == WASMICC_CXMEM_STATIC_VAR && cm->sym != NULL) {
                        wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                        e->as.ident.sym = cm->sym;
                        e->type = cm->sym->type;
                        return e;
                    }
                    if (cm->kind == WASMICC_CXMEM_METHOD && cm->sym != NULL) {
                        wasmicc_cx_sym **mc = NULL;
                        size_t mcnt = 0u, mcap = 0u;
                        cx_collect_hierarchy_methods(rec, mname, &mc, &mcnt, &mcap, p->arena);
                        if (mcnt > 0u) {
                            wasmicc_cx_expr *th = NULL;
                            wasmicc_cx_expr *oe = cx_alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, t->span);
                            if (p->cur_this_sym != NULL && !cm->is_static) {
                                uint32_t off = cx_compute_base_offset(p->cur_class, rec);
                                th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                                th->as.ident.sym = p->cur_this_sym;
                                th->type = p->cur_this_sym->type;
                                if (off != 0u) {
                                    th = cx_adjust_ptr_offset(p, th, wasmicc_cx_type_ptr(p->arena, rec), (int32_t)off, t->span);
                                }
                            }
                            oe->as.overload_set.syms = mc;
                            oe->as.overload_set.count = mcnt;
                            oe->as.overload_set.bound_this = cm->is_static ? NULL : th;
                            oe->as.overload_set.obj_type = rec;
                            oe->as.overload_set.obj_is_lval = 1;
                            oe->as.overload_set.is_qualified = 1;
                            oe->type = mc[0]->type;
                            return oe;
                        }
                    }
                }
            }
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
        if (strcmp(t->text, "__builtin_nanf") == 0 || strcmp(t->text, "__builtin_nan") == 0) {
            int is_f = strcmp(t->text, "__builtin_nanf") == 0;
            wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_FLOAT_LIT, t->span);
            cx_advance(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
            if (!cx_at_punct(p, WASMICC_CPPPUNCT_RPAREN)) (void)parse_expr(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            e->as.float_lit.val = bits_to_double(0x7ff8000000000000ULL);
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
        if (strcmp(t->text, "__is_same") == 0 || strcmp(t->text, "__is_base_of") == 0 ||
            strcmp(t->text, "__is_convertible") == 0 || strcmp(t->text, "__is_convertible_to") == 0) {
            int kind = strcmp(t->text, "__is_same") == 0 ? 0
                : (strcmp(t->text, "__is_base_of") == 0 ? 1 : 2);
            const wasmicc_cx_type *t1, *t2;
            wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
            int res = 0;
            cx_advance(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
            t1 = cx_parse_typename(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_COMMA, "expected ','", "insert ','");
            t2 = cx_parse_typename(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            if (kind == 0) {
                res = cx_type_strict_equal(t1, t2);
            } else if (kind == 1) {
                const wasmicc_cx_type *u1 = (t1 != NULL && t1->unqual_self != NULL) ? t1->unqual_self : t1;
                const wasmicc_cx_type *u2 = (t2 != NULL && t2->unqual_self != NULL) ? t2->unqual_self : t2;
                if (u1 != NULL && u2 != NULL && u1->kind == WASMICC_CX_STRUCT && u2->kind == WASMICC_CX_STRUCT) {
                    res = (wasmicc_cx_type_equal_unqual(u1, u2) || cx_is_derived(u2, u1));
                }
            } else {
                res = cx_is_convertible_ty(p, t1, t2);
            }
            e->as.int_lit.val = res ? 1 : 0;
            e->type = wasmicc_cx_type_prim(WASMICC_CX_BOOL);
            return e;
        }
        if (strcmp(t->text, "__is_trivially_copyable") == 0 ||
            strcmp(t->text, "__is_trivially_destructible") == 0 ||
            strcmp(t->text, "__is_class") == 0 || strcmp(t->text, "__is_union") == 0 ||
            strcmp(t->text, "__is_enum") == 0 || strcmp(t->text, "__is_empty") == 0 ||
            strcmp(t->text, "__is_polymorphic") == 0 || strcmp(t->text, "__is_abstract") == 0 ||
            strcmp(t->text, "__is_final") == 0) {
            const wasmicc_cx_type *ty1, *u1;
            wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
            int res = 0;
            cx_advance(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
            ty1 = cx_parse_typename(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            u1 = (ty1 != NULL && ty1->unqual_self != NULL) ? ty1->unqual_self : ty1;
            if (strcmp(t->text, "__is_trivially_copyable") == 0) res = cx_is_trivially_copyable_ty(ty1);
            else if (strcmp(t->text, "__is_trivially_destructible") == 0) res = cx_is_trivially_destructible_ty(ty1);
            else if (strcmp(t->text, "__is_class") == 0) res = (u1 != NULL && u1->kind == WASMICC_CX_STRUCT);
            else if (strcmp(t->text, "__is_union") == 0) res = (u1 != NULL && u1->kind == WASMICC_CX_UNION);
            else if (strcmp(t->text, "__is_enum") == 0) res = (u1 != NULL && u1->kind == WASMICC_CX_ENUM);
            else if (strcmp(t->text, "__is_polymorphic") == 0) {
                res = (u1 != NULL && u1->cls != NULL && u1->cls->has_vtable);
            } else if (strcmp(t->text, "__is_abstract") == 0) {
                res = (u1 != NULL && u1->cls != NULL && u1->cls->is_abstract);
            } else if (strcmp(t->text, "__is_final") == 0) {
                res = (u1 != NULL && u1->cls != NULL && u1->cls->is_final);
            } else if (strcmp(t->text, "__is_empty") == 0 && u1 != NULL && u1->kind == WASMICC_CX_STRUCT) {
                size_t k;
                res = 1;
                if (u1->cls != NULL) {
                    if (u1->cls->has_vtable) res = 0;
                    for (k = 0u; k < u1->cls->member_count && res; ++k) {
                        if (u1->cls->members[k].kind == WASMICC_CXMEM_FIELD) res = 0;
                    }
                }
            }
            e->as.int_lit.val = res ? 1 : 0;
            e->type = wasmicc_cx_type_prim(WASMICC_CX_BOOL);
            return e;
        }

        cx_advance(p);
        {
            cx_template_def *top_td = cx_lookup_template(p, t->text);
            if (top_td != NULL && top_td->kind == CXTMPL_VAR && cx_at_punct(p, WASMICC_CPPPUNCT_LT)) {
                wasmicc_cx_targ_desc *vargs = NULL;
                size_t vacnt = 0u;
                if (cx_parse_tmpl_arg_list(p, top_td, &vargs, &vacnt, t->span)) {
                    wasmicc_cx_sym *vsym = cx_instantiate_var_template(p, top_td, vargs, vacnt, t->span);
                    if (vsym != NULL) {
                        wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                        e->as.ident.sym = vsym;
                        e->type = vsym->type;
                        return e;
                    }
                }
            }
            if (top_td != NULL && (top_td->kind == CXTMPL_CLASS || top_td->kind == CXTMPL_ALIAS) &&
                cx_at_punct(p, WASMICC_CPPPUNCT_LT)) {
                const wasmicc_cx_type *tty = cx_parse_and_instantiate_tmpl_type(p, top_td, t->span);
                while (tty != NULL && cx_match_punct(p, WASMICC_CPPPUNCT_COLONCOLON)) {
                    if (cx_peek(p)->kind != WASMICC_TOK_IDENT) break;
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
                        if (tty->cls != NULL) {
                            const wasmicc_cx_type *owner = NULL;
                            wasmicc_cx_access comb_acc = WASMICC_CXACC_PUBLIC;
                            const wasmicc_cx_member *cm = cx_find_member_in_hierarchy(tty, mname, -1, &owner, &comb_acc);
                            if (cm != NULL) {
                                cx_check_member_access_combined(p, owner, cm, comb_acc, t->span);
                                if (cm->kind == WASMICC_CXMEM_TYPEDEF && cm->type != NULL) {
                                    tty = cm->type;
                                    continue;
                                }
                                if (cm->kind == WASMICC_CXMEM_STATIC_VAR && cm->sym != NULL) {
                                    wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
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
                                if (cm->kind == WASMICC_CXMEM_METHOD && cm->sym != NULL) {
                                    wasmicc_cx_sym **ol = (wasmicc_cx_sym **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_sym *));
                                    wasmicc_cx_expr *oe = cx_alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, t->span);
                                    ol[0] = cm->sym;
                                    oe->as.overload_set.syms = ol;
                                    oe->as.overload_set.count = 1u;
                                    oe->type = cm->sym->type;
                                    return oe;
                                }
                                if (cm->kind == WASMICC_CXMEM_TEMPLATE && cm->tmpl_def != NULL) {
                                    cx_template_def *mtd = (cx_template_def *)cm->tmpl_def;
                                    wasmicc_cx_targ_desc *ea = NULL;
                                    size_t ecnt = 0u;
                                    wasmicc_cx_expr *oe = cx_alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, t->span);
                                    if (cx_at_punct(p, WASMICC_CPPPUNCT_LT)) {
                                        cx_parse_tmpl_arg_list(p, mtd->next_overload == NULL ? mtd : NULL, &ea, &ecnt, t->span);
                                    }
                                    oe->as.overload_set.tmpl_cands = mtd;
                                    oe->as.overload_set.explicit_targs = ea;
                                    oe->as.overload_set.explicit_targ_count = ecnt;
                                    oe->as.overload_set.obj_type = tty;
                                    return oe;
                                }
                            }
                        }
                        break;
                    }
                }
                if (tty != NULL && (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN) || cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE))) {
                    return parse_temp_or_cast(p, tty, t->span);
                }
            }
            if (top_td == NULL && p->cur_class != NULL) {
                cx_template_def *mtd = cx_find_class_member_template(p->cur_class, t->text);
                if (mtd != NULL) top_td = mtd;
            }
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
        {
            wasmicc_cx_sym *sym = NULL;
            if (p->cur_class != NULL) {
                sym = cx_lookup_local_above_class(p, t->text);
                if (sym == NULL) {
                    const wasmicc_cx_type *owner = NULL;
                    wasmicc_cx_access comb_acc = WASMICC_CXACC_PUBLIC;
                    const wasmicc_cx_member *cm = cx_find_member_in_hierarchy(
                        p->cur_class, t->text, -1, &owner, &comb_acc);
                    if (cm != NULL) {
                        if (cm->kind == WASMICC_CXMEM_FIELD && p->cur_this_sym != NULL) {
                            wasmicc_cx_expr *th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                            wasmicc_cx_expr *base_obj;
                            wasmicc_cx_expr *me = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, t->span);
                            int same_cls;
                            cx_check_member_access_combined(p, owner, cm, comb_acc, t->span);
                            th->as.ident.sym = p->cur_this_sym;
                            th->type = p->cur_this_sym->type;
                            base_obj = cx_step_to_owner_expr(p, th, 1, p->cur_class, owner, t->span);
                            same_cls = (base_obj == th);
                            me->as.member.base = base_obj;
                            me->as.member.field_name = cm->name;
                            me->as.member.field = wasmicc_c_type_find_field(owner->c_type, cm->name);
                            me->as.member.is_arrow = same_cls ? 1 : 0;
                            me->type = cm->type;
                            if (wasmicc_cx_type_is_ref(cm->type)) {
                                wasmicc_cx_expr *d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, t->span);
                                d->as.unary.op = WASMICC_CUNOP_DEREF;
                                d->as.unary.operand = me;
                                d->type = cm->type->pointee;
                                return d;
                            }
                            return me;
                        }
                        if (cm->kind == WASMICC_CXMEM_STATIC_VAR && cm->sym != NULL) {
                            cx_check_member_access_combined(p, owner, cm, comb_acc, t->span);
                            sym = cm->sym;
                        } else if (cm->kind == WASMICC_CXMEM_METHOD && cm->sym != NULL &&
                                   p->cur_class->cls != NULL && (cm->is_static || p->cur_this_sym != NULL)) {
                            wasmicc_cx_sym **mc = NULL;
                            size_t mcnt = 0u, mcap = 0u;
                            cx_collect_hierarchy_methods(p->cur_class, t->text, &mc, &mcnt, &mcap, p->arena);
                            if (mcnt > 0u) {
                                wasmicc_cx_expr *th = NULL;
                                wasmicc_cx_expr *oe = cx_alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, t->span);
                                if (p->cur_this_sym != NULL) {
                                    th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                                    th->as.ident.sym = p->cur_this_sym;
                                    th->type = p->cur_this_sym->type;
                                }
                                oe->as.overload_set.syms = mc;
                                oe->as.overload_set.count = mcnt;
                                oe->as.overload_set.bound_this = cm->is_static ? NULL : th;
                                oe->as.overload_set.obj_type = (th != NULL && th->type != NULL &&
                                    th->type->kind == WASMICC_CX_PTR) ? th->type->pointee : p->cur_class;
                                oe->as.overload_set.obj_is_lval = 1;
                                oe->type = mc[0]->type;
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
                            wasmicc_cx_expr *th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                            wasmicc_cx_expr *me = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, t->span);
                            th->as.ident.sym = p->cur_this_sym; th->type = p->cur_this_sym->type;
                            me->as.member.base = th; me->as.member.field_name = tm->name;
                            me->as.member.field = wasmicc_c_type_find_field(p->cur_class->c_type, tm->name);
                            me->as.member.is_arrow = 1; me->type = tm->type;
                            outer_ptr = me;
                        } else if (sm != NULL) {
                            outer_rec = sm->type;
                            wasmicc_cx_expr *th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                            wasmicc_cx_expr *me = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, t->span);
                            th->as.ident.sym = p->cur_this_sym; th->type = p->cur_this_sym->type;
                            me->as.member.base = th; me->as.member.field_name = sm->name;
                            me->as.member.field = wasmicc_c_type_find_field(p->cur_class->c_type, sm->name);
                            me->as.member.is_arrow = 1; me->type = sm->type;
                            outer_ptr = cx_make_addr_of(p, me, t->span);
                        }
                        if (outer_rec != NULL && outer_ptr != NULL) {
                            const wasmicc_cx_type *o_owner = NULL;
                            const wasmicc_cx_member *om = cx_find_member_in_hierarchy(outer_rec, t->text, -1, &o_owner, NULL);
                            if (om != NULL && om->kind == WASMICC_CXMEM_FIELD) {
                                wasmicc_cx_expr *base_obj = cx_step_to_owner_expr(p, outer_ptr, 1, outer_rec, o_owner, t->span);
                                wasmicc_cx_expr *fme = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, t->span);
                                fme->as.member.base = base_obj; fme->as.member.field_name = om->name;
                                fme->as.member.field = wasmicc_c_type_find_field(o_owner->c_type, om->name);
                                fme->as.member.is_arrow = (base_obj == outer_ptr) ? 1 : 0;
                                fme->type = om->type;
                                return fme;
                            }
                            if (om != NULL && om->kind == WASMICC_CXMEM_METHOD) {
                                wasmicc_cx_sym **mc = NULL;
                                size_t mcnt = 0u, mcap = 0u;
                                cx_collect_hierarchy_methods(outer_rec, t->text, &mc, &mcnt, &mcap, p->arena);
                                if (mcnt > 0u) {
                                    wasmicc_cx_expr *oe = cx_alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, t->span);
                                    oe->as.overload_set.syms = mc; oe->as.overload_set.count = mcnt;
                                    oe->as.overload_set.bound_this = om->is_static ? NULL : outer_ptr;
                                    oe->as.overload_set.obj_type = outer_rec; oe->as.overload_set.obj_is_lval = 1;
                                    oe->type = mc[0]->type;
                                    return oe;
                                }
                            }
                        }
                    }
                }
            }
            if (sym == NULL) sym = cx_lookup_sym(p, t->text);
            if ((sym != NULL && sym->kind == WASMICC_CXSYM_FUNC) ||
                (sym == NULL && cx_lookup_template(p, t->text) != NULL)) {
                wasmicc_cx_sym **cands = NULL;
                size_t cnt = 0u, cap = 0u;
                wasmicc_cx_expr *oe = cx_alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, t->span);
                cx_template_def *ftd = cx_lookup_template(p, t->text);
                cx_collect_lexical_cands(p, t->text, &cands, &cnt, &cap);
                if (sym != NULL && sym->kind == WASMICC_CXSYM_FUNC && cnt == 0u) {
                    cx_add_cand_sym(&cands, &cnt, &cap, p->arena, sym);
                }
                oe->as.overload_set.syms = cands;
                oe->as.overload_set.count = cnt;
                oe->as.overload_set.fn_name = t->text;
                if (ftd != NULL && ftd->kind == CXTMPL_FUNC) {
                    oe->as.overload_set.tmpl_cands = ftd;
                }
                oe->type = sym != NULL ? sym->type : wasmicc_cx_type_prim(WASMICC_CX_INT);
                return oe;
            }
            if (sym == NULL) {
                if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
                    /* Defer undeclared error until ADL is checked in call parsing */
                    wasmicc_cx_expr *oe = cx_alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, t->span);
                    oe->as.overload_set.fn_name = t->text;
                    return oe;
                }
                {
                    const char *sug = cx_find_similar_sym(p, t->text);
                    cx_error_always(p, t->span, "use of undeclared identifier", sug);
                    sym = cx_insert_sym_in(p, p->global_scope, t->text, wasmicc_cx_type_prim(WASMICC_CX_INT),
                                        WASMICC_CXSYM_GLOBAL, t->span);
                }
            }
            if (sym != NULL && sym->kind == WASMICC_CXSYM_TYPEDEF &&
                (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN) || cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE))) {
                return parse_temp_or_cast(p, sym->type, t->span);
            }
            if (sym != NULL && sym->kind == WASMICC_CXSYM_ENUM_CONST && !sym->is_tparam_nontype) {
                wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
                e->as.int_lit.val = sym->enum_val;
                e->type = sym->type;
                return e;
            }
            {
                wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                e->as.ident.sym = sym;
                e->type = sym != NULL ? sym->type : wasmicc_cx_type_prim(WASMICC_CX_INT);
                if (sym != NULL && sym->type != NULL && wasmicc_cx_type_is_ref(sym->type)) {
                    wasmicc_cx_expr *d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, t->span);
                    d->as.unary.op = WASMICC_CUNOP_DEREF;
                    d->as.unary.operand = e;
                    d->type = sym->type->pointee;
                    return d;
                }
                return e;
            }
        }
    }

    if (cx_match_punct(p, WASMICC_CPPPUNCT_LBRACKET)) {
        typedef struct cx_lcap {
            const char *name;
            int is_ref;
            int is_this;
            int is_star_this;
            wasmicc_cx_sym *outer_sym;
            wasmicc_cx_expr *init_expr;
            const wasmicc_cx_type *field_ty;
            const char *field_name;
        } cx_lcap;
        cx_lcap caps[64];
        size_t cap_cnt = 0u, ci_k;
        int cap_def = 0; /* 0=none, 1='=', 2='&' */
        size_t params_lparen = 0u, bs = 0u, be = 0u;
        const wasmicc_cx_type **ptys = NULL;
        const char **pnames = NULL;
        wasmicc_span *pspans = NULL;
        wasmicc_cx_expr **pdargs = NULL;
        size_t pcnt = 0u, pcap = 0u, auto_cnt = 0u;
        int is_var = 0, is_mutable = 0, has_ret = 0;
        const wasmicc_cx_type *ret_ty = wasmicc_cx_type_prim(WASMICC_CX_VOID);
        wasmicc_cx_type *closure_ty;
        const char *lam_tag;
        wasmicc_c_field *c_fields = NULL;
        const wasmicc_cx_type **f_cx = NULL;

        while (!cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_RBRACKET)) {
            if (cx_match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
                cap_def = 1;
            } else if (cx_match_punct(p, WASMICC_CPPPUNCT_AMP)) {
                if (cx_peek(p)->kind == WASMICC_TOK_IDENT && cap_cnt < 64u) {
                    const char *cn = cx_advance(p)->text;
                    memset(&caps[cap_cnt], 0, sizeof(caps[cap_cnt]));
                    caps[cap_cnt].name = cn;
                    caps[cap_cnt].field_name = cn;
                    caps[cap_cnt].is_ref = 1;
                    if (cx_match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
                        caps[cap_cnt].init_expr = cx_parse_assign(p);
                        if (caps[cap_cnt].init_expr != NULL && caps[cap_cnt].init_expr->type != NULL) {
                            caps[cap_cnt].field_ty = wasmicc_cx_type_strip_ref(caps[cap_cnt].init_expr->type);
                        }
                    } else {
                        caps[cap_cnt].outer_sym = cx_lookup_sym(p, cn);
                        if (caps[cap_cnt].outer_sym != NULL && caps[cap_cnt].outer_sym->type != NULL) {
                            caps[cap_cnt].field_ty = wasmicc_cx_type_strip_ref(caps[cap_cnt].outer_sym->type);
                        }
                    }
                    cap_cnt++;
                } else {
                    cap_def = 2;
                }
            } else if (cx_match_kw(p, WASMICC_CPPKW_THIS)) {
                if (cap_cnt < 64u && p->cur_this_sym != NULL) {
                    memset(&caps[cap_cnt], 0, sizeof(caps[cap_cnt]));
                    caps[cap_cnt].is_this = 1;
                    caps[cap_cnt].name = "__this";
                    caps[cap_cnt].field_name = "__this";
                    caps[cap_cnt].field_ty = p->cur_this_sym->type;
                    cap_cnt++;
                }
            } else if (cx_match_punct(p, WASMICC_CPPPUNCT_STAR) && cx_match_kw(p, WASMICC_CPPKW_THIS)) {
                if (cap_cnt < 64u && p->cur_class != NULL) {
                    memset(&caps[cap_cnt], 0, sizeof(caps[cap_cnt]));
                    caps[cap_cnt].is_star_this = 1;
                    caps[cap_cnt].name = "__self";
                    caps[cap_cnt].field_name = "__self";
                    caps[cap_cnt].field_ty = wasmicc_cx_type_unqual(p->arena, p->cur_class);
                    cap_cnt++;
                }
            } else if (cx_peek(p)->kind == WASMICC_TOK_IDENT && cap_cnt < 64u) {
                const char *cn = cx_advance(p)->text;
                memset(&caps[cap_cnt], 0, sizeof(caps[cap_cnt]));
                caps[cap_cnt].name = cn;
                caps[cap_cnt].field_name = cn;
                if (cx_match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
                    caps[cap_cnt].init_expr = cx_decay(p, cx_parse_assign(p));
                    if (caps[cap_cnt].init_expr != NULL && caps[cap_cnt].init_expr->type != NULL) {
                        caps[cap_cnt].field_ty = wasmicc_cx_type_unqual(p->arena, caps[cap_cnt].init_expr->type);
                    }
                } else {
                    caps[cap_cnt].outer_sym = cx_lookup_sym(p, cn);
                    if (caps[cap_cnt].outer_sym != NULL && caps[cap_cnt].outer_sym->type != NULL) {
                        caps[cap_cnt].field_ty = wasmicc_cx_type_unqual(
                            p->arena, wasmicc_cx_type_strip_ref(caps[cap_cnt].outer_sym->type));
                    }
                }
                cap_cnt++;
            } else {
                cx_advance(p);
            }
            if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
        }
        cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACKET, "expected ']' closing lambda captures", "insert ']'");

        if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
            size_t scan = p->pos + 1u;
            int pd = 0, ad = 0, bd = 0;
            params_lparen = p->pos;
            while (scan < p->count && p->toks[scan].kind != WASMICC_TOK_EOF) {
                const wasmicc_tok *tk = &p->toks[scan];
                if (tk->kind == WASMICC_TOK_PUNCT) {
                    if (tk->subkind == WASMICC_CPPPUNCT_LPAREN) pd++;
                    else if (tk->subkind == WASMICC_CPPPUNCT_RPAREN) { if (pd == 0) break; pd--; }
                    else if (tk->subkind == WASMICC_CPPPUNCT_LBRACKET) bd++;
                    else if (tk->subkind == WASMICC_CPPPUNCT_RBRACKET && bd > 0) bd--;
                    else if (tk->subkind == WASMICC_CPPPUNCT_LT) ad++;
                    else if (tk->subkind == WASMICC_CPPPUNCT_GT && ad > 0) ad--;
                } else if (pd == 0 && bd == 0 && ad == 0 &&
                           tk->kind == WASMICC_TOK_KEYWORD && tk->subkind == WASMICC_CPPKW_AUTO) {
                    auto_cnt++;
                }
                scan++;
            }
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
            }
        }
        is_mutable = cx_match_kw(p, WASMICC_CPPKW_MUTABLE);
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

        /* Pre-scan [bs..be] for lazy [=] / [&] captures */
        if (cap_def != 0) {
            size_t k;
            for (k = bs + 1u; k < be && k < p->count; ++k) {
                const wasmicc_tok *bt = &p->toks[k];
                if (bt->kind == WASMICC_TOK_KEYWORD && bt->subkind == WASMICC_CPPKW_THIS &&
                    p->cur_this_sym != NULL) {
                    int dup = 0;
                    for (ci_k = 0u; ci_k < cap_cnt; ++ci_k) {
                        if (caps[ci_k].is_this || caps[ci_k].is_star_this) { dup = 1; break; }
                    }
                    if (!dup && cap_cnt < 64u) {
                        memset(&caps[cap_cnt], 0, sizeof(caps[cap_cnt]));
                        caps[cap_cnt].is_this = 1; caps[cap_cnt].name = "__this"; caps[cap_cnt].field_name = "__this";
                        caps[cap_cnt].field_ty = p->cur_this_sym->type;
                        cap_cnt++;
                    }
                } else if (bt->kind == WASMICC_TOK_IDENT) {
                    int skip_name = 0;
                    size_t pi;
                    for (pi = 0u; pi < pcnt; ++pi) {
                        if (pnames[pi] != NULL && strcmp(pnames[pi], bt->text) == 0) { skip_name = 1; break; }
                    }
                    for (ci_k = 0u; !skip_name && ci_k < cap_cnt; ++ci_k) {
                        if (caps[ci_k].name != NULL && strcmp(caps[ci_k].name, bt->text) == 0) { skip_name = 1; break; }
                    }
                    if (!skip_name && k > bs && p->toks[k - 1u].kind == WASMICC_TOK_PUNCT &&
                        (p->toks[k - 1u].subkind == WASMICC_CPPPUNCT_DOT ||
                         p->toks[k - 1u].subkind == WASMICC_CPPPUNCT_ARROW ||
                         p->toks[k - 1u].subkind == WASMICC_CPPPUNCT_COLONCOLON)) {
                        skip_name = 1;
                    }
                    if (!skip_name && cap_cnt < 64u) {
                        const cx_scope *sc_it;
                        wasmicc_cx_sym *os = NULL;
                        for (sc_it = p->scope; sc_it != NULL && sc_it != p->global_scope; sc_it = sc_it->parent) {
                            os = cx_lookup_sym_in(sc_it, bt->text);
                            if (os != NULL) break;
                        }
                        if (os != NULL && (os->kind == WASMICC_CXSYM_LOCAL || os->kind == WASMICC_CXSYM_PARAM) &&
                            !os->is_static && os->type != NULL) {
                            memset(&caps[cap_cnt], 0, sizeof(caps[cap_cnt]));
                            caps[cap_cnt].name = bt->text; caps[cap_cnt].field_name = bt->text;
                            caps[cap_cnt].outer_sym = os; caps[cap_cnt].is_ref = (cap_def == 2);
                            caps[cap_cnt].field_ty = caps[cap_cnt].is_ref
                                ? wasmicc_cx_type_strip_ref(os->type)
                                : (const wasmicc_cx_type *)wasmicc_cx_type_unqual(p->arena, wasmicc_cx_type_strip_ref(os->type));
                            cap_cnt++;
                        } else if (os == NULL && p->cur_class != NULL && p->cur_this_sym != NULL &&
                                   cx_find_member_in_hierarchy(p->cur_class, bt->text, -1, NULL, NULL) != NULL) {
                            int dup = 0;
                            for (ci_k = 0u; ci_k < cap_cnt; ++ci_k) {
                                if (caps[ci_k].is_this || caps[ci_k].is_star_this) { dup = 1; break; }
                            }
                            if (!dup) {
                                memset(&caps[cap_cnt], 0, sizeof(caps[cap_cnt]));
                                caps[cap_cnt].is_this = 1; caps[cap_cnt].name = "__this"; caps[cap_cnt].field_name = "__this";
                                caps[cap_cnt].field_ty = p->cur_this_sym->type;
                                cap_cnt++;
                            }
                        }
                    }
                }
            }
        }

        lam_tag = cx_fmt_temp_name(p, "__lambda_", p->temp_counter++);
        closure_ty = wasmicc_cx_type_record(p->arena, lam_tag, 0);
        {
            wasmicc_cx_class_info *ci = (wasmicc_cx_class_info *)wasmicc_arena_calloc(
                p->arena, 1u, sizeof(wasmicc_cx_class_info));
            ci->is_class = 1;
            ci->is_captureless_lambda = (cap_cnt == 0u);
            ci->ns_count = 1u;
            ci->ns_parts = (const char **)wasmicc_arena_alloc(p->arena, sizeof(const char *));
            ci->ns_parts[0] = lam_tag;
            closure_ty->cls = ci;
        }
        if (cap_cnt > 0u) {
            c_fields = (wasmicc_c_field *)wasmicc_arena_calloc(p->arena, cap_cnt, sizeof(wasmicc_c_field));
            f_cx = (const wasmicc_cx_type **)wasmicc_arena_alloc(p->arena, cap_cnt * sizeof(const wasmicc_cx_type *));
            for (ci_k = 0u; ci_k < cap_cnt; ++ci_k) {
                const wasmicc_cx_type *ft = caps[ci_k].field_ty != NULL ? caps[ci_k].field_ty : wasmicc_cx_type_prim(WASMICC_CX_INT);
                wasmicc_cx_member *fm = cx_add_class_member(p, closure_ty->cls);
                if (caps[ci_k].is_ref) ft = wasmicc_cx_type_lref(p->arena, ft);
                c_fields[ci_k].name = caps[ci_k].field_name;
                c_fields[ci_k].type = ft->c_type != NULL ? ft->c_type : wasmicc_c_type_prim(WASMICC_CTYPE_INT);
                f_cx[ci_k] = ft;
                fm->kind = WASMICC_CXMEM_FIELD; fm->access = WASMICC_CXACC_PUBLIC;
                fm->name = caps[ci_k].field_name; fm->type = ft;
            }
        }
        wasmicc_cx_type_layout_record(p->arena, closure_ty, c_fields, f_cx, cap_cnt);
        cx_ensure_implicit_dtor(p, closure_ty, t->span);
        cx_ensure_implicit_ctor(p, closure_ty, t->span);
        cx_ensure_implicit_special_members(p, closure_ty, t->span);
        cx_populate_implicit_dtor_body(p, closure_ty, t->span);

        if (auto_cnt > 0u) {
            cx_template_def *mtd = (cx_template_def *)wasmicc_arena_calloc(p->arena, 1u, sizeof(cx_template_def));
            cx_tparam *tps = (cx_tparam *)wasmicc_arena_calloc(p->arena, auto_cnt, sizeof(cx_tparam));
            size_t ai;
            wasmicc_cx_member *cm;
            for (ai = 0u; ai < auto_cnt; ++ai) {
                tps[ai].kind = CXTP_TYPE;
                tps[ai].name = cx_fmt_temp_name(p, "_T", (uint32_t)ai);
            }
            mtd->kind = CXTMPL_FUNC; mtd->name = "operator()"; mtd->params = tps; mtd->param_count = auto_cnt;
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
            parse_method_body(p, closure_ty, cm);
        }

        {
            wasmicc_cx_sym *lsym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
            wasmicc_cx_stmt *lvd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, t->span);
            wasmicc_cx_expr *lid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
            wasmicc_cx_expr *il = cx_alloc_expr(p, WASMICC_CXEXPR_INIT_LIST, t->span);
            wasmicc_cx_stmt *se_arr[1];
            wasmicc_cx_expr *se;
            lsym->name = cx_fmt_temp_name(p, "_lam", p->temp_counter++);
            lsym->mangled_name = lsym->name; lsym->type = closure_ty; lsym->kind = WASMICC_CXSYM_LOCAL;
            if (cap_cnt > 0u) {
                wasmicc_cx_init_item *items = (wasmicc_cx_init_item *)wasmicc_arena_calloc(
                    p->arena, cap_cnt, sizeof(wasmicc_cx_init_item));
                for (ci_k = 0u; ci_k < cap_cnt; ++ci_k) {
                    wasmicc_cx_expr *val = NULL;
                    if (caps[ci_k].is_this && p->cur_this_sym != NULL) {
                        val = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                        val->as.ident.sym = p->cur_this_sym; val->type = p->cur_this_sym->type;
                    } else if (caps[ci_k].is_star_this && p->cur_this_sym != NULL) {
                        wasmicc_cx_expr *th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                        th->as.ident.sym = p->cur_this_sym; th->type = p->cur_this_sym->type;
                        val = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, t->span);
                        val->as.unary.op = WASMICC_CUNOP_DEREF; val->as.unary.operand = th;
                        val->type = caps[ci_k].field_ty;
                    } else if (caps[ci_k].init_expr != NULL) {
                        val = caps[ci_k].is_ref
                            ? cx_bind_ref_arg(p, f_cx[ci_k], caps[ci_k].init_expr, t->span)
                            : caps[ci_k].init_expr;
                    } else if (caps[ci_k].outer_sym != NULL) {
                        wasmicc_cx_expr *oid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                        oid->as.ident.sym = caps[ci_k].outer_sym;
                        oid->type = caps[ci_k].outer_sym->type;
                        if (caps[ci_k].outer_sym->type != NULL && wasmicc_cx_type_is_ref(caps[ci_k].outer_sym->type)) {
                            wasmicc_cx_expr *d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, t->span);
                            d->as.unary.op = WASMICC_CUNOP_DEREF; d->as.unary.operand = oid;
                            d->type = caps[ci_k].outer_sym->type->pointee;
                            oid = d;
                        }
                        val = caps[ci_k].is_ref ? cx_bind_ref_arg(p, f_cx[ci_k], oid, t->span) : oid;
                    }
                    items[ci_k].offset = closure_ty->c_type->fields[ci_k].offset;
                    items[ci_k].field = &closure_ty->c_type->fields[ci_k];
                    items[ci_k].target_type = f_cx[ci_k];
                    items[ci_k].value = val;
                }
                il->as.init_list.items = items; il->as.init_list.item_count = cap_cnt;
            }
            il->type = closure_ty;
            lvd->as.var_decl.sym = lsym;
            lvd->as.var_decl.init = cap_cnt > 0u ? il : NULL;
            se_arr[0] = lvd;
            lid->as.ident.sym = lsym; lid->type = closure_ty;
            se = cx_alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, t->span);
            se->as.stmt_expr.stmts = (wasmicc_cx_stmt **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_stmt *));
            se->as.stmt_expr.stmts[0] = se_arr[0];
            se->as.stmt_expr.count = 1u;
            se->as.stmt_expr.value = lid;
            se->type = closure_ty;
            return se;
        }
    }

    cx_error_at(p, t->span, "expected expression", NULL);
    return cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
}

static wasmicc_cx_expr *emit_memptr_call_expr(
    cx_parser *p, wasmicc_cx_expr *obj_ptr, wasmicc_cx_expr *memptr_expr,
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
        if (pt != NULL && wasmicc_cx_type_is_ref(pt)) {
            cargs[k + 1u] = cx_bind_ref_arg(p, pt, raw_args[k], raw_args[k]->span);
        } else {
            wasmicc_cx_expr *a = pt != NULL ? cx_coerce_for_target(p, pt, raw_args[k], raw_args[k]->span) : raw_args[k];
            cargs[k + 1u] = cx_decay(p, a);
        }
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
    if (se->type != NULL && wasmicc_cx_type_is_ref(se->type)) {
        wasmicc_cx_expr *d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
        d->as.unary.op = WASMICC_CUNOP_DEREF;
        d->as.unary.operand = se;
        d->type = se->type->pointee;
        if (se->type->kind == WASMICC_CX_RREF) d->is_xvalue = 1;
        return d;
    }
    return se;
}

static void parse_arg_list_with_packs(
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
                } else if (a_pd == 0 && atk->subkind == WASMICC_CPPPUNCT_ELLIPSIS) {
                    a_has_ell = 1;
                    a_ell_pos = a_scan;
                }
            }
            a_scan++;
        }
        if (a_has_ell && p->pack_elem_cursor < 0) {
            size_t n = 0u, ei;
            int saved_cur = p->pack_elem_cursor;
            size_t sc = p->count;
            if (cx_find_pack_len_in_range(p, arg_start, a_ell_pos, &n)) {
                for (ei = 0u; ei < n; ++ei) {
                    wasmicc_cx_expr *er;
                    p->pos = arg_start;
                    p->count = a_ell_pos;
                    p->pack_elem_cursor = (int)ei;
                    er = cx_parse_assign(p);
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
        if (cx_match_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
            wasmicc_cx_expr **elems = NULL;
            size_t ecnt = 0u, ecap = 0u;
            wasmicc_span bsp = cx_peek_n(p, -1)->span;
            while (!cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_RBRACE)) {
                wasmicc_cx_expr *el = cx_parse_assign(p);
                if (ecnt == ecap) {
                    size_t nc = ecap == 0u ? 4u : ecap * 2u;
                    wasmicc_cx_expr **ne = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_expr *));
                    if (ecnt > 0u) memcpy(ne, elems, ecnt * sizeof(wasmicc_cx_expr *));
                    elems = ne; ecap = nc;
                }
                elems[ecnt++] = el;
                if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
            }
            cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACE, "expected '}'", "insert '}'");
            ra = cx_alloc_expr(p, WASMICC_CXEXPR_BRACED_INIT, bsp);
            ra->as.braced_init.elems = elems;
            ra->as.braced_init.elem_count = ecnt;
        } else {
            ra = cx_parse_assign(p);
        }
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

static wasmicc_cx_expr *parse_postfix(cx_parser *p)
{
    wasmicc_cx_expr *e = parse_primary(p);
    for (;;) {
        wasmicc_span sp = cx_peek(p)->span;
        if (cx_match_punct(p, WASMICC_CPPPUNCT_LBRACKET)) {
            wasmicc_cx_expr *idx = parse_expr(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACKET, "expected ']'", "insert ']'");
            if (e->type != NULL && (e->type->kind == WASMICC_CX_STRUCT || e->type->kind == WASMICC_CX_UNION)) {
                wasmicc_cx_expr *op_args[2] = { e, idx };
                wasmicc_cx_expr *res = cx_try_overloaded_op(p, "operator[]", op_args, 2u, sp);
                if (res != NULL) { e = res; continue; }
            }
            {
                wasmicc_cx_expr *n = cx_alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
                const wasmicc_cx_type *bt = wasmicc_cx_type_decay(p->arena, e->type);
                n->as.index_op.base = e;
                n->as.index_op.index = idx;
                n->type = (bt != NULL && bt->kind == WASMICC_CX_PTR && bt->pointee != NULL)
                    ? bt->pointee : wasmicc_cx_type_prim(WASMICC_CX_INT);
                e = n;
            }
        } else if (cx_match_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
            wasmicc_cx_expr **raw_args = NULL;
            size_t acnt = 0u;
            parse_arg_list_with_packs(p, WASMICC_CPPPUNCT_RPAREN, &raw_args, &acnt);

            if (e->kind == WASMICC_CXEXPR_OVERLOAD_SET) {
                if (e->as.overload_set.memptr_expr != NULL) {
                    e = emit_memptr_call_expr(
                        p, e->as.overload_set.bound_this, e->as.overload_set.memptr_expr, raw_args, acnt, sp);
                    continue;
                }
                {
                    wasmicc_cx_sym **cands = e->as.overload_set.syms;
                    size_t cnt = e->as.overload_set.count;
                    size_t cap = cnt;
                    if (e->as.overload_set.bound_this == NULL && e->as.overload_set.fn_name != NULL) {
                        size_t k;
                        for (k = 0u; k < acnt; ++k) {
                            cx_collect_adl_cands_for_type(p, raw_args[k]->type, e->as.overload_set.fn_name, &cands, &cnt, &cap);
                        }
                    }
                    if (cnt == 0u && e->as.overload_set.tmpl_cands == NULL) {
                        const char *sug = cx_find_similar_sym(p, e->as.overload_set.fn_name);
                        cx_error_always(p, e->span, "use of undeclared identifier", sug);
                        e = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                        continue;
                    }
                    e = cx_resolve_and_build_call_tmpl(
                        p, cands, cnt,
                        e->as.overload_set.tmpl_cands,
                        e->as.overload_set.explicit_targs,
                        e->as.overload_set.explicit_targ_count,
                        e->as.overload_set.bound_this,
                        e->as.overload_set.obj_type, e->as.overload_set.obj_is_lval,
                        e->as.overload_set.is_qualified, raw_args, acnt, sp);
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

            {
                const wasmicc_cx_type *fty = e->type;
                wasmicc_cx_expr *n = cx_alloc_expr(p, WASMICC_CXEXPR_CALL, sp);
                wasmicc_cx_expr **args = acnt > 0u
                    ? (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, acnt * sizeof(wasmicc_cx_expr *)) : NULL;
                size_t k;
                if (fty != NULL && fty->kind == WASMICC_CX_PTR) fty = fty->pointee;
                for (k = 0u; k < acnt; ++k) {
                    if (fty != NULL && fty->kind == WASMICC_CX_FUNC && k < fty->param_count &&
                        fty->params[k] != NULL && wasmicc_cx_type_is_ref(fty->params[k])) {
                        args[k] = cx_bind_ref_arg(p, fty->params[k], raw_args[k], raw_args[k]->span);
                    } else {
                        args[k] = cx_decay(p, raw_args[k]);
                        if (fty != NULL && fty->kind == WASMICC_CX_FUNC && k < fty->param_count) {
                            check_assign_types(p, fty->params[k], args[k], args[k]->span);
                        }
                    }
                }
                n->as.call.callee = e;
                n->as.call.args = args;
                n->as.call.arg_count = acnt;
                n->type = (fty != NULL && fty->kind == WASMICC_CX_FUNC && fty->ret != NULL)
                    ? fty->ret : wasmicc_cx_type_prim(WASMICC_CX_INT);
                if (wasmicc_cx_type_is_ref(n->type)) {
                    wasmicc_cx_expr *d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
                    d->as.unary.op = WASMICC_CUNOP_DEREF;
                    d->as.unary.operand = n;
                    d->type = n->type->pointee;
                    if (n->type->kind == WASMICC_CX_RREF) d->is_xvalue = 1;
                    e = d;
                } else {
                    e = n;
                }
            }
        } else if (cx_match_punct(p, WASMICC_CPPPUNCT_DOT) || cx_match_punct(p, WASMICC_CPPPUNCT_ARROW)) {
            int is_arrow = (cx_peek_n(p, -1)->subkind == WASMICC_CPPPUNCT_ARROW);
            const wasmicc_tok *mt;
            const wasmicc_cx_type *rec, *urec = NULL, *qual_rec = NULL;
            const wasmicc_cx_type *ft = NULL;
            const wasmicc_c_field *cf = NULL;
            const wasmicc_cx_member *cm = NULL;
            int is_qual = 0;
            wasmicc_cx_expr *n = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
            if (is_arrow && e->type != NULL &&
                (e->type->kind == WASMICC_CX_STRUCT || e->type->kind == WASMICC_CX_UNION)) {
                wasmicc_cx_expr *res = cx_try_overloaded_op(p, "operator->", &e, 1u, sp);
                if (res != NULL) e = res;
            }
            rec = e->type;
            if (is_arrow && rec != NULL) {
                rec = wasmicc_cx_type_decay(p->arena, rec);
                if (rec->kind == WASMICC_CX_PTR) rec = rec->pointee;
            }
            if (rec != NULL) urec = (rec->unqual_self != NULL) ? rec->unqual_self : rec;
            if (urec != NULL && urec->cls != NULL &&
                cx_peek(p)->kind == WASMICC_TOK_IDENT &&
                cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_COLONCOLON) {
                const wasmicc_cx_type *bt = cx_lookup_tag(p, cx_peek(p)->text);
                if (bt != NULL && bt->cls != NULL && cx_is_derived(urec, bt)) {
                    is_qual = 1;
                    qual_rec = bt;
                    cx_advance(p); /* Base */
                    cx_advance(p); /* :: */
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
                    wasmicc_cx_expr *v = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                    v->type = wasmicc_cx_type_prim(WASMICC_CX_VOID);
                    e = v;
                }
                continue;
            }
            if (mt->kind == WASMICC_TOK_KEYWORD && mt->subkind == WASMICC_CPPKW_TEMPLATE) {
                cx_advance(p);
                mt = cx_peek(p);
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
                } else {
                    mname = cx_advance(p)->text;
                }
                if (lrec != NULL) {
                    if (lrec->cls != NULL) {
                        cm = cx_find_member_in_hierarchy(lrec, mname, -1, &owner, &comb_acc);
                        if (cm != NULL && cm->kind == WASMICC_CXMEM_TEMPLATE && cm->tmpl_def != NULL) {
                            cx_template_def *mtd = (cx_template_def *)cm->tmpl_def;
                            wasmicc_cx_targ_desc *ea = NULL;
                            size_t ecnt = 0u;
                            wasmicc_cx_expr *oe = cx_alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, msp);
                            wasmicc_cx_expr *bthis = is_arrow ? cx_decay(p, e)
                                : (cx_is_lvalue_expr(e) ? cx_make_addr_of(p, e, sp)
                                   : cx_bind_ref_arg(p, wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_qual(p->arena, urec, 1, 0)), e, sp));
                            cx_check_member_access_combined(p, owner, cm, comb_acc, msp);
                            if (cx_at_punct(p, WASMICC_CPPPUNCT_LT)) {
                                cx_parse_tmpl_arg_list(p, mtd->next_overload == NULL ? mtd : NULL, &ea, &ecnt, msp);
                            }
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
                        if (cm != NULL) {
                            cx_check_member_access_combined(p, owner, cm, comb_acc, msp);
                            if (cm->kind == WASMICC_CXMEM_STATIC_VAR && cm->sym != NULL) {
                                wasmicc_cx_expr *si = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, msp);
                                si->as.ident.sym = cm->sym;
                                si->type = cm->sym->type;
                                e = si;
                                continue;
                            }
                            if (cm->kind == WASMICC_CXMEM_METHOD && cm->sym != NULL) {
                                wasmicc_cx_sym **mc = NULL;
                                size_t mcnt = 0u, mcap = 0u;
                                cx_collect_hierarchy_methods(lrec, mname, &mc, &mcnt, &mcap, p->arena);
                                if (cm->is_static && mcnt == 1u) {
                                    wasmicc_cx_expr *si = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, msp);
                                    si->as.ident.sym = cm->sym;
                                    si->type = cm->sym->type;
                                    e = si;
                                    continue;
                                }
                                {
                                    wasmicc_cx_expr *oe = cx_alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, msp);
                                    wasmicc_cx_expr *bthis = cm->is_static ? NULL
                                        : (is_arrow ? cx_decay(p, e)
                                           : (cx_is_lvalue_expr(e) ? cx_make_addr_of(p, e, sp)
                                              : cx_bind_ref_arg(p, wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_qual(p->arena, urec, 1, 0)), e, sp)));
                                    if (is_qual && bthis != NULL && urec != lrec) {
                                        uint32_t off = cx_compute_base_offset(urec, lrec);
                                        if (off != 0u) {
                                            bthis = cx_adjust_ptr_offset(p, bthis, wasmicc_cx_type_ptr(p->arena, lrec), (int32_t)off, sp);
                                        }
                                    }
                                    oe->as.overload_set.syms = mc;
                                    oe->as.overload_set.count = mcnt;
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
                    if (owner != NULL && owner != rec && owner->c_type != NULL) {
                        wasmicc_cx_expr *stepped = cx_step_to_owner_expr(p, e, is_arrow, rec, owner, msp);
                        int still_arrow = (stepped == e) ? is_arrow : 0;
                        cf = wasmicc_c_type_find_field(owner->c_type, mname);
                        ft = wasmicc_cx_find_field_type(owner, mname);
                        if (ft == NULL) cx_error_always(p, msp, "no member with that name", NULL);
                        n->as.member.field_name = mname;
                        n->as.member.base = stepped;
                        n->as.member.field = cf;
                        n->as.member.is_arrow = still_arrow;
                        n->type = ft != NULL ? ft : wasmicc_cx_type_prim(WASMICC_CX_INT);
                        if (wasmicc_cx_type_is_ref(n->type)) {
                            wasmicc_cx_expr *d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, msp);
                            d->as.unary.op = WASMICC_CUNOP_DEREF;
                            d->as.unary.operand = n;
                            d->type = n->type->pointee;
                            e = d;
                        } else {
                            e = n;
                        }
                        continue;
                    }
                    cf = wasmicc_c_type_find_field(rec->c_type, mname);
                    ft = wasmicc_cx_find_field_type(rec, mname);
                }
                if (ft == NULL) cx_error_always(p, msp, "no member with that name", NULL);
                n->as.member.field_name = mname;
            } else {
                cx_error_at(p, mt->span, "expected member name", NULL);
            }
            n->as.member.base = e;
            n->as.member.field = cf;
            n->as.member.is_arrow = is_arrow;
            n->type = ft != NULL ? ft : wasmicc_cx_type_prim(WASMICC_CX_INT);
            if (wasmicc_cx_type_is_ref(n->type)) {
                wasmicc_cx_expr *d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
                d->as.unary.op = WASMICC_CUNOP_DEREF;
                d->as.unary.operand = n;
                d->type = n->type->pointee;
                e = d;
            } else {
                e = n;
            }
        } else if (cx_match_punct(p, WASMICC_CPPPUNCT_INC) || cx_match_punct(p, WASMICC_CPPPUNCT_DEC)) {
            int is_inc = (cx_peek_n(p, -1)->subkind == WASMICC_CPPPUNCT_INC);
            if (e->type != NULL && (e->type->kind == WASMICC_CX_STRUCT || e->type->kind == WASMICC_CX_UNION)) {
                wasmicc_cx_expr *dummy = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                wasmicc_cx_expr *op_args[2];
                wasmicc_cx_expr *res;
                dummy->as.int_lit.val = 0;
                dummy->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                op_args[0] = e;
                op_args[1] = dummy;
                res = cx_try_overloaded_op(p, is_inc ? "operator++" : "operator--", op_args, 2u, sp);
                if (res != NULL) { e = res; continue; }
            }
            {
                wasmicc_cx_expr *n = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
                n->as.unary.op = is_inc ? WASMICC_CUNOP_POST_INC : WASMICC_CUNOP_POST_DEC;
                n->as.unary.operand = e;
                n->type = e->type;
                e = n;
            }
        } else {
            break;
        }
    }
    return e;
}

static wasmicc_cx_expr *parse_new_expr(cx_parser *p, wasmicc_span sp)
{
    wasmicc_cx_expr *place = NULL;
    cx_decl_specs nds;
    const wasmicc_cx_type *ety;
    const wasmicc_cx_type *ptr_ty;
    const wasmicc_cx_type *void_pt = wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID));
    const wasmicc_cx_type *ulong_ty = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
    int is_arr = 0;
    wasmicc_cx_expr *cnt_e = NULL;
    wasmicc_cx_expr **args = NULL;
    size_t acnt = 0u;
    int has_init = 0;
    wasmicc_cx_stmt **stmts = NULL;
    size_t scnt = 0u, scap = 0u;
    uint32_t esz;

    if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN) && !is_type_start_at(p, 1u)) {
        cx_advance(p);
        place = cx_decay(p, parse_expr(p));
        cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')' after placement argument", "insert ')'");
    }
    if (cx_match_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
        ety = cx_parse_typename(p);
        cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
    } else {
        cx_parse_decl_specs(p, &nds);
        ety = nds.type;
        while (cx_match_punct(p, WASMICC_CPPPUNCT_STAR)) {
            ety = wasmicc_cx_type_ptr(p->arena, ety);
        }
    }
    ptr_ty = wasmicc_cx_type_ptr(p->arena, ety);
    esz = (ety != NULL && ety->c_type != NULL && ety->c_type->size > 0u) ? ety->c_type->size : 1u;
    if (ety != NULL && ety->cls != NULL && ety->cls->is_abstract) {
        cx_error_always(p, sp, "cannot allocate object of abstract class type", NULL);
    }

    if (cx_match_punct(p, WASMICC_CPPPUNCT_LBRACKET)) {
        is_arr = 1;
        cnt_e = parse_expr(p);
        cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACKET, "expected ']'", "insert ']'");
        if (cx_match_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
            has_init = 1;
            cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
        } else if (cx_match_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
            has_init = 1;
            parse_arg_list_with_packs(p, WASMICC_CPPPUNCT_RBRACE, &args, &acnt);
        }
    } else if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN) || cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        wasmicc_cpp_punct_id cp = cx_match_punct(p, WASMICC_CPPPUNCT_LBRACE)
            ? WASMICC_CPPPUNCT_RBRACE : (cx_advance(p), WASMICC_CPPPUNCT_RPAREN);
        has_init = 1;
        parse_arg_list_with_packs(p, cp, &args, &acnt);
    }

    if (is_arr) {
        int has_d = wasmicc_cx_type_has_dtor(ety);
        wasmicc_cx_sym *nc_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        wasmicc_cx_sym *raw_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        wasmicc_cx_sym *np_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        wasmicc_cx_stmt *vd_n, *vd_r, *vd_p;
        wasmicc_cx_expr *n_id, *esz_lit, *bsz, *alloc_e, *raw_id, *p_init, *np_id, *se;
        nc_sym->name = cx_fmt_temp_name(p, "_nc", p->temp_counter++);
        nc_sym->mangled_name = nc_sym->name; nc_sym->type = ulong_ty; nc_sym->kind = WASMICC_CXSYM_LOCAL;
        raw_sym->name = cx_fmt_temp_name(p, "_raw", p->temp_counter++);
        raw_sym->mangled_name = raw_sym->name; raw_sym->type = void_pt; raw_sym->kind = WASMICC_CXSYM_LOCAL;
        np_sym->name = cx_fmt_temp_name(p, "_np", p->temp_counter++);
        np_sym->mangled_name = np_sym->name; np_sym->type = ptr_ty; np_sym->kind = WASMICC_CXSYM_LOCAL;

        vd_n = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
        vd_n->as.var_decl.sym = nc_sym;
        vd_n->as.var_decl.init = cx_make_cast(p, ulong_ty, cx_decay(p, cnt_e), sp);
        cx_append_stmt(p, &stmts, &scnt, &scap, vd_n);

        n_id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        n_id->as.ident.sym = nc_sym; n_id->type = ulong_ty;
        esz_lit = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        esz_lit->as.int_lit.val = (int64_t)esz; esz_lit->type = ulong_ty;
        bsz = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
        bsz->as.binary.op = WASMICC_CBIN_MUL; bsz->as.binary.lhs = n_id; bsz->as.binary.rhs = esz_lit; bsz->type = ulong_ty;
        if (has_d) {
            wasmicc_cx_expr *hdr = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
            wasmicc_cx_expr *add = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            hdr->as.int_lit.val = 8; hdr->type = ulong_ty;
            add->as.binary.op = WASMICC_CBIN_ADD; add->as.binary.lhs = bsz; add->as.binary.rhs = hdr; add->type = ulong_ty;
            bsz = add;
        }
        if (place != NULL) {
            alloc_e = cx_make_cast(p, void_pt, place, sp);
        } else {
            wasmicc_cx_expr **aa = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_expr *));
            aa[0] = bsz;
            alloc_e = cx_make_call_expr(p, cx_get_rt_alloc(p, 1), aa, 1u, sp);
        }
        vd_r = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
        vd_r->as.var_decl.sym = raw_sym;
        vd_r->as.var_decl.init = alloc_e;
        cx_append_stmt(p, &stmts, &scnt, &scap, vd_r);

        raw_id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        raw_id->as.ident.sym = raw_sym; raw_id->type = void_pt;
        if (has_d) {
            const wasmicc_cx_type *char_pt = wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_CHAR));
            const wasmicc_cx_type *ul_pt = wasmicc_cx_type_ptr(p->arena, ulong_ty);
            wasmicc_cx_expr *deref_c = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            wasmicc_cx_expr *st_c = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            wasmicc_cx_stmt *st_s = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
            wasmicc_cx_expr *eight = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
            wasmicc_cx_expr *cadd = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            deref_c->as.unary.op = WASMICC_CUNOP_DEREF;
            deref_c->as.unary.operand = cx_make_cast(p, ul_pt, raw_id, sp);
            deref_c->type = ulong_ty;
            st_c->as.binary.op = WASMICC_CBIN_ASSIGN; st_c->as.binary.lhs = deref_c; st_c->as.binary.rhs = n_id; st_c->type = ulong_ty;
            st_s->as.expr_stmt.expr = st_c;
            cx_append_stmt(p, &stmts, &scnt, &scap, st_s);
            eight->as.int_lit.val = 8; eight->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
            cadd->as.binary.op = WASMICC_CBIN_ADD;
            cadd->as.binary.lhs = cx_make_cast(p, char_pt, raw_id, sp);
            cadd->as.binary.rhs = eight;
            cadd->type = char_pt;
            p_init = cx_make_cast(p, ptr_ty, cadd, sp);
        } else {
            p_init = cx_make_cast(p, ptr_ty, raw_id, sp);
        }
        vd_p = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
        vd_p->as.var_decl.sym = np_sym;
        vd_p->as.var_decl.init = p_init;
        cx_append_stmt(p, &stmts, &scnt, &scap, vd_p);
        np_id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        np_id->as.ident.sym = np_sym; np_id->type = ptr_ty;

        if (acnt > 0u && ety != NULL) {
            size_t ak;
            for (ak = 0u; ak < acnt; ++ak) {
                wasmicc_cx_expr *idx_e = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                wasmicc_cx_expr *elem = cx_alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
                idx_e->as.int_lit.val = (int64_t)ak;
                idx_e->type = ulong_ty;
                elem->as.index_op.base = np_id;
                elem->as.index_op.index = idx_e;
                elem->type = ety;
                if ((ety->kind == WASMICC_CX_STRUCT || ety->kind == WASMICC_CX_UNION) &&
                    ety->cls != NULL && (ety->cls->has_user_ctor || ety->cls->def_ctor_sym != NULL)) {
                    wasmicc_cx_stmt *is = cx_emit_object_init_stmts(p, cx_make_addr_of(p, elem, sp), ety, &args[ak], 1u, sp);
                    if (is != NULL) cx_append_stmt(p, &stmts, &scnt, &scap, is);
                } else {
                    wasmicc_cx_expr *asn = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
                    wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
                    asn->as.binary.op = WASMICC_CBIN_ASSIGN;
                    asn->as.binary.lhs = elem;
                    asn->as.binary.rhs = cx_coerce_for_target(p, ety, args[ak], args[ak]->span);
                    asn->type = ety;
                    es->as.expr_stmt.expr = asn;
                    cx_append_stmt(p, &stmts, &scnt, &scap, es);
                }
            }
        }
        if (ety != NULL && (ety->kind == WASMICC_CX_STRUCT || ety->kind == WASMICC_CX_UNION) &&
            ety->cls != NULL && (ety->cls->has_user_ctor || ety->cls->def_ctor_sym != NULL)) {
            wasmicc_cx_sym *ni_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
            wasmicc_cx_stmt *for_s = cx_alloc_stmt(p, WASMICC_CXSTMT_FOR, sp);
            wasmicc_cx_stmt *ivd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
            wasmicc_cx_expr *zero = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
            wasmicc_cx_expr *ni_id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
            wasmicc_cx_expr *cond = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            wasmicc_cx_expr *step = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            wasmicc_cx_expr *elem = cx_alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
            ni_sym->name = cx_fmt_temp_name(p, "_ni", p->temp_counter++);
            ni_sym->mangled_name = ni_sym->name; ni_sym->type = ulong_ty; ni_sym->kind = WASMICC_CXSYM_LOCAL;
            zero->as.int_lit.val = (int64_t)acnt; zero->type = ulong_ty;
            ivd->as.var_decl.sym = ni_sym; ivd->as.var_decl.init = zero;
            ni_id->as.ident.sym = ni_sym; ni_id->type = ulong_ty;
            cond->as.binary.op = WASMICC_CBIN_LT; cond->as.binary.lhs = ni_id; cond->as.binary.rhs = n_id;
            cond->type = wasmicc_cx_type_prim(WASMICC_CX_BOOL);
            step->as.unary.op = WASMICC_CUNOP_PRE_INC; step->as.unary.operand = ni_id; step->type = ulong_ty;
            elem->as.index_op.base = np_id; elem->as.index_op.index = ni_id; elem->type = ety;
            for_s->as.for_stmt.init = ivd;
            for_s->as.for_stmt.cond = cond;
            for_s->as.for_stmt.step = step;
            for_s->as.for_stmt.body = cx_emit_object_init_stmts(p, cx_make_addr_of(p, elem, sp), ety, NULL, 0u, sp);
            if (for_s->as.for_stmt.body != NULL) cx_append_stmt(p, &stmts, &scnt, &scap, for_s);
        } else if (has_init && ety != NULL && ety->kind != WASMICC_CX_STRUCT && ety->kind != WASMICC_CX_UNION) {
            wasmicc_cx_sym *ni_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
            wasmicc_cx_stmt *for_s = cx_alloc_stmt(p, WASMICC_CXSTMT_FOR, sp);
            wasmicc_cx_stmt *ivd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
            wasmicc_cx_expr *zero = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
            wasmicc_cx_expr *ni_id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
            wasmicc_cx_expr *cond = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            wasmicc_cx_expr *step = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            wasmicc_cx_expr *elem = cx_alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
            wasmicc_cx_expr *zv = cx_make_cast(p, ety, cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp), sp);
            wasmicc_cx_expr *asn = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
            ni_sym->name = cx_fmt_temp_name(p, "_ni", p->temp_counter++);
            ni_sym->mangled_name = ni_sym->name; ni_sym->type = ulong_ty; ni_sym->kind = WASMICC_CXSYM_LOCAL;
            zero->as.int_lit.val = (int64_t)acnt; zero->type = ulong_ty;
            ivd->as.var_decl.sym = ni_sym; ivd->as.var_decl.init = zero;
            ni_id->as.ident.sym = ni_sym; ni_id->type = ulong_ty;
            cond->as.binary.op = WASMICC_CBIN_LT; cond->as.binary.lhs = ni_id; cond->as.binary.rhs = n_id;
            cond->type = wasmicc_cx_type_prim(WASMICC_CX_BOOL);
            step->as.unary.op = WASMICC_CUNOP_PRE_INC; step->as.unary.operand = ni_id; step->type = ulong_ty;
            elem->as.index_op.base = np_id; elem->as.index_op.index = ni_id; elem->type = ety;
            asn->as.binary.op = WASMICC_CBIN_ASSIGN; asn->as.binary.lhs = elem; asn->as.binary.rhs = zv; asn->type = ety;
            es->as.expr_stmt.expr = asn;
            for_s->as.for_stmt.init = ivd; for_s->as.for_stmt.cond = cond; for_s->as.for_stmt.step = step; for_s->as.for_stmt.body = es;
            cx_append_stmt(p, &stmts, &scnt, &scap, for_s);
        }
        se = cx_alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
        se->as.stmt_expr.stmts = stmts; se->as.stmt_expr.count = scnt;
        se->as.stmt_expr.value = np_id; se->type = ptr_ty;
        return se;
    }

    {
        wasmicc_cx_sym *np_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        wasmicc_cx_stmt *vd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
        wasmicc_cx_expr *alloc_e, *np_id, *se;
        np_sym->name = cx_fmt_temp_name(p, "_np", p->temp_counter++);
        np_sym->mangled_name = np_sym->name; np_sym->type = ptr_ty; np_sym->kind = WASMICC_CXSYM_LOCAL;
        if (place != NULL) {
            alloc_e = cx_make_cast(p, ptr_ty, place, sp);
        } else {
            wasmicc_cx_expr **aa = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_expr *));
            aa[0] = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
            aa[0]->as.int_lit.val = (int64_t)esz; aa[0]->type = ulong_ty;
            alloc_e = cx_make_cast(p, ptr_ty, cx_make_call_expr(p, cx_get_rt_alloc(p, 0), aa, 1u, sp), sp);
        }
        vd->as.var_decl.sym = np_sym;
        vd->as.var_decl.init = alloc_e;
        cx_append_stmt(p, &stmts, &scnt, &scap, vd);
        np_id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        np_id->as.ident.sym = np_sym; np_id->type = ptr_ty;

        if (ety != NULL && (ety->kind == WASMICC_CX_STRUCT || ety->kind == WASMICC_CX_UNION) &&
            ety->cls != NULL && (ety->cls->has_user_ctor || ety->cls->def_ctor_sym != NULL)) {
            wasmicc_cx_stmt *is = cx_emit_object_init_stmts(p, np_id, ety, args, acnt, sp);
            if (is != NULL) cx_append_stmt(p, &stmts, &scnt, &scap, is);
        } else if (has_init && acnt >= 1u) {
            wasmicc_cx_expr *dr = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            wasmicc_cx_expr *asn = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
            dr->as.unary.op = WASMICC_CUNOP_DEREF; dr->as.unary.operand = np_id; dr->type = ety;
            asn->as.binary.op = WASMICC_CBIN_ASSIGN; asn->as.binary.lhs = dr; asn->as.binary.rhs = cx_decay(p, args[0]); asn->type = ety;
            es->as.expr_stmt.expr = asn;
            cx_append_stmt(p, &stmts, &scnt, &scap, es);
        }
        se = cx_alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
        se->as.stmt_expr.stmts = stmts; se->as.stmt_expr.count = scnt;
        se->as.stmt_expr.value = np_id; se->type = ptr_ty;
        return se;
    }
}

static wasmicc_cx_expr *parse_delete_expr(cx_parser *p, wasmicc_span sp)
{
    int is_arr = 0;
    wasmicc_cx_expr *ptr_e;
    const wasmicc_cx_type *ptr_ty, *elem_ty;
    const wasmicc_cx_type *void_pt = wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID));
    wasmicc_cx_sym *dp_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    wasmicc_cx_stmt **stmts = NULL, **if_stmts = NULL;
    size_t scnt = 0u, scap = 0u, icnt = 0u, icap = 0u;
    wasmicc_cx_stmt *vd, *if_s, *blk;
    wasmicc_cx_expr *dp_id, *null_c, *cond, *se;

    if (cx_match_punct(p, WASMICC_CPPPUNCT_LBRACKET)) {
        is_arr = 1;
        cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACKET, "expected ']'", "insert ']'");
    }
    ptr_e = cx_decay(p, parse_cast(p));
    ptr_ty = ptr_e->type != NULL ? ptr_e->type : void_pt;
    elem_ty = (ptr_ty->kind == WASMICC_CX_PTR && ptr_ty->pointee != NULL)
        ? ptr_ty->pointee : wasmicc_cx_type_prim(WASMICC_CX_VOID);

    dp_sym->name = cx_fmt_temp_name(p, "_dp", p->temp_counter++);
    dp_sym->mangled_name = dp_sym->name; dp_sym->type = ptr_ty; dp_sym->kind = WASMICC_CXSYM_LOCAL;
    vd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
    vd->as.var_decl.sym = dp_sym; vd->as.var_decl.init = ptr_e;
    cx_append_stmt(p, &stmts, &scnt, &scap, vd);

    dp_id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    dp_id->as.ident.sym = dp_sym; dp_id->type = ptr_ty;
    null_c = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
    null_c->as.int_lit.val = 0; null_c->type = ptr_ty;
    cond = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
    cond->as.binary.op = WASMICC_CBIN_NE; cond->as.binary.lhs = dp_id; cond->as.binary.rhs = null_c;
    cond->type = wasmicc_cx_type_prim(WASMICC_CX_BOOL);

    if (is_arr && wasmicc_cx_type_has_dtor(elem_ty)) {
        const wasmicc_cx_type *char_pt = wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_CHAR));
        const wasmicc_cx_type *long_ty = wasmicc_cx_type_prim(WASMICC_CX_LONG);
        const wasmicc_cx_type *ul_ty = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
        wasmicc_cx_sym *raw_s = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        wasmicc_cx_sym *cnt_s = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        wasmicc_cx_sym *idx_s = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        wasmicc_cx_stmt *vd_raw, *vd_cnt, *for_s, *ivd, *free_s;
        wasmicc_cx_expr *eight = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        wasmicc_cx_expr *rsub = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
        wasmicc_cx_expr *raw_id, *ldr, *cnt_id, *one, *idx_init, *idx_id, *zero, *fcond, *step, *elem, **fa;
        raw_s->name = cx_fmt_temp_name(p, "_draw", p->temp_counter++);
        raw_s->mangled_name = raw_s->name; raw_s->type = char_pt; raw_s->kind = WASMICC_CXSYM_LOCAL;
        cnt_s->name = cx_fmt_temp_name(p, "_dc", p->temp_counter++);
        cnt_s->mangled_name = cnt_s->name; cnt_s->type = ul_ty; cnt_s->kind = WASMICC_CXSYM_LOCAL;
        idx_s->name = cx_fmt_temp_name(p, "_di", p->temp_counter++);
        idx_s->mangled_name = idx_s->name; idx_s->type = long_ty; idx_s->kind = WASMICC_CXSYM_LOCAL;
        eight->as.int_lit.val = 8; eight->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
        rsub->as.binary.op = WASMICC_CBIN_SUB; rsub->as.binary.lhs = cx_make_cast(p, char_pt, dp_id, sp); rsub->as.binary.rhs = eight; rsub->type = char_pt;
        vd_raw = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
        vd_raw->as.var_decl.sym = raw_s; vd_raw->as.var_decl.init = rsub;
        cx_append_stmt(p, &if_stmts, &icnt, &icap, vd_raw);

        raw_id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        raw_id->as.ident.sym = raw_s; raw_id->type = char_pt;
        ldr = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
        ldr->as.unary.op = WASMICC_CUNOP_DEREF;
        ldr->as.unary.operand = cx_make_cast(p, wasmicc_cx_type_ptr(p->arena, ul_ty), raw_id, sp);
        ldr->type = ul_ty;
        vd_cnt = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
        vd_cnt->as.var_decl.sym = cnt_s; vd_cnt->as.var_decl.init = ldr;
        cx_append_stmt(p, &if_stmts, &icnt, &icap, vd_cnt);

        cnt_id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        cnt_id->as.ident.sym = cnt_s; cnt_id->type = ul_ty;
        one = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        one->as.int_lit.val = 1; one->type = long_ty;
        idx_init = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
        idx_init->as.binary.op = WASMICC_CBIN_SUB; idx_init->as.binary.lhs = cx_make_cast(p, long_ty, cnt_id, sp); idx_init->as.binary.rhs = one; idx_init->type = long_ty;
        ivd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
        ivd->as.var_decl.sym = idx_s; ivd->as.var_decl.init = idx_init;
        idx_id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        idx_id->as.ident.sym = idx_s; idx_id->type = long_ty;
        zero = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        zero->as.int_lit.val = 0; zero->type = long_ty;
        fcond = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
        fcond->as.binary.op = WASMICC_CBIN_GE; fcond->as.binary.lhs = idx_id; fcond->as.binary.rhs = zero;
        fcond->type = wasmicc_cx_type_prim(WASMICC_CX_BOOL);
        step = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
        step->as.unary.op = WASMICC_CUNOP_POST_DEC; step->as.unary.operand = idx_id; step->type = long_ty;
        elem = cx_alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
        elem->as.index_op.base = dp_id; elem->as.index_op.index = idx_id; elem->type = elem_ty;
        for_s = cx_alloc_stmt(p, WASMICC_CXSTMT_FOR, sp);
        for_s->as.for_stmt.init = ivd; for_s->as.for_stmt.cond = fcond; for_s->as.for_stmt.step = step;
        for_s->as.for_stmt.body = cx_emit_dtor_call_stmt(p, cx_make_addr_of(p, elem, sp), elem_ty, sp);
        cx_append_stmt(p, &if_stmts, &icnt, &icap, for_s);

        fa = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_expr *));
        fa[0] = cx_make_cast(p, void_pt, raw_id, sp);
        free_s = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
        free_s->as.expr_stmt.expr = cx_make_call_expr(p, cx_get_rt_free(p, 1), fa, 1u, sp);
        cx_append_stmt(p, &if_stmts, &icnt, &icap, free_s);
    } else {
        wasmicc_cx_expr **fa = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_expr *));
        wasmicc_cx_stmt *free_s;
        if (!is_arr && wasmicc_cx_type_has_dtor(elem_ty)) {
            const wasmicc_cx_type *uelem = (elem_ty->unqual_self != NULL) ? elem_ty->unqual_self : elem_ty;
            if (uelem->cls != NULL && uelem->cls->dtor_sym != NULL &&
                uelem->cls->dtor_sym->is_virtual && uelem->cls->dtor_sym->vslot >= 0) {
                wasmicc_cx_expr **va = (wasmicc_cx_expr **)wasmicc_arena_alloc(
                    p->arena, sizeof(wasmicc_cx_expr *));
                wasmicc_cx_stmt *vs = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
                va[0] = dp_id;
                vs->as.expr_stmt.expr = cx_emit_virtual_call_expr(
                    p, uelem->cls->dtor_sym->vslot, uelem->cls->dtor_sym->type, va, 1u, sp);
                cx_append_stmt(p, &if_stmts, &icnt, &icap, vs);
            } else {
                wasmicc_cx_stmt *ds = cx_emit_dtor_call_stmt(p, dp_id, elem_ty, sp);
                if (ds != NULL) cx_append_stmt(p, &if_stmts, &icnt, &icap, ds);
            }
        }
        fa[0] = cx_make_cast(p, void_pt, dp_id, sp);
        free_s = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
        free_s->as.expr_stmt.expr = cx_make_call_expr(p, cx_get_rt_free(p, is_arr), fa, 1u, sp);
        cx_append_stmt(p, &if_stmts, &icnt, &icap, free_s);
    }

    blk = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
    blk->as.block.stmts = if_stmts; blk->as.block.count = icnt;
    if_s = cx_alloc_stmt(p, WASMICC_CXSTMT_IF, sp);
    if_s->as.if_stmt.cond = cond; if_s->as.if_stmt.then_branch = blk;
    cx_append_stmt(p, &stmts, &scnt, &scap, if_s);

    se = cx_alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
    se->as.stmt_expr.stmts = stmts; se->as.stmt_expr.count = scnt;
    se->as.stmt_expr.value = NULL;
    se->type = wasmicc_cx_type_prim(WASMICC_CX_VOID);
    return se;
}

static wasmicc_cx_expr *parse_unary(cx_parser *p)
{
    const wasmicc_tok *t = cx_peek(p);
    wasmicc_span sp = t->span;
    if (cx_match_kw(p, WASMICC_CPPKW_NEW)) {
        return parse_new_expr(p, sp);
    }
    if (cx_match_kw(p, WASMICC_CPPKW_DELETE)) {
        return parse_delete_expr(p, sp);
    }
    if (cx_match_punct(p, WASMICC_CPPPUNCT_INC) || cx_match_punct(p, WASMICC_CPPPUNCT_DEC)) {
        int is_inc = (t->subkind == WASMICC_CPPPUNCT_INC);
        wasmicc_cx_expr *opnd = parse_unary(p);
        if (opnd->type != NULL && (opnd->type->kind == WASMICC_CX_STRUCT || opnd->type->kind == WASMICC_CX_UNION)) {
            wasmicc_cx_expr *res = cx_try_overloaded_op(p, is_inc ? "operator++" : "operator--", &opnd, 1u, sp);
            if (res != NULL) return res;
        }
        {
            wasmicc_cx_expr *n = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            n->as.unary.operand = opnd;
            n->as.unary.op = is_inc ? WASMICC_CUNOP_PRE_INC : WASMICC_CUNOP_PRE_DEC;
            n->type = opnd->type;
            return n;
        }
    }
    if (cx_match_punct(p, WASMICC_CPPPUNCT_AMP)) {
        if (cx_peek(p)->kind == WASMICC_TOK_IDENT &&
            cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
            cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_COLONCOLON) {
            const wasmicc_cx_type *rec = cx_lookup_tag(p, cx_peek(p)->text);
            if (rec == NULL) {
                wasmicc_cx_sym *ts = cx_lookup_sym(p, cx_peek(p)->text);
                if (ts != NULL && ts->kind == WASMICC_CXSYM_TYPEDEF) rec = ts->type;
            }
            if (rec != NULL && rec->unqual_self != NULL) rec = rec->unqual_self;
            if (rec != NULL && rec->cls != NULL &&
                (cx_peek_n(p, 2u)->kind == WASMICC_TOK_IDENT ||
                 (cx_peek_n(p, 2u)->kind == WASMICC_TOK_KEYWORD &&
                  cx_peek_n(p, 2u)->subkind == WASMICC_CPPKW_OPERATOR))) {
                const char *mname;
                const wasmicc_cx_type *owner = rec;
                wasmicc_cx_access comb = WASMICC_CXACC_PUBLIC;
                const wasmicc_cx_member *cm;
                cx_advance(p); /* Class */
                cx_advance(p); /* :: */
                mname = cx_match_kw(p, WASMICC_CPPKW_OPERATOR) ? cx_parse_operator_name(p) : cx_advance(p)->text;
                cm = cx_find_member_in_hierarchy(rec, mname, -1, &owner, &comb);
                if (cm != NULL) {
                    cx_check_member_access_combined(p, owner, cm, comb, sp);
                    if (cm->kind == WASMICC_CXMEM_FIELD) {
                        uint32_t off = cx_compute_member_offset_in_class(rec, mname);
                        wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                        e->as.int_lit.val = (int64_t)(off + 1u);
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
                            m_fty = wasmicc_cx_type_qual(p->arena, m_fty, 1, 0);
                        }
                        oe->as.overload_set.syms = mc;
                        oe->as.overload_set.count = mcnt;
                        oe->as.overload_set.is_addr_of_member = 1;
                        oe->as.overload_set.owner_class = rec;
                        oe->type = wasmicc_cx_type_memptr(p->arena, rec, m_fty);
                        return oe;
                    }
                    if ((cm->kind == WASMICC_CXMEM_STATIC_VAR ||
                         (cm->kind == WASMICC_CXMEM_METHOD && cm->is_static)) &&
                        cm->sym != NULL) {
                        wasmicc_cx_expr *id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                        wasmicc_cx_expr *n = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
                        id->as.ident.sym = cm->sym;
                        id->type = cm->sym->type;
                        n->as.unary.operand = id;
                        n->as.unary.op = WASMICC_CUNOP_ADDR;
                        n->type = wasmicc_cx_type_ptr(p->arena, cm->sym->type);
                        return n;
                    }
                }
            }
        }
        {
            wasmicc_cx_expr *opnd = parse_cast(p);
            if (opnd->kind == WASMICC_CXEXPR_OVERLOAD_SET) return opnd;
            {
                wasmicc_cx_expr *n = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
                n->as.unary.operand = opnd;
                n->as.unary.op = WASMICC_CUNOP_ADDR;
                n->type = wasmicc_cx_type_ptr(p->arena, opnd->type);
                return n;
            }
        }
    }
    if (cx_match_punct(p, WASMICC_CPPPUNCT_STAR)) {
        wasmicc_cx_expr *opnd = parse_cast(p);
        if (opnd->type != NULL && (opnd->type->kind == WASMICC_CX_STRUCT || opnd->type->kind == WASMICC_CX_UNION)) {
            wasmicc_cx_expr *res = cx_try_overloaded_op(p, "operator*", &opnd, 1u, sp);
            if (res != NULL) return res;
        }
        {
            wasmicc_cx_expr *n = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            const wasmicc_cx_type *pt;
            n->as.unary.operand = cx_decay(p, opnd);
            n->as.unary.op = WASMICC_CUNOP_DEREF;
            pt = n->as.unary.operand->type;
            n->type = (pt != NULL && pt->kind == WASMICC_CX_PTR && pt->pointee != NULL)
                ? pt->pointee : wasmicc_cx_type_prim(WASMICC_CX_INT);
            return n;
        }
    }
    if (cx_match_punct(p, WASMICC_CPPPUNCT_PLUS) || cx_match_punct(p, WASMICC_CPPPUNCT_MINUS)) {
        int is_neg = (t->subkind == WASMICC_CPPPUNCT_MINUS);
        wasmicc_cx_expr *opnd = parse_cast(p);
        if (opnd->type != NULL && (opnd->type->kind == WASMICC_CX_STRUCT || opnd->type->kind == WASMICC_CX_UNION)) {
            wasmicc_cx_expr *res = cx_try_overloaded_op(p, is_neg ? "operator-" : "operator+", &opnd, 1u, sp);
            if (res != NULL) return res;
        }
        {
            wasmicc_cx_expr *n = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            n->as.unary.operand = opnd;
            n->as.unary.op = is_neg ? WASMICC_CUNOP_NEG : WASMICC_CUNOP_POS;
            n->type = wasmicc_cx_type_promote(opnd->type);
            return n;
        }
    }
    if (cx_match_punct(p, WASMICC_CPPPUNCT_TILDE) || cx_match_kw(p, WASMICC_CPPKW_ALT_COMPL)) {
        wasmicc_cx_expr *opnd = parse_cast(p);
        if (opnd->type != NULL && (opnd->type->kind == WASMICC_CX_STRUCT || opnd->type->kind == WASMICC_CX_UNION)) {
            wasmicc_cx_expr *res = cx_try_overloaded_op(p, "operator~", &opnd, 1u, sp);
            if (res != NULL) return res;
        }
        {
            wasmicc_cx_expr *n = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            n->as.unary.operand = opnd;
            n->as.unary.op = WASMICC_CUNOP_BITNOT;
            n->type = wasmicc_cx_type_promote(opnd->type);
            return n;
        }
    }
    if (cx_match_punct(p, WASMICC_CPPPUNCT_BANG) || cx_match_kw(p, WASMICC_CPPKW_ALT_NOT)) {
        wasmicc_cx_expr *opnd = parse_cast(p);
        if (opnd->type != NULL && (opnd->type->kind == WASMICC_CX_STRUCT || opnd->type->kind == WASMICC_CX_UNION)) {
            wasmicc_cx_expr *res = cx_try_overloaded_op(p, "operator!", &opnd, 1u, sp);
            if (res != NULL) return res;
            opnd = cx_coerce_contextual_bool(p, opnd, sp);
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
        if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN) && is_type_start_at(p, 1u)) {
            wasmicc_cx_expr *n = cx_alloc_expr(p, WASMICC_CXEXPR_SIZEOF_TYPE, sp);
            cx_advance(p);
            n->as.sizeof_op.target_type = cx_parse_typename(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            n->type = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
            return n;
        } else {
            wasmicc_cx_expr *n = cx_alloc_expr(p, WASMICC_CXEXPR_SIZEOF_EXPR, sp);
            n->as.sizeof_op.expr = parse_unary(p);
            n->type = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
            return n;
        }
    }
    return parse_postfix(p);
}

static wasmicc_cx_expr *parse_cast(cx_parser *p)
{
    if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN) && is_type_start_at(p, 1u)) {
        wasmicc_span sp = cx_peek(p)->span;
        size_t saved_pos = p->pos;
        int saved_errs = p->error_count;
        int saved_panic = p->panic;
        wasmicc_diag_list *saved_diags = p->diags;
        const wasmicc_cx_type *ty;
        p->diags = NULL;
        cx_advance(p);
        ty = cx_parse_typename(p);
        if (!p->panic && cx_match_punct(p, WASMICC_CPPPUNCT_RPAREN)) {
            p->diags = saved_diags;
            return cx_make_cast(p, ty, parse_cast(p), sp);
        }
        p->pos = saved_pos;
        p->error_count = saved_errs;
        p->panic = saved_panic;
        p->diags = saved_diags;
    }
    return parse_unary(p);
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
        l = cx_decay(p, l);
        r = cx_decay(p, r);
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

static wasmicc_cx_expr *parse_pm(cx_parser *p)
{
    wasmicc_cx_expr *lhs = parse_cast(p);
    while (cx_match_punct(p, WASMICC_CPPPUNCT_DOTSTAR) || cx_match_punct(p, WASMICC_CPPPUNCT_ARROWSTAR)) {
        int is_arrow = (cx_peek_n(p, -1)->subkind == WASMICC_CPPPUNCT_ARROWSTAR);
        wasmicc_span sp = cx_peek_n(p, -1)->span;
        wasmicc_cx_expr *rhs = cx_decay(p, parse_cast(p));
        const wasmicc_cx_type *rec = lhs != NULL ? lhs->type : NULL;
        const wasmicc_cx_type *urec = NULL;
        const wasmicc_cx_type *mty = rhs != NULL ? rhs->type : NULL;
        const wasmicc_cx_type *owner;
        wasmicc_cx_expr *base_ptr;
        if (is_arrow && rec != NULL) {
            rec = wasmicc_cx_type_decay(p->arena, rec);
            if (rec->kind == WASMICC_CX_PTR) rec = rec->pointee;
        }
        if (rec != NULL) urec = (rec->unqual_self != NULL) ? rec->unqual_self : rec;
        owner = (mty != NULL && mty->kind == WASMICC_CX_MEMPTR && mty->owner_class != NULL)
            ? mty->owner_class : urec;
        base_ptr = is_arrow ? cx_decay(p, lhs) : cx_make_addr_of(p, lhs, sp);
        if (owner != NULL && urec != NULL && urec != owner && cx_is_derived(urec, owner)) {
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
                lhs = oe;
                continue;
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
                dr->type = pt;
                lhs = dr;
                continue;
            }
        }
        cx_error_always(p, sp, "invalid operands to '.*' / '->*'", NULL);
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

wasmicc_cx_expr *cx_parse_cond(cx_parser *p)
{
    wasmicc_cx_expr *c = parse_bin_prec(p, 1);
    if (cx_match_punct(p, WASMICC_CPPPUNCT_QUESTION)) {
        wasmicc_span sp = cx_peek_n(p, -1)->span;
        wasmicc_cx_expr *th = parse_expr(p);
        wasmicc_cx_expr *el;
        wasmicc_cx_expr *n = cx_alloc_expr(p, WASMICC_CXEXPR_TERNARY, sp);
        cx_expect_punct(p, WASMICC_CPPPUNCT_COLON, "expected ':' in ternary expression", "insert ':'");
        el = cx_parse_cond(p);
        if (cx_is_lvalue_expr(th) && cx_is_lvalue_expr(el) &&
            th->type != NULL && el->type != NULL &&
            !th->type->is_const && !el->type->is_const &&
            wasmicc_cx_type_equal_unqual(th->type, el->type)) {
            const wasmicc_cx_type *pt = wasmicc_cx_type_ptr(p->arena, th->type);
            wasmicc_cx_expr *d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            n->as.ternary.cond = cx_decay(p, cx_coerce_contextual_bool(p, c, sp));
            n->as.ternary.then_expr = cx_make_addr_of(p, th, sp);
            n->as.ternary.else_expr = cx_make_addr_of(p, el, sp);
            n->type = pt;
            d->as.unary.op = WASMICC_CUNOP_DEREF;
            d->as.unary.operand = n;
            d->type = th->type;
            return d;
        }
        th = cx_decay(p, th);
        el = cx_decay(p, el);
        n->as.ternary.cond = cx_decay(p, cx_coerce_contextual_bool(p, c, sp));
        n->as.ternary.then_expr = th;
        n->as.ternary.else_expr = el;
        if (wasmicc_cx_type_is_arith(th->type) && wasmicc_cx_type_is_arith(el->type)) {
            n->type = wasmicc_cx_type_usual_arith(p->arena, th->type, el->type);
        } else if (th->is_null_const && el->type->kind == WASMICC_CX_PTR) {
            n->type = el->type;
        } else {
            n->type = th->type;
        }
        return n;
    }
    return c;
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

static wasmicc_cx_expr *cx_parse_assign(cx_parser *p)
{
    wasmicc_cx_expr *lhs = cx_parse_cond(p);
    wasmicc_c_binop op;
    if (peek_assignop(p, &op)) {
        wasmicc_span sp = cx_peek(p)->span;
        wasmicc_cx_expr *rhs;
        const char *opname = cx_binop_to_opname(op);
        cx_advance(p);
        rhs = cx_parse_assign(p);
        if (rhs != NULL && rhs->kind == WASMICC_CXEXPR_OVERLOAD_SET) {
            rhs = cx_coerce_overload_for_target(p, rhs, lhs->type);
        }
        if (opname != NULL) {
            wasmicc_cx_expr *op_args[2] = { lhs, rhs };
            wasmicc_cx_expr *res = cx_try_overloaded_op(p, opname, op_args, 2u, sp);
            if (res != NULL) return res;
        }
        rhs = cx_decay(p, cx_coerce_for_target(p, lhs->type, rhs, sp));
        if (op == WASMICC_CBIN_ASSIGN) {
            check_assign_types(p, lhs->type, rhs, sp);
        }
        {
            wasmicc_cx_expr *n = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            n->as.binary.op = op;
            n->as.binary.lhs = lhs;
            n->as.binary.rhs = rhs;
            n->type = lhs->type;
            return n;
        }
    }
    return lhs;
}

static wasmicc_cx_expr *parse_expr(cx_parser *p)
{
    wasmicc_cx_expr *e = cx_parse_assign(p);
    while (cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) {
        wasmicc_span sp = cx_peek_n(p, -1)->span;
        wasmicc_cx_expr *rhs = cx_parse_assign(p);
        wasmicc_cx_expr *op_args[2] = { e, rhs };
        wasmicc_cx_expr *res = cx_try_overloaded_op(p, "operator,", op_args, 2u, sp);
        if (res != NULL) { e = res; continue; }
        {
            wasmicc_cx_expr *n = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            n->as.binary.op = WASMICC_CBIN_COMMA;
            n->as.binary.lhs = e;
            n->as.binary.rhs = rhs;
            n->type = rhs->type;
            e = n;
        }
    }
    return e;
}

/* ---------- Initializer Lists ---------- */

wasmicc_cx_expr *cx_parse_initializer(cx_parser *p, const wasmicc_cx_type **io_type)
{
    const wasmicc_cx_type *ty = *io_type;
    if (cx_match_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        wasmicc_span sp = cx_peek_n(p, -1)->span;
        const wasmicc_cx_type *il_elem = NULL;
        wasmicc_cx_expr *e;
        wasmicc_cx_init_item *items = NULL;
        size_t icnt = 0u, icap = 0u;
        size_t idx = 0u;

        if (cx_is_init_list_type(ty, &il_elem)) {
            wasmicc_cx_expr **elems = NULL;
            size_t ecnt = 0u, ecap = 0u;
            while (!cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_RBRACE)) {
                wasmicc_cx_expr *v = cx_parse_assign(p);
                if (ecnt == ecap) {
                    size_t nc = ecap == 0u ? 4u : ecap * 2u;
                    wasmicc_cx_expr **ne = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_expr *));
                    if (ecnt > 0u) memcpy(ne, elems, ecnt * sizeof(wasmicc_cx_expr *));
                    elems = ne; ecap = nc;
                }
                elems[ecnt++] = v;
                if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
            }
            cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACE, "expected '}'", "insert '}'");
            return cx_build_initializer_list_expr(p, ty, il_elem, elems, ecnt, sp);
        }

        e = cx_alloc_expr(p, WASMICC_CXEXPR_INIT_LIST, sp);

        while (!cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_RBRACE)) {
            const wasmicc_cx_type *elem_ty = ty;
            uint32_t off = 0u;
            const wasmicc_c_field *fld = NULL;
            wasmicc_cx_expr *val;

            if (ty != NULL && ty->kind == WASMICC_CX_ARRAY) {
                elem_ty = ty->elem;
                if (elem_ty != NULL && elem_ty->c_type != NULL) {
                    off = (uint32_t)(idx * elem_ty->c_type->size);
                }
            } else if (ty != NULL && (ty->kind == WASMICC_CX_STRUCT || ty->kind == WASMICC_CX_UNION)) {
                if (ty->c_type != NULL && idx < ty->c_type->field_count && idx < ty->field_count) {
                    fld = &ty->c_type->fields[idx];
                    off = fld->offset;
                    elem_ty = ty->field_types[idx];
                }
            }
            if (elem_ty != NULL && elem_ty->kind == WASMICC_CX_ARRAY && elem_ty->array_len > 0u &&
                !cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE) && cx_peek(p)->kind != WASMICC_TOK_STR_LIT) {
                uint32_t k;
                uint32_t esz = (elem_ty->elem != NULL && elem_ty->elem->c_type != NULL &&
                                elem_ty->elem->c_type->size > 0u) ? elem_ty->elem->c_type->size : 1u;
                for (k = 0u; k < elem_ty->array_len && !cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_RBRACE); ++k) {
                    const wasmicc_cx_type *sub_ty = elem_ty->elem;
                    wasmicc_cx_expr *sv = cx_parse_initializer(p, &sub_ty);
                    append_agg_init_item(p, &items, &icnt, &icap, off + k * esz, NULL, sub_ty, sv);
                    if (k + 1u < elem_ty->array_len && !cx_at_punct(p, WASMICC_CPPPUNCT_RBRACE)) {
                        if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
                    }
                }
                idx++;
                if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
                continue;
            }
            val = cx_parse_initializer(p, &elem_ty);
            if (elem_ty != NULL && wasmicc_cx_type_is_ref(elem_ty) && val != NULL) {
                val = cx_bind_ref_arg(p, elem_ty, val, val->span);
            }
            append_agg_init_item(p, &items, &icnt, &icap, off, fld, elem_ty, val);
            idx++;
            if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
        }
        cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACE, "expected '}'", "insert '}'");
        if (ty != NULL && ty->kind == WASMICC_CX_ARRAY && ty->array_len == 0u) {
            ty = wasmicc_cx_type_array(p->arena, ty->elem, (uint32_t)(idx > 0u ? idx : 1u));
            *io_type = ty;
        }
        if (ty != NULL && wasmicc_cx_type_is_scalar(ty)) {
            if (icnt == 0u) return cx_make_cast(p, ty, cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp), sp);
            return items[0].value != NULL ? cx_coerce_for_target(p, ty, items[0].value, sp)
                                          : cx_make_cast(p, ty, cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp), sp);
        }
        if (ty != NULL && ty->kind == WASMICC_CX_STRUCT && ty->cls != NULL && !ty->cls->has_user_ctor &&
            ty->c_type != NULL && idx < ty->field_count && idx < ty->c_type->field_count) {
            for (; idx < ty->field_count && idx < ty->c_type->field_count; ++idx) {
                const wasmicc_c_field *fld = &ty->c_type->fields[idx];
                const wasmicc_cx_type *elem_ty = ty->field_types[idx];
                const wasmicc_cx_member *fm = NULL;
                size_t mi, fi = 0u;
                for (mi = 0u; mi < ty->cls->member_count; ++mi) {
                    const wasmicc_cx_member *cand = &ty->cls->members[mi];
                    if (cand->kind == WASMICC_CXMEM_FIELD && cand->owner_class == NULL) {
                        if (fi == idx) { fm = cand; break; }
                        fi++;
                    }
                }
                if (fm != NULL && fm->default_init != NULL) {
                    wasmicc_cx_expr *val = fm->default_init;
                    if (val->kind == WASMICC_CXEXPR_BRACED_INIT) {
                        val = cx_materialize_braced_arg(p, val, elem_ty);
                    } else if (elem_ty != NULL) {
                        val = cx_coerce_for_target(p, elem_ty, cx_decay(p, val), val->span);
                    }
                    append_agg_init_item(p, &items, &icnt, &icap, fld->offset, fld, elem_ty, val);
                }
            }
        }
        e->as.init_list.items = items;
        e->as.init_list.item_count = icnt;
        e->type = ty;
        return e;
    }

    {
        wasmicc_cx_expr *val = cx_parse_assign(p);
        if (ty != NULL && wasmicc_cx_type_is_ref(ty)) {
            return val;
        }
        if (ty != NULL && ty->kind == WASMICC_CX_ARRAY && val->kind == WASMICC_CXEXPR_STR_LIT) {
            if (ty->array_len == 0u && val->type != NULL && val->type->kind == WASMICC_CX_ARRAY) {
                *io_type = wasmicc_cx_type_array(p->arena, ty->elem, val->type->array_len);
            }
            return val;
        }
        val = cx_decay(p, val);
        if (ty != NULL) check_assign_types(p, ty, val, val->span);
        return val;
    }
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
        cx_error_at(p, cx_peek(p)->span, "expected namespace name", NULL);
        return NULL;
    }
    {
        const char *seg = cx_advance(p)->text;
        cur = cur == NULL ? cx_lookup_ns_unqual(p, seg) : cx_find_child_ns(cur, seg, 1, 0);
    }
    while (cur != NULL && cx_match_punct(p, WASMICC_CPPPUNCT_COLONCOLON)) {
        if (cx_peek(p)->kind != WASMICC_TOK_IDENT) {
            cx_error_at(p, cx_peek(p)->span, "expected namespace name", NULL);
            return NULL;
        }
        cur = cx_find_child_ns(cur, cx_advance(p)->text, 1, 0);
    }
    if (cur == NULL) {
        cx_error_at(p, cx_peek(p)->span, "unknown namespace", NULL);
    }
    return cur;
}

static void parse_using(cx_parser *p)
{
    wasmicc_span sp = cx_advance(p)->span; /* 'using' */
    if (cx_match_kw(p, WASMICC_CPPKW_NAMESPACE)) {
        cx_namespace *target = parse_ns_path(p);
        if (target != NULL) cx_scope_add_using_ns(p, p->scope, target);
        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after using-directive", "insert ';'");
        return;
    }
    if (cx_peek(p)->kind == WASMICC_TOK_IDENT && cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
        cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_ASSIGN) {
        const char *aname = cx_advance(p)->text;
        const wasmicc_cx_type *ty;
        cx_advance(p); /* '=' */
        ty = cx_parse_typename(p);
        cx_insert_sym(p, aname, ty, WASMICC_CXSYM_TYPEDEF, sp);
        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after type alias", "insert ';'");
        return;
    }
    {
        wasmicc_cx_sym *qsym = NULL;
        const wasmicc_cx_type *qet = NULL;
        int64_t qev = 0;
        int qiev = 0;
        size_t qend = 0u;
        if (cx_resolve_qualified_at(p, p->pos, &qend, &qsym, &qet, &qev, &qiev)) {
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
            cx_error_always(p, sp, "unresolved name in using-declaration", NULL);
            cx_sync_stmt(p);
            return;
        }
    }
    cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after using-declaration", "insert ';'");
}

static void parse_static_assert(cx_parser *p)
{
    wasmicc_span sp = cx_advance(p)->span; /* 'static_assert' */
    wasmicc_cx_expr *ce;
    const char *msg = NULL;
    int64_t val = 0;
    cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '(' after static_assert", "insert '('");
    ce = cx_parse_cond(p);
    if (cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) {
        if (cx_peek(p)->kind == WASMICC_TOK_STR_LIT) {
            wasmicc_cx_expr *me = parse_str_lit(p);
            msg = me->as.str_lit.bytes;
        }
    }
    cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
    cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after static_assert", "insert ';'");
    if (!cx_eval_int(ce, &val)) {
        cx_error_always(p, ce->span, "static_assert condition is not a constant expression", NULL);
    } else if (val == 0) {
        cx_error_always(p, sp, (msg != NULL && msg[0] != '\0') ? msg : "static_assert failed", NULL);
    }
}

static wasmicc_cx_stmt *parse_cond_or_decl(cx_parser *p, wasmicc_cx_expr **out_cond)
{
    if (cx_is_type_start(p)) {
        cx_decl_specs ds;
        cx_declarator decl;
        wasmicc_cx_sym *sym;
        wasmicc_cx_stmt *vd;
        wasmicc_cx_expr *init;
        cx_parse_decl_specs(p, &ds);
        cx_parse_declarator(p, ds.type, 0, &decl);
        cx_expect_punct(p, WASMICC_CPPPUNCT_ASSIGN, "expected '=' in condition declaration", "insert '='");
        init = cx_parse_initializer(p, &decl.type);
        if (ds.is_auto) decl.type = cx_deduce_auto_type(p, &ds, decl.type, init);
        if (decl.type != NULL && wasmicc_cx_type_is_ref(decl.type) && init != NULL) {
            init = cx_bind_ref_arg(p, decl.type, init, decl.span);
        }
        sym = cx_insert_sym(p, decl.name, decl.type, WASMICC_CXSYM_LOCAL, decl.span);
        vd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, decl.span);
        vd->as.var_decl.sym = sym;
        vd->as.var_decl.init = init;
        *out_cond = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, decl.span);
        (*out_cond)->as.ident.sym = sym;
        (*out_cond)->type = sym->type;
        if (sym != NULL && sym->type != NULL && wasmicc_cx_type_is_ref(sym->type)) {
            wasmicc_cx_expr *d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, decl.span);
            d->as.unary.op = WASMICC_CUNOP_DEREF;
            d->as.unary.operand = *out_cond;
            d->type = sym->type->pointee;
            *out_cond = d;
        }
        return vd;
    }
    *out_cond = cx_coerce_contextual_bool(p, parse_expr(p), cx_peek(p)->span);
    return NULL;
}

static int parens_have_init_semi(const cx_parser *p)
{
    size_t pos = p->pos;
    int pd = 0, bd = 0, ad = 0;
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
            else if (pd == 0 && bd == 0 && ad == 0 && tk->subkind == WASMICC_CPPPUNCT_SEMI) return 1;
        }
        pos++;
    }
    return 0;
}

static int find_range_for_colon(const cx_parser *p, size_t *out_colon_pos)
{
    size_t pos = p->pos;
    int pd = 0, bd = 0, ad = 0;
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
                if (tk->subkind == WASMICC_CPPPUNCT_COLON) {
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

static const wasmicc_cx_type *deduce_return_expr_type(
    cx_parser *p, const wasmicc_cx_expr *re, int mode)
{
    if (re == NULL || re->type == NULL) return wasmicc_cx_type_prim(WASMICC_CX_INT);
    if (mode == 2) {
        if (re->is_xvalue) return wasmicc_cx_type_rref(p->arena, wasmicc_cx_type_strip_ref(re->type));
        if (cx_is_lvalue_expr(re)) return wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_strip_ref(re->type));
    }
    return wasmicc_cx_type_unqual(p->arena, wasmicc_cx_type_decay(p->arena, re->type));
}

static wasmicc_cx_stmt *parse_stmt(cx_parser *p)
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
        cx_error_always(p, sp, "C++ exceptions are not supported (-fno-exceptions)", NULL);
        return cx_alloc_stmt(p, WASMICC_CXSTMT_EMPTY, sp);
    }
    if (cx_match_kw(p, WASMICC_CPPKW_RETURN)) {
        size_t mark = p->full_temp_count;
        int need_dtor = cx_has_active_dtors_to_func(p);
        if (!need_dtor) {
            wasmicc_cx_stmt *s = cx_alloc_stmt(p, WASMICC_CXSTMT_RETURN, sp);
            if (p->cur_ret_type == NULL && p->deduce_ret_auto && cx_at_punct(p, WASMICC_CPPPUNCT_SEMI)) {
                p->deduced_ret_type = wasmicc_cx_type_prim(WASMICC_CX_VOID);
                p->cur_ret_type = p->deduced_ret_type;
            }
            if (!cx_at_punct(p, WASMICC_CPPPUNCT_SEMI)) {
                wasmicc_cx_expr *re = (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE) && p->cur_ret_type != NULL)
                    ? parse_temp_or_cast(p, p->cur_ret_type, sp) : parse_expr(p);
                if (p->cur_ret_type == NULL && p->deduce_ret_auto) {
                    p->deduced_ret_type = deduce_return_expr_type(p, re, p->deduce_ret_auto);
                    p->cur_ret_type = p->deduced_ret_type;
                }
                if (p->cur_ret_type != NULL && wasmicc_cx_type_is_ref(p->cur_ret_type)) {
                    s->as.ret_stmt.expr = cx_bind_ref_arg(p, p->cur_ret_type, re, sp);
                } else if (p->cur_ret_type != NULL && cx_type_is_record(p->cur_ret_type) &&
                           p->full_temp_count == mark + 1u &&
                           re->kind == WASMICC_CXEXPR_STMT_EXPR &&
                           re->as.stmt_expr.value != NULL &&
                           re->as.stmt_expr.value->kind == WASMICC_CXEXPR_IDENT &&
                           re->as.stmt_expr.value->as.ident.sym == p->full_temps[mark].sym &&
                           re->type != NULL && wasmicc_cx_type_equal_unqual(re->type, p->cur_ret_type)) {
                    const cx_temp_item *it = &p->full_temps[mark];
                    size_t sc = re->as.stmt_expr.count;
                    wasmicc_cx_stmt **bst = (wasmicc_cx_stmt **)wasmicc_arena_alloc(
                        p->arena, (sc + 2u) * sizeof(wasmicc_cx_stmt *));
                    wasmicc_cx_stmt *vd_a = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
                    wasmicc_cx_expr *z = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                    wasmicc_cx_stmt *vd_t = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
                    wasmicc_cx_expr *se = cx_alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
                    z->as.int_lit.val = 0; z->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                    vd_a->as.var_decl.sym = it->active_sym; vd_a->as.var_decl.init = z;
                    vd_t->as.var_decl.sym = it->sym;
                    bst[0] = vd_a;
                    bst[1] = vd_t;
                    if (sc > 0u) memcpy(bst + 2u, re->as.stmt_expr.stmts, sc * sizeof(wasmicc_cx_stmt *));
                    se->as.stmt_expr.stmts = bst;
                    se->as.stmt_expr.count = sc + 2u;
                    se->as.stmt_expr.value = re->as.stmt_expr.value;
                    se->type = re->type;
                    p->full_temp_count = mark;
                    s->as.ret_stmt.expr = se;
                } else if (p->cur_ret_type != NULL && cx_type_is_record(p->cur_ret_type) &&
                           re->type != NULL && wasmicc_cx_type_equal_unqual(re->type, p->cur_ret_type) &&
                           (re->is_xvalue || (re->kind == WASMICC_CXEXPR_IDENT && re->as.ident.sym != NULL &&
                                              re->as.ident.sym->kind == WASMICC_CXSYM_PARAM)) &&
                           cx_type_needs_copy_move_ctor(p->cur_ret_type, 1)) {
                    const wasmicc_cx_type *rt = wasmicc_cx_type_unqual(p->arena, p->cur_ret_type);
                    wasmicc_cx_sym *rtmp = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
                    wasmicc_cx_stmt *rvd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
                    wasmicc_cx_expr *rid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                    wasmicc_cx_expr *rarg = re->is_xvalue ? re : cx_make_xvalue_wrap(p, re, sp);
                    wasmicc_cx_stmt *rc = cx_emit_object_init_stmts_ex(p, cx_make_addr_of(p, rid, sp), rt, &rarg, 1u, 1, sp);
                    wasmicc_cx_stmt **bstmts_r = (wasmicc_cx_stmt **)wasmicc_arena_alloc(p->arena, 2u * sizeof(wasmicc_cx_stmt *));
                    wasmicc_cx_expr *se = cx_alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
                    rtmp->name = cx_fmt_temp_name(p, "_mret", p->temp_counter++);
                    rtmp->mangled_name = rtmp->name; rtmp->type = rt; rtmp->kind = WASMICC_CXSYM_LOCAL;
                    rvd->as.var_decl.sym = rtmp;
                    rid->as.ident.sym = rtmp; rid->type = rt;
                    bstmts_r[0] = rvd; bstmts_r[1] = rc;
                    se->as.stmt_expr.stmts = bstmts_r; se->as.stmt_expr.count = rc != NULL ? 2u : 1u;
                    se->as.stmt_expr.value = rid; se->type = rt;
                    s->as.ret_stmt.expr = cx_wrap_full_expr_temps(p, se, mark, sp);
                } else {
                    if (p->cur_ret_type != NULL) re = cx_coerce_for_target(p, p->cur_ret_type, re, sp);
                    s->as.ret_stmt.expr = cx_wrap_full_expr_temps(p, cx_decay(p, re), mark, sp);
                    if (p->cur_ret_type != NULL) {
                        check_assign_types(p, p->cur_ret_type, s->as.ret_stmt.expr, sp);
                    }
                }
            }
            cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after return", "insert ';'");
            return s;
        } else {
            wasmicc_cx_stmt **bstmts = NULL;
            size_t bcnt = 0u, bcap = 0u;
            wasmicc_cx_sym *rsym = NULL;
            const wasmicc_cx_sym *skip_sym = NULL;
            wasmicc_cx_stmt *ret_s, *blk;
            if (p->cur_ret_type == NULL && p->deduce_ret_auto && cx_at_punct(p, WASMICC_CPPPUNCT_SEMI)) {
                p->deduced_ret_type = wasmicc_cx_type_prim(WASMICC_CX_VOID);
                p->cur_ret_type = p->deduced_ret_type;
            }
            if (!cx_at_punct(p, WASMICC_CPPPUNCT_SEMI)) {
                wasmicc_cx_expr *rv = NULL;
                wasmicc_cx_expr *re = (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE) && p->cur_ret_type != NULL)
                    ? parse_temp_or_cast(p, p->cur_ret_type, sp) : parse_expr(p);
                int prvalue_elided = 0;
                if (p->cur_ret_type == NULL && p->deduce_ret_auto) {
                    p->deduced_ret_type = deduce_return_expr_type(p, re, p->deduce_ret_auto);
                    p->cur_ret_type = p->deduced_ret_type;
                }
                if (p->cur_ret_type != NULL && wasmicc_cx_type_is_ref(p->cur_ret_type)) {
                    rv = cx_bind_ref_arg(p, p->cur_ret_type, re, sp);
                } else if (p->cur_ret_type != NULL && cx_type_is_record(p->cur_ret_type) &&
                           p->full_temp_count == mark + 1u &&
                           re->kind == WASMICC_CXEXPR_STMT_EXPR &&
                           re->as.stmt_expr.value != NULL &&
                           re->as.stmt_expr.value->kind == WASMICC_CXEXPR_IDENT &&
                           re->as.stmt_expr.value->as.ident.sym == p->full_temps[mark].sym &&
                           re->type != NULL && wasmicc_cx_type_equal_unqual(re->type, p->cur_ret_type)) {
                    const cx_temp_item *it = &p->full_temps[mark];
                    size_t sc = re->as.stmt_expr.count;
                    wasmicc_cx_stmt **bst = (wasmicc_cx_stmt **)wasmicc_arena_alloc(
                        p->arena, (sc + 2u) * sizeof(wasmicc_cx_stmt *));
                    wasmicc_cx_stmt *vd_a = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
                    wasmicc_cx_expr *z = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                    wasmicc_cx_stmt *vd_t = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
                    wasmicc_cx_expr *se = cx_alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
                    z->as.int_lit.val = 0; z->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                    vd_a->as.var_decl.sym = it->active_sym; vd_a->as.var_decl.init = z;
                    vd_t->as.var_decl.sym = it->sym;
                    bst[0] = vd_a;
                    bst[1] = vd_t;
                    if (sc > 0u) memcpy(bst + 2u, re->as.stmt_expr.stmts, sc * sizeof(wasmicc_cx_stmt *));
                    se->as.stmt_expr.stmts = bst;
                    se->as.stmt_expr.count = sc + 2u;
                    se->as.stmt_expr.value = re->as.stmt_expr.value;
                    se->type = re->type;
                    p->full_temp_count = mark;
                    rv = se;
                    prvalue_elided = 1;
                } else if (p->cur_ret_type != NULL && cx_type_is_record(p->cur_ret_type) &&
                           re->type != NULL && wasmicc_cx_type_equal_unqual(re->type, p->cur_ret_type) &&
                           re->kind == WASMICC_CXEXPR_IDENT && re->as.ident.sym != NULL &&
                           re->as.ident.sym->kind == WASMICC_CXSYM_LOCAL &&
                           !re->as.ident.sym->is_static && !re->is_xvalue) {
                    /* NRVO: copy bits into _ret and skip destroying returned local */
                    skip_sym = re->as.ident.sym;
                    rv = cx_wrap_full_expr_temps(p, re, mark, sp);
                } else if (p->cur_ret_type != NULL && cx_type_is_record(p->cur_ret_type) &&
                           re->type != NULL && wasmicc_cx_type_equal_unqual(re->type, p->cur_ret_type) &&
                           (re->is_xvalue || (re->kind == WASMICC_CXEXPR_IDENT && re->as.ident.sym != NULL &&
                                              re->as.ident.sym->kind == WASMICC_CXSYM_PARAM)) &&
                           cx_type_needs_copy_move_ctor(p->cur_ret_type, 1)) {
                    const wasmicc_cx_type *rt = wasmicc_cx_type_unqual(p->arena, p->cur_ret_type);
                    wasmicc_cx_stmt *vd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
                    wasmicc_cx_expr *rid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                    wasmicc_cx_expr *rarg = re->is_xvalue ? re : cx_make_xvalue_wrap(p, re, sp);
                    wasmicc_cx_stmt *rc;
                    rsym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
                    rsym->name = cx_fmt_temp_name(p, "_ret", p->temp_counter++);
                    rsym->mangled_name = rsym->name;
                    rsym->type = rt;
                    rsym->kind = WASMICC_CXSYM_LOCAL;
                    vd->as.var_decl.sym = rsym;
                    cx_append_stmt(p, &bstmts, &bcnt, &bcap, vd);
                    rid->as.ident.sym = rsym; rid->type = rt;
                    rc = cx_emit_object_init_stmts_ex(p, cx_make_addr_of(p, rid, sp), rt, &rarg, 1u, 1, sp);
                    if (rc != NULL) cx_append_stmt(p, &bstmts, &bcnt, &bcap, rc);
                    p->full_temp_count = mark;
                    prvalue_elided = 1;
                } else {
                    if (p->cur_ret_type != NULL) re = cx_coerce_for_target(p, p->cur_ret_type, re, sp);
                    rv = cx_wrap_full_expr_temps(p, cx_decay(p, re), mark, sp);
                }
                if (p->cur_ret_type != NULL && p->cur_ret_type->kind == WASMICC_CX_VOID) {
                    if (!prvalue_elided && rv != NULL) {
                        wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
                        es->as.expr_stmt.expr = rv;
                        cx_append_stmt(p, &bstmts, &bcnt, &bcap, es);
                    }
                } else if (rsym == NULL) {
                    wasmicc_cx_stmt *vd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
                    rsym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
                    rsym->name = cx_fmt_temp_name(p, "_ret", p->temp_counter++);
                    rsym->mangled_name = rsym->name;
                    rsym->type = p->cur_ret_type != NULL ? p->cur_ret_type : rv->type;
                    rsym->kind = WASMICC_CXSYM_LOCAL;
                    vd->as.var_decl.sym = rsym;
                    vd->as.var_decl.init = rv;
                    cx_append_stmt(p, &bstmts, &bcnt, &bcap, vd);
                }
            }
            cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after return", "insert ';'");
            cx_emit_unwind_dtors_skip(p, CXSCOPE_FUNC, skip_sym, &bstmts, &bcnt, &bcap, sp);
            ret_s = cx_alloc_stmt(p, WASMICC_CXSTMT_RETURN, sp);
            if (rsym != NULL) {
                wasmicc_cx_expr *rid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                rid->as.ident.sym = rsym;
                rid->type = rsym->type;
                ret_s->as.ret_stmt.expr = rid;
            }
            cx_append_stmt(p, &bstmts, &bcnt, &bcap, ret_s);
            blk = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
            blk->as.block.stmts = bstmts;
            blk->as.block.count = bcnt;
            return blk;
        }
    }
    if (cx_match_kw(p, WASMICC_CPPKW_BREAK)) {
        wasmicc_cx_stmt **bstmts = NULL;
        size_t bcnt = 0u, bcap = 0u;
        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after break", "insert ';'");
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
        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after continue", "insert ';'");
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
        wasmicc_cx_stmt **bstmts = NULL;
        size_t bcnt = 0u, bcap = 0u;
        if (cx_peek(p)->kind == WASMICC_TOK_IDENT) s->as.goto_stmt.label = cx_advance(p)->text;
        else cx_error_at(p, cx_peek(p)->span, "expected label after 'goto'", NULL);
        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after goto", "insert ';'");
        if (s->as.goto_stmt.label != NULL) {
            const cx_scope *anc = NULL, *cur;
            for (cur = p->scope; cur != NULL; cur = cur->parent) {
                size_t li;
                for (li = 0u; li < cur->label_count; ++li) {
                    if (strcmp(cur->labels[li], s->as.goto_stmt.label) == 0) {
                        anc = cur;
                        break;
                    }
                }
                if (anc != NULL || cur->kind == CXSCOPE_FUNC) break;
            }
            if (anc != NULL && anc != p->scope) {
                for (cur = p->scope; cur != NULL && cur != anc; cur = cur->parent) {
                    cx_emit_dtor_var_list(p, cur, &bstmts, &bcnt, &bcap, sp);
                    if (cur->kind == CXSCOPE_FUNC) break;
                }
            }
        }
        if (bcnt > 0u) {
            wasmicc_cx_stmt *blk = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
            cx_append_stmt(p, &bstmts, &bcnt, &bcap, s);
            blk->as.block.stmts = bstmts;
            blk->as.block.count = bcnt;
            return blk;
        }
        return s;
    }
    if (cx_match_kw(p, WASMICC_CPPKW_IF)) {
        int is_cx = cx_match_kw(p, WASMICC_CPPKW_CONSTEXPR);
        wasmicc_cx_stmt **init_stmts = NULL;
        size_t icnt = 0u, icap = 0u;
        wasmicc_cx_expr *cond_e = NULL;
        wasmicc_cx_stmt *cond_d = NULL;
        cx_push_scope(p);
        cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '(' after 'if'", "insert '('");
        if (parens_have_init_semi(p)) {
            if (cx_is_type_start(p)) {
                parse_decl_into(p, &init_stmts, &icnt, &icap);
            } else {
                wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, cx_peek(p)->span);
                es->as.expr_stmt.expr = parse_full_expr(p);
                cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                cx_append_stmt(p, &init_stmts, &icnt, &icap, es);
            }
        }
        cond_d = parse_cond_or_decl(p, &cond_e);
        cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
        if (is_cx) {
            int64_t cv = 0;
            wasmicc_cx_stmt *res_s = NULL;
            if (!cx_eval_int(cond_e, &cv)) cv = 0;
            if (cv != 0) {
                res_s = parse_stmt(p);
                if (cx_match_kw(p, WASMICC_CPPKW_ELSE)) skip_stmt_balanced(p);
            } else {
                skip_stmt_balanced(p);
                if (cx_match_kw(p, WASMICC_CPPKW_ELSE)) res_s = parse_stmt(p);
                else res_s = cx_alloc_stmt(p, WASMICC_CXSTMT_EMPTY, sp);
            }
            cx_pop_scope(p);
            if (icnt > 0u) {
                wasmicc_cx_stmt *blk = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
                cx_append_stmt(p, &init_stmts, &icnt, &icap, res_s);
                blk->as.block.stmts = init_stmts;
                blk->as.block.count = icnt;
                return blk;
            }
            return res_s;
        } else {
            wasmicc_cx_stmt *s = cx_alloc_stmt(p, WASMICC_CXSTMT_IF, sp);
            s->as.if_stmt.cond_decl = cond_d;
            s->as.if_stmt.cond = cond_e;
            s->as.if_stmt.then_branch = parse_stmt(p);
            if (cx_match_kw(p, WASMICC_CPPKW_ELSE)) {
                s->as.if_stmt.else_branch = parse_stmt(p);
            }
            cx_pop_scope(p);
            if (icnt > 0u) {
                wasmicc_cx_stmt *blk = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
                cx_append_stmt(p, &init_stmts, &icnt, &icap, s);
                blk->as.block.stmts = init_stmts;
                blk->as.block.count = icnt;
                return blk;
            }
            return s;
        }
    }
    if (cx_match_kw(p, WASMICC_CPPKW_WHILE)) {
        wasmicc_cx_stmt *s = cx_alloc_stmt(p, WASMICC_CXSTMT_WHILE, sp);
        cx_push_scope_kind(p, CXSCOPE_LOOP);
        cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '(' after 'while'", "insert '('");
        s->as.while_stmt.cond = parse_full_expr(p);
        cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
        s->as.while_stmt.body = parse_stmt(p);
        cx_pop_scope(p);
        return s;
    }
    if (cx_match_kw(p, WASMICC_CPPKW_DO)) {
        wasmicc_cx_stmt *s = cx_alloc_stmt(p, WASMICC_CXSTMT_DO_WHILE, sp);
        cx_push_scope_kind(p, CXSCOPE_LOOP);
        s->as.while_stmt.body = parse_stmt(p);
        if (!cx_match_kw(p, WASMICC_CPPKW_WHILE)) {
            cx_error_at(p, cx_peek(p)->span, "expected 'while' after 'do' body", NULL);
        }
        cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
        s->as.while_stmt.cond = parse_full_expr(p);
        cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after do-while", "insert ';'");
        cx_pop_scope(p);
        return s;
    }
    if (cx_match_kw(p, WASMICC_CPPKW_FOR)) {
        size_t colon_pos = 0u;
        cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '(' after 'for'", "insert '('");
        if (find_range_for_colon(p, &colon_pos)) {
            size_t decl_start = p->pos;
            size_t body_pos;
            wasmicc_cx_expr *range_e, *item_e = NULL;
            const wasmicc_cx_type *rt, *rvar_ty;
            wasmicc_cx_sym *rsym;
            wasmicc_cx_stmt **outer_stmts = NULL, **body_stmts = NULL;
            size_t ocnt = 0u, ocap = 0u, bcnt = 0u, bcap = 0u;
            wasmicc_cx_stmt *for_s = cx_alloc_stmt(p, WASMICC_CXSTMT_FOR, sp);
            wasmicc_cx_stmt *rvd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
            wasmicc_cx_expr *rid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
            wasmicc_cx_stmt *blk;
            cx_decl_specs lds;
            cx_declarator ldecl;
            const wasmicc_cx_type *ul_ty = wasmicc_cx_type_prim(WASMICC_CX_ULONG);

            cx_push_scope_kind(p, CXSCOPE_LOOP);
            p->pos = colon_pos + 1u;
            p->pending_gt = 0;
            range_e = parse_expr(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')' after range-for expression", "insert ')'");
            body_pos = p->pos;

            rt = range_e != NULL && range_e->type != NULL
                ? wasmicc_cx_type_strip_ref(range_e->type) : wasmicc_cx_type_prim(WASMICC_CX_INT);
            rvar_ty = (range_e != NULL && cx_is_lvalue_expr(range_e))
                ? (const wasmicc_cx_type *)wasmicc_cx_type_lref(p->arena, rt) : rt;
            rsym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
            rsym->name = cx_fmt_temp_name(p, "_rng", p->temp_counter++);
            rsym->mangled_name = rsym->name; rsym->type = rvar_ty; rsym->kind = WASMICC_CXSYM_LOCAL;
            rvd->as.var_decl.sym = rsym;
            rvd->as.var_decl.init = wasmicc_cx_type_is_ref(rvar_ty)
                ? cx_bind_ref_arg(p, rvar_ty, range_e, sp) : range_e;
            cx_append_stmt(p, &outer_stmts, &ocnt, &ocap, rvd);
            if (!wasmicc_cx_type_is_ref(rvar_ty) && wasmicc_cx_type_has_dtor(rvar_ty)) {
                cx_register_scope_dtor(p, rsym, rvar_ty);
            }
            rid->as.ident.sym = rsym; rid->type = rvar_ty;
            if (wasmicc_cx_type_is_ref(rvar_ty)) {
                wasmicc_cx_expr *dr = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
                dr->as.unary.op = WASMICC_CUNOP_DEREF; dr->as.unary.operand = rid; dr->type = rt;
                rid = dr;
            }

            if (rt->kind == WASMICC_CX_ARRAY) {
                wasmicc_cx_sym *isym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
                wasmicc_cx_stmt *ivd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
                wasmicc_cx_expr *z = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                wasmicc_cx_expr *iid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                wasmicc_cx_expr *lim = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                wasmicc_cx_expr *cond = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
                wasmicc_cx_expr *step = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
                isym->name = cx_fmt_temp_name(p, "_ri", p->temp_counter++);
                isym->mangled_name = isym->name; isym->type = ul_ty; isym->kind = WASMICC_CXSYM_LOCAL;
                z->as.int_lit.val = 0; z->type = ul_ty;
                ivd->as.var_decl.sym = isym; ivd->as.var_decl.init = z;
                iid->as.ident.sym = isym; iid->type = ul_ty;
                lim->as.int_lit.val = (int64_t)rt->array_len; lim->type = ul_ty;
                cond->as.binary.op = WASMICC_CBIN_LT; cond->as.binary.lhs = iid; cond->as.binary.rhs = lim;
                cond->type = wasmicc_cx_type_prim(WASMICC_CX_BOOL);
                step->as.unary.op = WASMICC_CUNOP_PRE_INC; step->as.unary.operand = iid; step->type = ul_ty;
                for_s->as.for_stmt.init = ivd;
                for_s->as.for_stmt.cond = cond;
                for_s->as.for_stmt.step = step;
                item_e = cx_alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
                item_e->as.index_op.base = rid; item_e->as.index_op.index = iid;
                item_e->type = rt->elem;
            } else {
                wasmicc_cx_expr *beg_e = NULL, *end_e = NULL;
                const wasmicc_cx_member *mb = (rt->cls != NULL) ? cx_find_member_in_hierarchy(rt, "begin", -1, NULL, NULL) : NULL;
                const wasmicc_cx_member *me = (rt->cls != NULL) ? cx_find_member_in_hierarchy(rt, "end", -1, NULL, NULL) : NULL;
                if (mb != NULL && me != NULL) {
                    wasmicc_cx_sym **bcp = NULL, **ecp = NULL;
                    size_t bn = 0u, bcap_m = 0u, en = 0u, ecap_m = 0u;
                    cx_collect_hierarchy_methods(rt, "begin", &bcp, &bn, &bcap_m, p->arena);
                    cx_collect_hierarchy_methods(rt, "end", &ecp, &en, &ecap_m, p->arena);
                    beg_e = cx_resolve_and_build_call(p, bcp, bn, cx_make_addr_of(p, rid, sp), rt, 1, NULL, 0u, sp);
                    end_e = cx_resolve_and_build_call(p, ecp, en, cx_make_addr_of(p, rid, sp), rt, 1, NULL, 0u, sp);
                } else {
                    wasmicc_cx_sym **bcp = NULL, **ecp = NULL;
                    size_t bn = 0u, bcap_m = 0u, en = 0u, ecap_m = 0u;
                    cx_collect_lexical_cands(p, "begin", &bcp, &bn, &bcap_m);
                    cx_collect_adl_cands_for_type(p, rt, "begin", &bcp, &bn, &bcap_m);
                    cx_collect_lexical_cands(p, "end", &ecp, &en, &ecap_m);
                    cx_collect_adl_cands_for_type(p, rt, "end", &ecp, &en, &ecap_m);
                    beg_e = cx_resolve_and_build_call(p, bcp, bn, NULL, NULL, 0, &rid, 1u, sp);
                    end_e = cx_resolve_and_build_call(p, ecp, en, NULL, NULL, 0, &rid, 1u, sp);
                }
                {
                    const wasmicc_cx_type *it_ty = (beg_e != NULL && beg_e->type != NULL)
                        ? wasmicc_cx_type_unqual(p->arena, beg_e->type) : wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_INT));
                    const wasmicc_cx_type *et_ty = (end_e != NULL && end_e->type != NULL)
                        ? wasmicc_cx_type_unqual(p->arena, end_e->type) : it_ty;
                    wasmicc_cx_sym *bsym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
                    wasmicc_cx_sym *esym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
                    wasmicc_cx_stmt *bvd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
                    wasmicc_cx_stmt *evd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
                    wasmicc_cx_expr *bid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                    wasmicc_cx_expr *eid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                    wasmicc_cx_expr *step_op = NULL, *deref_op = NULL;
                    bsym->name = cx_fmt_temp_name(p, "_rb", p->temp_counter++);
                    bsym->mangled_name = bsym->name; bsym->type = it_ty; bsym->kind = WASMICC_CXSYM_LOCAL;
                    esym->name = cx_fmt_temp_name(p, "_re", p->temp_counter++);
                    esym->mangled_name = esym->name; esym->type = et_ty; esym->kind = WASMICC_CXSYM_LOCAL;
                    bvd->as.var_decl.sym = bsym; bvd->as.var_decl.init = beg_e;
                    evd->as.var_decl.sym = esym; evd->as.var_decl.init = end_e;
                    cx_append_stmt(p, &outer_stmts, &ocnt, &ocap, evd);
                    bid->as.ident.sym = bsym; bid->type = it_ty;
                    eid->as.ident.sym = esym; eid->type = et_ty;
                    for_s->as.for_stmt.init = bvd;
                    for_s->as.for_stmt.cond = build_bin_node(p, WASMICC_CBIN_NE, bid, eid, sp);
                    if (it_ty->kind == WASMICC_CX_STRUCT || it_ty->kind == WASMICC_CX_UNION) {
                        step_op = cx_try_overloaded_op(p, "operator++", &bid, 1u, sp);
                        deref_op = cx_try_overloaded_op(p, "operator*", &bid, 1u, sp);
                    }
                    if (step_op == NULL) {
                        step_op = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
                        step_op->as.unary.op = WASMICC_CUNOP_PRE_INC;
                        step_op->as.unary.operand = bid; step_op->type = it_ty;
                    }
                    if (deref_op == NULL) {
                        deref_op = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
                        deref_op->as.unary.op = WASMICC_CUNOP_DEREF;
                        deref_op->as.unary.operand = bid;
                        deref_op->type = (it_ty->kind == WASMICC_CX_PTR && it_ty->pointee != NULL)
                            ? it_ty->pointee : wasmicc_cx_type_prim(WASMICC_CX_INT);
                    }
                    for_s->as.for_stmt.step = step_op;
                    item_e = deref_op;
                }
            }

            p->pos = decl_start;
            p->pending_gt = 0;
            cx_parse_decl_specs(p, &lds);
            cx_parse_declarator(p, lds.type, 0, &ldecl);
            if (lds.is_auto) ldecl.type = cx_deduce_auto_type(p, &lds, ldecl.type, item_e);
            if (ldecl.type != NULL && wasmicc_cx_type_is_ref(ldecl.type)) {
                item_e = cx_bind_ref_arg(p, ldecl.type, item_e, ldecl.span);
            } else if (ldecl.type != NULL && !cx_type_is_record(ldecl.type)) {
                item_e = cx_coerce_for_target(p, ldecl.type, cx_decay(p, item_e), ldecl.span);
            }
            cx_push_scope(p);
            {
                wasmicc_cx_sym *lsym = cx_insert_sym(p, ldecl.name, ldecl.type, WASMICC_CXSYM_LOCAL, ldecl.span);
                wasmicc_cx_stmt *lvd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, ldecl.span);
                wasmicc_cx_stmt *b_s;
                lvd->as.var_decl.sym = lsym;
                lvd->as.var_decl.init = item_e;
                cx_append_stmt(p, &body_stmts, &bcnt, &bcap, lvd);
                if (wasmicc_cx_type_has_dtor(ldecl.type)) cx_register_scope_dtor(p, lsym, ldecl.type);
                p->pos = body_pos;
                p->pending_gt = 0;
                b_s = parse_stmt(p);
                cx_append_stmt(p, &body_stmts, &bcnt, &bcap, b_s);
                if (p->scope->dtor_count > 0u) cx_emit_dtor_var_list(p, p->scope, &body_stmts, &bcnt, &bcap, sp);
            }
            cx_pop_scope(p);
            {
                wasmicc_cx_stmt *fb = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
                fb->as.block.stmts = body_stmts; fb->as.block.count = bcnt;
                for_s->as.for_stmt.body = fb;
            }
            cx_append_stmt(p, &outer_stmts, &ocnt, &ocap, for_s);
            if (p->scope->dtor_count > 0u) cx_emit_dtor_var_list(p, p->scope, &outer_stmts, &ocnt, &ocap, sp);
            cx_pop_scope(p);
            blk = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
            blk->as.block.stmts = outer_stmts; blk->as.block.count = ocnt;
            return blk;
        }
        {
            wasmicc_cx_stmt *s = cx_alloc_stmt(p, WASMICC_CXSTMT_FOR, sp);
            cx_push_scope_kind(p, CXSCOPE_LOOP);
            if (cx_match_punct(p, WASMICC_CPPPUNCT_SEMI)) {
                s->as.for_stmt.init = NULL;
            } else if (cx_is_type_start(p)) {
            wasmicc_cx_stmt **inits = NULL;
            size_t icnt = 0u, icap = 0u;
            parse_decl_into(p, &inits, &icnt, &icap);
            if (icnt == 1u) {
                s->as.for_stmt.init = inits[0];
            } else if (icnt > 1u) {
                wasmicc_cx_stmt *blk = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
                blk->as.block.stmts = inits;
                blk->as.block.count = icnt;
                s->as.for_stmt.init = blk;
            }
        } else {
            wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, cx_peek(p)->span);
            es->as.expr_stmt.expr = parse_full_expr(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
            s->as.for_stmt.init = es;
        }
        if (!cx_at_punct(p, WASMICC_CPPPUNCT_SEMI)) s->as.for_stmt.cond = parse_full_expr(p);
        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
        if (!cx_at_punct(p, WASMICC_CPPPUNCT_RPAREN)) s->as.for_stmt.step = parse_full_expr(p);
        cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
        s->as.for_stmt.body = parse_stmt(p);
        if (p->scope->dtor_count > 0u) {
            wasmicc_cx_stmt **bstmts = NULL;
            size_t bcnt = 0u, bcap = 0u;
            wasmicc_cx_stmt *blk = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
            cx_append_stmt(p, &bstmts, &bcnt, &bcap, s);
            cx_emit_dtor_var_list(p, p->scope, &bstmts, &bcnt, &bcap, sp);
            blk->as.block.stmts = bstmts; blk->as.block.count = bcnt;
            cx_pop_scope(p);
            return blk;
        }
        cx_pop_scope(p);
        return s;
        }
    }
    if (cx_match_kw(p, WASMICC_CPPKW_SWITCH)) {
        wasmicc_cx_stmt *s = cx_alloc_stmt(p, WASMICC_CXSTMT_SWITCH, sp);
        wasmicc_cx_stmt **init_stmts = NULL;
        size_t icnt = 0u, icap = 0u;
        cx_push_scope_kind(p, CXSCOPE_SWITCH);
        cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '(' after 'switch'", "insert '('");
        if (parens_have_init_semi(p)) {
            if (cx_is_type_start(p)) {
                parse_decl_into(p, &init_stmts, &icnt, &icap);
            } else {
                wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, cx_peek(p)->span);
                es->as.expr_stmt.expr = parse_full_expr(p);
                cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                cx_append_stmt(p, &init_stmts, &icnt, &icap, es);
            }
        }
        s->as.switch_stmt.expr = parse_full_expr(p);
        cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
        s->as.switch_stmt.body = parse_stmt(p);
        cx_pop_scope(p);
        if (icnt > 0u) {
            wasmicc_cx_stmt *blk = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
            cx_append_stmt(p, &init_stmts, &icnt, &icap, s);
            blk->as.block.stmts = init_stmts;
            blk->as.block.count = icnt;
            return blk;
        }
        return s;
    }
    if (cx_match_kw(p, WASMICC_CPPKW_CASE)) {
        wasmicc_cx_stmt *s = cx_alloc_stmt(p, WASMICC_CXSTMT_CASE, sp);
        wasmicc_cx_expr *ce = cx_parse_cond(p);
        int64_t cv = 0;
        if (!cx_eval_int(ce, &cv)) cx_error_always(p, ce->span, "case value is not an integer constant", NULL);
        cx_expect_punct(p, WASMICC_CPPPUNCT_COLON, "expected ':' after case", "insert ':'");
        s->as.case_stmt.val = cv;
        s->as.case_stmt.stmt = parse_stmt(p);
        return s;
    }
    if (cx_match_kw(p, WASMICC_CPPKW_DEFAULT)) {
        wasmicc_cx_stmt *s = cx_alloc_stmt(p, WASMICC_CXSTMT_CASE, sp);
        cx_expect_punct(p, WASMICC_CPPPUNCT_COLON, "expected ':' after default", "insert ':'");
        s->as.case_stmt.is_default = 1;
        s->as.case_stmt.stmt = parse_stmt(p);
        return s;
    }
    if (t->kind == WASMICC_TOK_IDENT && cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
        cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_COLON) {
        wasmicc_cx_stmt *s = cx_alloc_stmt(p, WASMICC_CXSTMT_LABEL, sp);
        const char *lname = cx_advance(p)->text;
        s->as.label_stmt.name = lname;
        if (p->scope != NULL) {
            if (p->scope->label_count == p->scope->label_cap) {
                size_t nc = p->scope->label_cap == 0u ? 4u : p->scope->label_cap * 2u;
                const char **nl = (const char **)wasmicc_arena_alloc(p->arena, nc * sizeof(const char *));
                if (p->scope->label_count > 0u) memcpy(nl, p->scope->labels, p->scope->label_count * sizeof(const char *));
                p->scope->labels = nl;
                p->scope->label_cap = nc;
            }
            p->scope->labels[p->scope->label_count++] = lname;
        }
        cx_advance(p); /* ':' */
        s->as.label_stmt.stmt = parse_stmt(p);
        return s;
    }
    {
        wasmicc_cx_stmt *s = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
        s->as.expr_stmt.expr = parse_full_expr(p);
        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after expression", "insert ';'");
        return s;
    }
}

static void parse_decl_into(cx_parser *p, wasmicc_cx_stmt ***stmts, size_t *cnt, size_t *cap)
{
    cx_decl_specs ds;
    cx_parse_decl_specs(p, &ds);
    if (cx_match_punct(p, WASMICC_CPPPUNCT_SEMI)) return;
    /* Structured binding: [const] auto [&|&&] [a, b, ...] = expr; */
    if (ds.is_auto &&
        (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACKET) ||
         ((cx_at_punct(p, WASMICC_CPPPUNCT_AMP) || cx_at_punct(p, WASMICC_CPPPUNCT_ANDAND)) &&
          cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
          cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LBRACKET))) {
        int sb_ref = cx_match_punct(p, WASMICC_CPPPUNCT_AMP) ? 1 : (cx_match_punct(p, WASMICC_CPPPUNCT_ANDAND) ? 2 : 0);
        wasmicc_span sb_sp = cx_peek(p)->span;
        const char *names[32];
        wasmicc_span nspans[32];
        size_t ncnt = 0u, k;
        wasmicc_cx_expr *init = NULL, *base_e;
        const wasmicc_cx_type *decl_stub = (sb_ref == 1) ? (const wasmicc_cx_type *)wasmicc_cx_type_lref(p->arena, ds.type)
            : (sb_ref == 2 ? (const wasmicc_cx_type *)wasmicc_cx_type_rref(p->arena, ds.type) : NULL);
        const wasmicc_cx_type *sb_ty, *raw_ty;
        wasmicc_cx_sym *sb_sym;
        wasmicc_cx_stmt *sb_vd;

        cx_advance(p); /* '[' */
        while (!cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_RBRACKET)) {
            if (cx_peek(p)->kind == WASMICC_TOK_IDENT && ncnt < 32u) {
                nspans[ncnt] = cx_peek(p)->span;
                names[ncnt++] = cx_advance(p)->text;
            } else {
                break;
            }
            if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
        }
        cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACKET, "expected ']' in structured binding", "insert ']'");
        if (cx_match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
            init = cx_parse_assign(p);
        } else if (cx_match_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
            init = cx_parse_assign(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACE, "expected '}'", "insert '}'");
        }
        if (sb_ref == 0 && init != NULL && init->type != NULL && init->type->kind == WASMICC_CX_ARRAY) {
            sb_ty = init->type;
            raw_ty = sb_ty;
        } else {
            sb_ty = cx_deduce_auto_type(p, &ds, decl_stub, init);
            raw_ty = wasmicc_cx_type_strip_ref(sb_ty);
        }
        int copy_arr = (sb_ref == 0 && raw_ty != NULL && raw_ty->kind == WASMICC_CX_ARRAY &&
                        init != NULL && init->kind != WASMICC_CXEXPR_INIT_LIST);
        if (wasmicc_cx_type_is_ref(sb_ty) && init != NULL) {
            init = cx_bind_ref_arg(p, sb_ty, init, sb_sp);
        }
        sb_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        sb_sym->name = cx_fmt_temp_name(p, "_sb", p->temp_counter++);
        sb_sym->mangled_name = sb_sym->name; sb_sym->type = sb_ty; sb_sym->kind = WASMICC_CXSYM_LOCAL;
        sb_vd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sb_sp);
        sb_vd->as.var_decl.sym = sb_sym;
        if (copy_arr && raw_ty->elem != NULL && raw_ty->array_len > 0u) {
            const wasmicc_cx_type *pt = wasmicc_cx_type_ptr(p->arena, raw_ty->elem);
            wasmicc_cx_sym *psym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
            wasmicc_cx_stmt *pvd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sb_sp);
            wasmicc_cx_expr *pid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sb_sp);
            uint32_t esz = (raw_ty->elem->c_type != NULL && raw_ty->elem->c_type->size > 0u)
                ? raw_ty->elem->c_type->size : 4u;
            wasmicc_cx_expr *ail = cx_alloc_expr(p, WASMICC_CXEXPR_INIT_LIST, sb_sp);
            wasmicc_cx_init_item *ait = (wasmicc_cx_init_item *)wasmicc_arena_calloc(
                p->arena, raw_ty->array_len, sizeof(wasmicc_cx_init_item));
            psym->name = cx_fmt_temp_name(p, "_sbp", p->temp_counter++);
            psym->mangled_name = psym->name; psym->type = pt; psym->kind = WASMICC_CXSYM_LOCAL;
            pvd->as.var_decl.sym = psym; pvd->as.var_decl.init = cx_decay(p, init);
            cx_append_stmt(p, stmts, cnt, cap, pvd);
            pid->as.ident.sym = psym; pid->type = pt;
            for (k = 0u; k < raw_ty->array_len; ++k) {
                wasmicc_cx_expr *ix = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sb_sp);
                wasmicc_cx_expr *ie = cx_alloc_expr(p, WASMICC_CXEXPR_INDEX, sb_sp);
                ix->as.int_lit.val = (int64_t)k; ix->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                ie->as.index_op.base = pid; ie->as.index_op.index = ix; ie->type = raw_ty->elem;
                ait[k].offset = (uint32_t)(k * esz);
                ait[k].target_type = raw_ty->elem;
                ait[k].value = ie;
            }
            ail->as.init_list.items = ait; ail->as.init_list.item_count = raw_ty->array_len;
            ail->type = sb_ty;
            sb_vd->as.var_decl.init = ail;
        } else {
            sb_vd->as.var_decl.init = init;
        }
        cx_append_stmt(p, stmts, cnt, cap, sb_vd);
        if (!wasmicc_cx_type_is_ref(sb_ty) && wasmicc_cx_type_has_dtor(sb_ty)) {
            cx_register_scope_dtor(p, sb_sym, sb_ty);
        }

        base_e = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, sb_sp);
        base_e->as.ident.sym = sb_sym; base_e->type = sb_ty;
        if (wasmicc_cx_type_is_ref(sb_ty)) {
            wasmicc_cx_expr *dr = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sb_sp);
            dr->as.unary.op = WASMICC_CUNOP_DEREF; dr->as.unary.operand = base_e; dr->type = raw_ty;
            base_e = dr;
        }

        for (k = 0u; k < ncnt; ++k) {
            wasmicc_cx_expr *elem_e = NULL;
            const wasmicc_cx_type *ety = wasmicc_cx_type_prim(WASMICC_CX_INT);
            if (raw_ty != NULL && raw_ty->kind == WASMICC_CX_ARRAY) {
                wasmicc_cx_expr *ix = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, nspans[k]);
                ix->as.int_lit.val = (int64_t)k; ix->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                ety = raw_ty->elem;
                elem_e = cx_alloc_expr(p, WASMICC_CXEXPR_INDEX, nspans[k]);
                elem_e->as.index_op.base = base_e; elem_e->as.index_op.index = ix;
                elem_e->type = ety;
            } else if (raw_ty != NULL && raw_ty->c_type != NULL &&
                       k < raw_ty->c_type->field_count && k < raw_ty->field_count) {
                ety = raw_ty->field_types[k];
                elem_e = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, nspans[k]);
                elem_e->as.member.base = base_e;
                elem_e->as.member.field_name = raw_ty->c_type->fields[k].name;
                elem_e->as.member.field = &raw_ty->c_type->fields[k];
                elem_e->type = ety;
            }
            if (elem_e != NULL) {
                const wasmicc_cx_type *bty = ety;
                wasmicc_cx_expr *binit = elem_e;
                wasmicc_cx_sym *bsym;
                wasmicc_cx_stmt *bvd;
                if (sb_ref != 0) {
                    if (ds.auto_const) bty = wasmicc_cx_type_qual(p->arena, bty, 1, 0);
                    bty = wasmicc_cx_type_lref(p->arena, bty);
                    binit = cx_bind_ref_arg(p, bty, elem_e, nspans[k]);
                } else if (ds.auto_const) {
                    bty = wasmicc_cx_type_qual(p->arena, bty, 1, 0);
                }
                bsym = cx_insert_sym(p, names[k], bty, WASMICC_CXSYM_LOCAL, nspans[k]);
                bvd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, nspans[k]);
                bvd->as.var_decl.sym = bsym; bvd->as.var_decl.init = binit;
                cx_append_stmt(p, stmts, cnt, cap, bvd);
            }
        }
        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after structured binding", "insert ';'");
        return;
    }
    for (;;) {
        cx_declarator decl;
        wasmicc_cx_sym *sym;
        wasmicc_cx_expr *init = NULL;
        wasmicc_cx_expr **cargs = NULL;
        size_t cacnt = 0u, cacap = 0u;
        int has_paren = 0, has_brace = 0;
        size_t mark = p->full_temp_count;
        cx_parse_declarator(p, ds.type, 0, &decl);
        if (decl.name == NULL) break;
        if (ds.is_typedef) {
            cx_insert_sym(p, decl.name, decl.type, WASMICC_CXSYM_TYPEDEF, decl.span);
        } else {
            int is_cls_ty = (decl.type != NULL &&
                             (decl.type->kind == WASMICC_CX_STRUCT || decl.type->kind == WASMICC_CX_UNION));
            int cls_has_ctor = (is_cls_ty && decl.type->cls != NULL &&
                                (decl.type->cls->has_user_ctor || decl.type->cls->def_ctor_sym != NULL));
            if (is_cls_ty && decl.type->cls != NULL && decl.type->cls->is_abstract) {
                cx_error_always(p, decl.span, "cannot declare variable of abstract class type", NULL);
            }
            if (cx_match_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
                has_paren = 1;
                while (!cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_RPAREN)) {
                    wasmicc_cx_expr *a = cx_parse_assign(p);
                    if (cacnt == cacap) {
                        size_t nc = cacap == 0u ? 4u : cacap * 2u;
                        wasmicc_cx_expr **na = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_expr *));
                        if (cacnt > 0u) memcpy(na, cargs, cacnt * sizeof(wasmicc_cx_expr *));
                        cargs = na; cacap = nc;
                    }
                    cargs[cacnt++] = a;
                    if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
                }
                cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
                if (ds.ctad_td != NULL) {
                    const wasmicc_cx_type *ct = cx_deduce_ctad_class(p, ds.ctad_td, cargs, cacnt, decl.span);
                    if (ct != NULL) {
                        decl.type = ct; is_cls_ty = 1;
                        cls_has_ctor = (ct->cls != NULL && (ct->cls->has_user_ctor || ct->cls->def_ctor_sym != NULL));
                    }
                }
                if (!is_cls_ty && cacnt >= 1u) {
                    init = cx_decay(p, cargs[0]);
                    has_paren = 0;
                }
            } else if ((ds.ctad_td != NULL || (is_cls_ty && decl.type->cls != NULL && decl.type->cls->has_user_ctor)) &&
                       cx_match_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                has_paren = 1;
                while (!cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_RBRACE)) {
                    wasmicc_cx_expr *a = cx_parse_assign(p);
                    if (cacnt == cacap) {
                        size_t nc = cacap == 0u ? 4u : cacap * 2u;
                        wasmicc_cx_expr **na = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_expr *));
                        if (cacnt > 0u) memcpy(na, cargs, cacnt * sizeof(wasmicc_cx_expr *));
                        cargs = na; cacap = nc;
                    }
                    cargs[cacnt++] = a;
                    if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
                }
                cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACE, "expected '}'", "insert '}'");
                if (ds.ctad_td != NULL) {
                    const wasmicc_cx_type *ct = cx_deduce_ctad_class(p, ds.ctad_td, cargs, cacnt, decl.span);
                    if (ct != NULL) {
                        decl.type = ct; is_cls_ty = 1;
                        cls_has_ctor = (ct->cls != NULL && (ct->cls->has_user_ctor || ct->cls->def_ctor_sym != NULL));
                    }
                }
            } else if (cx_match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
                init = cx_parse_initializer(p, &decl.type);
                if (ds.ctad_td != NULL && init != NULL && init->type != NULL) {
                    decl.type = init->type;
                    is_cls_ty = (decl.type->kind == WASMICC_CX_STRUCT || decl.type->kind == WASMICC_CX_UNION);
                    cls_has_ctor = (is_cls_ty && decl.type->cls != NULL &&
                                    (decl.type->cls->has_user_ctor || decl.type->cls->def_ctor_sym != NULL));
                }
            } else if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                has_brace = 1;
                init = cx_parse_initializer(p, &decl.type);
            } else if (cls_has_ctor) {
                has_paren = 1;
            }
            if (ds.is_auto) {
                decl.type = cx_deduce_auto_type(p, &ds, decl.type, init);
            } else if (init != NULL && decl.type != NULL && !wasmicc_cx_type_is_ref(decl.type)) {
                if (!(is_cls_ty && !has_paren && !has_brace && decl.type->cls != NULL &&
                      init->kind != WASMICC_CXEXPR_INIT_LIST)) {
                    init = cx_decay(p, cx_coerce_for_target(p, decl.type, init, decl.span));
                }
            }
            cx_temp_item *decl_temps = NULL;
            size_t decl_temp_cnt = 0u;
            int *decl_temp_elided = NULL;
            if (p->full_temp_count > mark) {
                if (decl.type != NULL && wasmicc_cx_type_is_ref(decl.type) &&
                    p->full_temp_count == mark + 1u) {
                    /* Lifetime extension of temp bound to local const & or && */
                    const cx_temp_item *it = &p->full_temps[mark];
                    wasmicc_cx_stmt *vd_a = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, decl.span);
                    wasmicc_cx_expr *z = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, decl.span);
                    wasmicc_cx_stmt *vd_t = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, decl.span);
                    z->as.int_lit.val = 0;
                    z->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                    vd_a->as.var_decl.sym = it->active_sym;
                    vd_a->as.var_decl.init = z;
                    cx_append_stmt(p, stmts, cnt, cap, vd_a);
                    vd_t->as.var_decl.sym = it->sym;
                    cx_append_stmt(p, stmts, cnt, cap, vd_t);
                    cx_register_scope_dtor(p, it->sym, it->ty);
                    p->full_temp_count = mark;
                } else if (has_paren || init == NULL ||
                           (has_brace && is_cls_ty && init->kind == WASMICC_CXEXPR_INIT_LIST)) {
                    size_t ti;
                    decl_temp_cnt = p->full_temp_count - mark;
                    decl_temps = (cx_temp_item *)wasmicc_arena_alloc(p->arena, decl_temp_cnt * sizeof(cx_temp_item));
                    decl_temp_elided = (int *)wasmicc_arena_calloc(p->arena, decl_temp_cnt, sizeof(int));
                    memcpy(decl_temps, &p->full_temps[mark], decl_temp_cnt * sizeof(cx_temp_item));
                    for (ti = 0u; ti < decl_temp_cnt; ++ti) {
                        const cx_temp_item *it = &decl_temps[ti];
                        wasmicc_cx_stmt *vd_a = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, decl.span);
                        wasmicc_cx_expr *z = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, decl.span);
                        wasmicc_cx_stmt *vd_t = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, decl.span);
                        z->as.int_lit.val = 0;
                        z->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                        vd_a->as.var_decl.sym = it->active_sym;
                        vd_a->as.var_decl.init = z;
                        vd_t->as.var_decl.sym = it->sym;
                        cx_append_stmt(p, stmts, cnt, cap, vd_a);
                        cx_append_stmt(p, stmts, cnt, cap, vd_t);
                        if (has_brace && is_cls_ty && init != NULL && init->kind == WASMICC_CXEXPR_INIT_LIST) {
                            size_t bi;
                            for (bi = 0u; bi < init->as.init_list.item_count; ++bi) {
                                const wasmicc_cx_expr *iv = init->as.init_list.items[bi].value;
                                if (iv != NULL && iv->kind == WASMICC_CXEXPR_STMT_EXPR &&
                                    iv->as.stmt_expr.value != NULL &&
                                    iv->as.stmt_expr.value->kind == WASMICC_CXEXPR_IDENT &&
                                    iv->as.stmt_expr.value->as.ident.sym == it->sym) {
                                    decl_temp_elided[ti] = 1;
                                    break;
                                }
                            }
                        }
                    }
                    p->full_temp_count = mark;
                } else {
                    init = cx_wrap_full_expr_temps(p, init, mark, decl.span);
                }
            }
            if (decl.type != NULL && wasmicc_cx_type_is_ref(decl.type) && init != NULL) {
                init = cx_bind_ref_arg(p, decl.type, init, decl.span);
            }
            sym = cx_insert_sym(p, decl.name, decl.type, WASMICC_CXSYM_LOCAL, decl.span);
            if (sym != NULL) {
                sym->is_static = ds.is_static;
                sym->is_extern = ds.is_extern;
                sym->is_constexpr = ds.is_constexpr;
                if (decl.type != NULL && decl.type->is_const && init != NULL &&
                    cx_eval_int(init, &sym->const_int_val)) {
                    sym->has_const_int = 1;
                    if (ds.is_constexpr && init->kind != WASMICC_CXEXPR_INT_LIT &&
                        !wasmicc_cx_type_is_ref(decl.type) && !is_cls_ty) {
                        wasmicc_cx_expr *lit = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, decl.span);
                        lit->as.int_lit.val = sym->const_int_val;
                        lit->type = wasmicc_cx_type_unqual(p->arena, decl.type);
                        init = lit;
                    }
                }
            }
            if (ds.is_static && (has_paren || (is_cls_ty && wasmicc_cx_type_has_dtor(decl.type)) ||
                                 (init != NULL && ((is_cls_ty && !has_brace) || !cx_is_static_init_const(init))))) {
                wasmicc_cx_decl *gd = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
                wasmicc_cx_sym *gsym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
                wasmicc_cx_stmt *vd_g = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, decl.span);
                wasmicc_cx_expr *zero = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, decl.span);
                wasmicc_cx_expr *gid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, decl.span);
                wasmicc_cx_expr *not_g = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, decl.span);
                wasmicc_cx_stmt **if_body = NULL;
                size_t ibcnt = 0u, ibcap = 0u;
                wasmicc_cx_stmt *set_g = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, decl.span);
                wasmicc_cx_expr *asn_g = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, decl.span);
                wasmicc_cx_expr *one = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, decl.span);
                wasmicc_cx_stmt *if_s = cx_alloc_stmt(p, WASMICC_CXSTMT_IF, decl.span);
                wasmicc_cx_stmt *blk = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, decl.span);
                const wasmicc_cx_type *char_ty = wasmicc_cx_type_prim(WASMICC_CX_CHAR);

                if (sym != NULL) {
                    sym->kind = WASMICC_CXSYM_GLOBAL;
                    sym->is_static = 1;
                    sym->mangled_name = cx_fmt_temp_name(p, "__wasmicc_lstat_", p->temp_counter++);
                }
                gd->kind = WASMICC_CXDECL_GLOBAL_VAR;
                gd->sym = sym;
                gd->span = decl.span;
                gd->init = NULL;
                if (p->cur_tu != NULL && p->cur_tu_cap != NULL) {
                    cx_append_tu_decl(p, p->cur_tu, gd, p->cur_tu_cap);
                }

                gsym->name = cx_fmt_temp_name(p, "_guard_", p->temp_counter++);
                gsym->mangled_name = gsym->name;
                gsym->type = char_ty;
                gsym->kind = WASMICC_CXSYM_LOCAL;
                gsym->is_static = 1;
                zero->as.int_lit.val = 0; zero->type = char_ty;
                vd_g->as.var_decl.sym = gsym;
                vd_g->as.var_decl.init = zero;
                cx_append_stmt(p, stmts, cnt, cap, vd_g);

                gid->as.ident.sym = gsym; gid->type = char_ty;
                one->as.int_lit.val = 1; one->type = char_ty;
                asn_g->as.binary.op = WASMICC_CBIN_ASSIGN; asn_g->as.binary.lhs = gid; asn_g->as.binary.rhs = one; asn_g->type = char_ty;
                set_g->as.expr_stmt.expr = asn_g;
                cx_append_stmt(p, &if_body, &ibcnt, &ibcap, set_g);

                if (has_paren && cls_has_ctor) {
                    wasmicc_cx_expr *sid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, decl.span);
                    wasmicc_cx_stmt *cs;
                    sid->as.ident.sym = sym; sid->type = decl.type;
                    cs = cx_emit_object_init_stmts(p, cx_make_addr_of(p, sid, decl.span), decl.type, cargs, cacnt, decl.span);
                    if (cs != NULL) cx_append_stmt(p, &if_body, &ibcnt, &ibcap, cs);
                } else if (init != NULL) {
                    wasmicc_cx_expr *sid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, decl.span);
                    wasmicc_cx_expr *asn = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, decl.span);
                    wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, decl.span);
                    sid->as.ident.sym = sym; sid->type = decl.type;
                    asn->as.binary.op = WASMICC_CBIN_ASSIGN; asn->as.binary.lhs = sid; asn->as.binary.rhs = init; asn->type = decl.type;
                    es->as.expr_stmt.expr = asn;
                    cx_append_stmt(p, &if_body, &ibcnt, &ibcap, es);
                }
                if (wasmicc_cx_type_has_dtor(decl.type)) {
                    wasmicc_cx_sym *dsym = cx_synth_global_dtor_fn(p, sym, decl.type, decl.span);
                    wasmicc_cx_expr **aa = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_expr *));
                    wasmicc_cx_expr *did = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, decl.span);
                    wasmicc_cx_stmt *ae = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, decl.span);
                    did->as.ident.sym = dsym; did->type = dsym->type;
                    aa[0] = cx_make_addr_of(p, did, decl.span);
                    ae->as.expr_stmt.expr = cx_make_call_expr(p, cx_get_rt_atexit(p), aa, 1u, decl.span);
                    cx_append_stmt(p, &if_body, &ibcnt, &ibcap, ae);
                }
                blk->as.block.stmts = if_body; blk->as.block.count = ibcnt;
                not_g->as.unary.op = WASMICC_CUNOP_NOT; not_g->as.unary.operand = gid; not_g->type = wasmicc_cx_type_prim(WASMICC_CX_BOOL);
                if_s->as.if_stmt.cond = not_g; if_s->as.if_stmt.then_branch = blk;
                cx_append_stmt(p, stmts, cnt, cap, if_s);
            } else {
                wasmicc_cx_expr *copy_init_arg = NULL;
                int arr_ctor_init = (!has_paren && init != NULL && init->kind == WASMICC_CXEXPR_INIT_LIST &&
                                     decl.type != NULL && decl.type->kind == WASMICC_CX_ARRAY &&
                                     decl.type->array_len > 0u && decl.type->elem != NULL &&
                                     (decl.type->elem->kind == WASMICC_CX_STRUCT ||
                                      decl.type->elem->kind == WASMICC_CX_UNION) &&
                                     decl.type->elem->cls != NULL &&
                                     (decl.type->elem->cls->has_user_ctor ||
                                      decl.type->elem->cls->def_ctor_sym != NULL));
                int brace_lval_init = 0;
                if (!has_paren && !has_brace && is_cls_ty && decl.type->cls != NULL &&
                    init != NULL && init->kind != WASMICC_CXEXPR_INIT_LIST) {
                    int same_or_der = (init->type != NULL &&
                                       (wasmicc_cx_type_equal_unqual(init->type, decl.type) ||
                                        cx_is_derived(init->type, decl.type)));
                    if (!same_or_der) {
                        copy_init_arg = init;
                    } else if ((cx_is_lvalue_expr(init) || init->is_xvalue) &&
                               (cx_type_needs_copy_move_ctor(decl.type, init->is_xvalue) ||
                                decl.type->cls->has_user_move_ctor ||
                                decl.type->cls->has_user_move_assign)) {
                        copy_init_arg = init;
                    }
                }
                if (has_brace && is_cls_ty && decl.type->cls != NULL &&
                    !decl.type->cls->has_user_ctor && init != NULL && init->kind == WASMICC_CXEXPR_INIT_LIST) {
                    size_t bi;
                    for (bi = 0u; bi < init->as.init_list.item_count; ++bi) {
                        const wasmicc_cx_init_item *it = &init->as.init_list.items[bi];
                        if (it->target_type != NULL && cx_type_is_record(it->target_type) &&
                            it->value != NULL && (cx_is_lvalue_expr(it->value) || it->value->is_xvalue) &&
                            cx_type_needs_copy_move_ctor(it->target_type, it->value->is_xvalue)) {
                            brace_lval_init = 1;
                            break;
                        }
                    }
                }
                wasmicc_cx_stmt *vd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, decl.span);
                vd->as.var_decl.sym = sym;
                vd->as.var_decl.init = (has_paren || arr_ctor_init || copy_init_arg != NULL || brace_lval_init) ? NULL : init;
                cx_append_stmt(p, stmts, cnt, cap, vd);
                if (ds.is_constexpr && sym != NULL && is_cls_ty && !has_paren &&
                    init != NULL && init->kind == WASMICC_CXEXPR_INIT_LIST) {
                    cx_ce_eval_const_struct(p->arena, sym, decl.type, NULL, init);
                }
                if (has_paren && cls_has_ctor) {
                    wasmicc_cx_expr *sid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, decl.span);
                    wasmicc_cx_stmt *cs;
                    sid->as.ident.sym = sym; sid->type = decl.type;
                    cs = cx_emit_object_init_stmts(p, cx_make_addr_of(p, sid, decl.span), decl.type, cargs, cacnt, decl.span);
                    if (ds.is_constexpr && cs != NULL) cx_ce_eval_const_struct(p->arena, sym, decl.type, cs, NULL);
                    if (cs != NULL) cx_append_stmt(p, stmts, cnt, cap, cs);
                } else if (copy_init_arg != NULL) {
                    wasmicc_cx_expr *sid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, decl.span);
                    wasmicc_cx_stmt *cs;
                    sid->as.ident.sym = sym; sid->type = decl.type;
                    cs = cx_emit_object_init_stmts_ex(
                        p, cx_make_addr_of(p, sid, decl.span), decl.type, &copy_init_arg, 1u, 0, decl.span);
                    if (cs != NULL) cx_append_stmt(p, stmts, cnt, cap, cs);
                } else if (brace_lval_init) {
                    size_t bi;
                    for (bi = 0u; bi < init->as.init_list.item_count; ++bi) {
                        const wasmicc_cx_init_item *it = &init->as.init_list.items[bi];
                        wasmicc_cx_expr *sid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, decl.span);
                        wasmicc_cx_expr *mem = cx_alloc_expr(p, WASMICC_CXEXPR_MEMBER, decl.span);
                        sid->as.ident.sym = sym; sid->type = decl.type;
                        if (it->field != NULL && it->field->name != NULL) {
                            mem->as.member.base = sid;
                            mem->as.member.field_name = it->field->name;
                            mem->as.member.field = it->field;
                            mem->type = it->target_type;
                            if (it->target_type != NULL && cx_type_is_record(it->target_type) &&
                                it->value != NULL && cx_type_needs_copy_move_ctor(it->target_type, it->value->is_xvalue)) {
                                wasmicc_cx_expr *iv = it->value;
                                wasmicc_cx_stmt *cs = cx_emit_object_init_stmts_ex(
                                    p, cx_make_addr_of(p, mem, decl.span), it->target_type, &iv, 1u, 0, decl.span);
                                if (cs != NULL) cx_append_stmt(p, stmts, cnt, cap, cs);
                            } else if (it->value != NULL) {
                                wasmicc_cx_expr *asn = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, decl.span);
                                wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, decl.span);
                                asn->as.binary.op = WASMICC_CBIN_ASSIGN; asn->as.binary.lhs = mem; asn->as.binary.rhs = it->value;
                                asn->type = it->target_type; es->as.expr_stmt.expr = asn;
                                cx_append_stmt(p, stmts, cnt, cap, es);
                            }
                        }
                    }
                } else if (arr_ctor_init) {
                    uint32_t k;
                    for (k = 0u; k < decl.type->array_len; ++k) {
                        wasmicc_cx_expr *sid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, decl.span);
                        wasmicc_cx_expr *idx = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, decl.span);
                        wasmicc_cx_expr *el = cx_alloc_expr(p, WASMICC_CXEXPR_INDEX, decl.span);
                        wasmicc_cx_expr *iv = (k < init->as.init_list.item_count)
                            ? init->as.init_list.items[k].value : NULL;
                        wasmicc_cx_stmt *cs;
                        sid->as.ident.sym = sym; sid->type = decl.type;
                        idx->as.int_lit.val = (int64_t)k; idx->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                        el->as.index_op.base = sid; el->as.index_op.index = idx; el->type = decl.type->elem;
                        cs = cx_emit_object_init_stmts(
                            p, cx_make_addr_of(p, el, decl.span), decl.type->elem,
                            iv != NULL ? &iv : NULL, iv != NULL ? 1u : 0u, decl.span);
                        if (cs != NULL) cx_append_stmt(p, stmts, cnt, cap, cs);
                    }
                } else if (!has_brace && init == NULL && decl.type != NULL &&
                           decl.type->kind == WASMICC_CX_ARRAY && decl.type->array_len > 0u &&
                           decl.type->elem != NULL &&
                           (decl.type->elem->kind == WASMICC_CX_STRUCT || decl.type->elem->kind == WASMICC_CX_UNION) &&
                           decl.type->elem->cls != NULL &&
                           (decl.type->elem->cls->has_user_ctor || decl.type->elem->cls->def_ctor_sym != NULL)) {
                    uint32_t k;
                    for (k = 0u; k < decl.type->array_len; ++k) {
                        wasmicc_cx_expr *sid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, decl.span);
                        wasmicc_cx_expr *idx = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, decl.span);
                        wasmicc_cx_expr *el = cx_alloc_expr(p, WASMICC_CXEXPR_INDEX, decl.span);
                        wasmicc_cx_stmt *cs;
                        sid->as.ident.sym = sym; sid->type = decl.type;
                        idx->as.int_lit.val = (int64_t)k; idx->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                        el->as.index_op.base = sid; el->as.index_op.index = idx; el->type = decl.type->elem;
                        cs = cx_emit_object_init_stmts(
                            p, cx_make_addr_of(p, el, decl.span), decl.type->elem, NULL, 0u, decl.span);
                        if (cs != NULL) cx_append_stmt(p, stmts, cnt, cap, cs);
                    }
                }
                if (!ds.is_static && wasmicc_cx_type_has_dtor(decl.type)) {
                    cx_register_scope_dtor(p, sym, decl.type);
                }
                if (decl_temp_cnt > 0u) {
                    size_t ti;
                    for (ti = decl_temp_cnt; ti > 0u; --ti) {
                        const cx_temp_item *it = &decl_temps[ti - 1u];
                        wasmicc_cx_expr *a_id, *t_id;
                        wasmicc_cx_stmt *d_s, *if_s;
                        if (decl_temp_elided != NULL && decl_temp_elided[ti - 1u]) continue;
                        a_id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, decl.span);
                        t_id = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, decl.span);
                        a_id->as.ident.sym = it->active_sym;
                        a_id->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                        t_id->as.ident.sym = it->sym;
                        t_id->type = it->ty;
                        d_s = cx_emit_dtor_call_stmt(p, cx_make_addr_of(p, t_id, decl.span), it->ty, decl.span);
                        if (d_s != NULL) {
                            if_s = cx_alloc_stmt(p, WASMICC_CXSTMT_IF, decl.span);
                            if_s->as.if_stmt.cond = a_id;
                            if_s->as.if_stmt.then_branch = d_s;
                            cx_append_stmt(p, stmts, cnt, cap, if_s);
                        }
                    }
                }
            }
        }
        if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
    }
    cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after declaration", "insert ';'");
}

wasmicc_cx_stmt *cx_parse_block(cx_parser *p)
{
    wasmicc_cx_stmt *blk = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, cx_peek(p)->span);
    wasmicc_cx_stmt **stmts = NULL;
    size_t cnt = 0u, cap = 0u;

    cx_expect_punct(p, WASMICC_CPPPUNCT_LBRACE, "expected '{'", "insert '{'");
    cx_push_scope(p);
    while (!cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_RBRACE)) {
        size_t loop_start = p->pos;
        skip_attributes(p);
        if (cx_at_punct(p, WASMICC_CPPPUNCT_RBRACE)) break;
        if (cx_at_kw(p, WASMICC_CPPKW_USING)) {
            parse_using(p);
        } else if (cx_at_kw(p, WASMICC_CPPKW_STATIC_ASSERT)) {
            parse_static_assert(p);
        } else if (cx_is_type_start(p)) {
            parse_decl_into(p, &stmts, &cnt, &cap);
        } else {
            cx_append_stmt(p, &stmts, &cnt, &cap, parse_stmt(p));
        }
        if (p->panic) cx_sync_stmt(p);
        if (p->pos == loop_start && !cx_at_eof(p)) cx_advance(p);
    }
    cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACE, "expected '}'", "insert '}'");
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
    tu->decls[tu->decl_count++] = d;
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

static wasmicc_cx_member *cx_match_class_ctor_decl(const wasmicc_cx_type *rec, const wasmicc_cx_type *fty)
{
    size_t i;
    if (rec == NULL || rec->cls == NULL || fty == NULL) return NULL;
    for (i = 0u; i < rec->cls->member_count; ++i) {
        wasmicc_cx_member *m = &rec->cls->members[i];
        if (m->kind == WASMICC_CXMEM_CTOR && m->type != NULL &&
            m->type->param_count == fty->param_count) {
            size_t k;
            int eq = 1;
            for (k = 0u; k < fty->param_count; ++k) {
                if (!wasmicc_cx_type_equal_unqual(m->type->params[k], fty->params[k])) { eq = 0; break; }
            }
            if (eq) return m;
        }
    }
    return NULL;
}

static wasmicc_cx_member *cx_match_class_method_decl(
    const wasmicc_cx_type *rec, const char *name, const wasmicc_cx_type *fty,
    int is_const_m, int rq, int is_conv)
{
    size_t i;
    if (rec == NULL || rec->cls == NULL) return NULL;
    for (i = 0u; i < rec->cls->member_count; ++i) {
        wasmicc_cx_member *m = &rec->cls->members[i];
        if (m->kind == WASMICC_CXMEM_METHOD && m->type != NULL && m->type->kind == WASMICC_CX_FUNC &&
            m->is_conversion == is_conv &&
            ((is_conv && fty != NULL && m->type->ret != NULL &&
              wasmicc_cx_type_equal_unqual(m->type->ret, fty->ret)) ||
             (!is_conv && name != NULL && m->name != NULL && strcmp(m->name, name) == 0)) &&
            (int)m->is_const_method == is_const_m && (int)m->ref_qual == rq &&
            fty != NULL && m->type->param_count == fty->param_count) {
            size_t k;
            int eq = 1;
            for (k = 0u; k < fty->param_count; ++k) {
                if (!wasmicc_cx_type_equal_unqual(m->type->params[k], fty->params[k])) { eq = 0; break; }
            }
            if (eq) return m;
        }
    }
    return NULL;
}

void cx_parse_top_decl(cx_parser *p, wasmicc_cx_tu *tu, size_t *tu_cap)
{
    skip_attributes(p);
    if (cx_match_punct(p, WASMICC_CPPPUNCT_SEMI)) return;

    if (cx_at_kw(p, WASMICC_CPPKW_USING)) {
        parse_using(p);
        return;
    }
    if (cx_at_kw(p, WASMICC_CPPKW_STATIC_ASSERT)) {
        parse_static_assert(p);
        return;
    }
    if (cx_at_kw(p, WASMICC_CPPKW_TEMPLATE)) {
        cx_parse_template_decl(p, tu, tu_cap);
        return;
    }

    /* Out-of-class constructor C::C(...) or destructor C::~C() */
    if (cx_peek(p)->kind == WASMICC_TOK_IDENT && cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
        cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_COLONCOLON) {
        wasmicc_cx_type *rec = cx_lookup_tag(p, cx_peek(p)->text);
        if (rec != NULL && rec->cls != NULL &&
            ((cx_peek_n(p, 2u)->kind == WASMICC_TOK_PUNCT && cx_peek_n(p, 2u)->subkind == WASMICC_CPPPUNCT_TILDE) ||
             (cx_peek_n(p, 2u)->kind == WASMICC_TOK_IDENT && rec->tag != NULL &&
              strcmp(cx_peek_n(p, 2u)->text, rec->tag) == 0))) {
            cx_advance(p); /* C */
            cx_advance(p); /* :: */
            if (cx_match_punct(p, WASMICC_CPPPUNCT_TILDE)) {
                wasmicc_cx_member *dm = cx_find_class_member(rec, rec->tag, WASMICC_CXMEM_DTOR);
                if (cx_peek(p)->kind == WASMICC_TOK_IDENT) cx_advance(p);
                cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
                if (cx_at_kw(p, WASMICC_CPPKW_VOID)) cx_advance(p);
                cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
                if (dm != NULL && cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                    cx_skip_braced_range(p, &dm->body_start, &dm->body_end);
                    parse_method_body(p, rec, dm);
                } else {
                    cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                }
                return;
            } else {
                cx_declarator cdecl;
                wasmicc_cx_member *cm;
                cx_parse_declarator(p, wasmicc_cx_type_prim(WASMICC_CX_VOID), 0, &cdecl);
                cm = cx_match_class_ctor_decl(rec, cdecl.type);
                if (cm != NULL) {
                    cm->param_names = cdecl.param_names;
                    cm->param_count = cdecl.param_count;
                    if (cx_match_punct(p, WASMICC_CPPPUNCT_COLON)) {
                        cm->init_start = p->pos;
                        while (!cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                            if (cx_peek(p)->kind == WASMICC_TOK_IDENT) cx_advance(p);
                            if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) skip_balanced_any_parens(p, WASMICC_CPPPUNCT_LPAREN, WASMICC_CPPPUNCT_RPAREN);
                            else if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) skip_balanced_any_parens(p, WASMICC_CPPPUNCT_LBRACE, WASMICC_CPPPUNCT_RBRACE);
                            else cx_advance(p);
                            cx_match_punct(p, WASMICC_CPPPUNCT_COMMA);
                        }
                        cm->init_end = p->pos;
                    }
                    if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                        cx_skip_braced_range(p, &cm->body_start, &cm->body_end);
                        parse_method_body(p, rec, cm);
                    } else {
                        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                    }
                    return;
                }
            }
        }
    }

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
                    cx_error_at(p, cx_peek(p)->span, "expected namespace name", NULL);
                    cx_sync_stmt(p);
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
            cx_parse_top_decl(p, tu, tu_cap);
            if (p->panic) cx_sync_stmt(p);
            if (p->pos == loop_start && !cx_at_eof(p)) cx_advance(p);
        }
        cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACE, "expected '}' after namespace", "insert '}'");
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
                cx_parse_top_decl(p, tu, tu_cap);
                if (p->panic) cx_sync_stmt(p);
                if (p->pos == loop_start && !cx_at_eof(p)) cx_advance(p);
            }
            p->in_extern_c = saved;
            cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACE, "expected '}'", "insert '}'");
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
        const char *ns_parts[16];
        size_t ns_cnt = 0u;
        int in_anon = cx_ns_has_anon_ancestor(p->cur_ns);
        cx_collect_ns_parts(p->cur_ns, ns_parts, &ns_cnt);
        cx_parse_decl_specs(p, &ds);
        if (cx_match_punct(p, WASMICC_CPPPUNCT_SEMI)) return;

        /* Out-of-class method or static data definition: T C::m(...) / T C<...>::var = ... */
        if (cx_peek(p)->kind == WASMICC_TOK_IDENT &&
            ((cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT && cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_COLONCOLON) ||
             (cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT && cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LT))) {
            wasmicc_cx_type *rec = NULL;
            size_t rec_save = p->pos;
            int rec_save_pg = p->pending_gt;
            int is_tmpl_oom = 0;
            if (cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LT) {
                cx_template_def *otd = cx_lookup_template(p, cx_peek(p)->text);
                if (otd != NULL && otd->kind == CXTMPL_CLASS) {
                    wasmicc_span osp = cx_advance(p)->span;
                    rec = cx_parse_and_instantiate_tmpl_type(p, otd, osp);
                    if (rec == NULL || !cx_match_punct(p, WASMICC_CPPPUNCT_COLONCOLON)) {
                        p->pos = rec_save;
                        p->pending_gt = rec_save_pg;
                        rec = NULL;
                    } else {
                        is_tmpl_oom = 1;
                    }
                }
            } else {
                rec = cx_lookup_tag(p, cx_peek(p)->text);
                if (rec != NULL) {
                    cx_advance(p); /* C */
                    cx_advance(p); /* :: */
                }
            }
            if (rec != NULL && rec->cls != NULL &&
                (cx_peek(p)->kind == WASMICC_TOK_IDENT ||
                 (cx_peek(p)->kind == WASMICC_TOK_KEYWORD &&
                  cx_peek(p)->subkind == WASMICC_CPPKW_OPERATOR))) {
                const char *mname = cx_peek(p)->kind == WASMICC_TOK_IDENT ? cx_peek(p)->text : NULL;
                wasmicc_cx_member *cm = mname != NULL ? cx_find_class_member(rec, mname, -1) : NULL;
                int is_op = (cx_peek(p)->kind == WASMICC_TOK_KEYWORD &&
                             cx_peek(p)->subkind == WASMICC_CPPKW_OPERATOR);
                if (cm != NULL || is_op) {
                    if ((cm != NULL && cm->kind == WASMICC_CXMEM_METHOD) || is_op) {
                        cx_declarator mdecl;
                        int is_const_m = 0, rq = 0, is_conv = 0;
                        wasmicc_cx_member *matched = NULL;
                        if (is_op && !(cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT ||
                                       (cx_peek_n(p, 1u)->kind == WASMICC_TOK_KEYWORD &&
                                        (cx_peek_n(p, 1u)->subkind == WASMICC_CPPKW_NEW ||
                                         cx_peek_n(p, 1u)->subkind == WASMICC_CPPKW_DELETE ||
                                         (cx_peek_n(p, 1u)->subkind >= WASMICC_CPPKW_ALT_AND &&
                                          cx_peek_n(p, 1u)->subkind <= WASMICC_CPPKW_ALT_XOR_EQ))))) {
                            const wasmicc_cx_type *conv_ty;
                            cx_advance(p); /* operator */
                            conv_ty = cx_parse_typename(p);
                            cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
                            cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
                            is_conv = 1;
                            mdecl.type = wasmicc_cx_type_func(p->arena, conv_ty, NULL, 0u, 0);
                            mdecl.param_names = NULL;
                            mdecl.param_count = 0u;
                            mdecl.name = "operator";
                        } else {
                            cx_parse_declarator(p, ds.type, 0, &mdecl);
                        }
                        if (cx_match_kw(p, WASMICC_CPPKW_CONST)) is_const_m = 1;
                        if (cx_match_punct(p, WASMICC_CPPPUNCT_ANDAND)) rq = 2;
                        else if (cx_match_punct(p, WASMICC_CPPPUNCT_AMP)) rq = 1;
                        matched = cx_match_class_method_decl(rec, mdecl.name, mdecl.type, is_const_m, rq, is_conv);
                        if (matched != NULL) cm = matched;
                        if (cm != NULL && cm->kind == WASMICC_CXMEM_METHOD) {
                            cm->param_names = mdecl.param_names;
                            cm->param_count = mdecl.param_count;
                            if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                                cx_skip_braced_range(p, &cm->body_start, &cm->body_end);
                                parse_method_body(p, rec, cm);
                            } else {
                                cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                            }
                            return;
                        }
                    }
                    if (cm->kind == WASMICC_CXMEM_STATIC_VAR) {
                        for (;;) {
                            cx_declarator vdecl;
                            wasmicc_cx_expr *init = NULL;
                            wasmicc_cx_decl *d;
                            cx_parse_declarator(p, ds.type, 0, &vdecl);
                            if (cm->sym != NULL) {
                                cm->sym->type = vdecl.type;
                                if (is_tmpl_oom) cm->sym->is_inline = 1;
                            }
                            if (cx_match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
                                init = cx_parse_initializer(p, &vdecl.type);
                                if (vdecl.type != NULL && wasmicc_cx_type_is_ref(vdecl.type) && init != NULL) {
                                    init = cx_bind_ref_arg(p, vdecl.type, init, vdecl.span);
                                }
                                if (cm->sym != NULL) cm->sym->type = vdecl.type;
                            }
                            d = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
                            d->kind = WASMICC_CXDECL_GLOBAL_VAR;
                            d->sym = cm->sym;
                            d->span = vdecl.span;
                            d->init = cx_is_static_init_const(init) ? init : NULL;
                            cx_append_tu_decl(p, tu, d, tu_cap);
                            if (init != NULL && !cx_is_static_init_const(init)) {
                                wasmicc_cx_expr *sid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, vdecl.span);
                                wasmicc_cx_expr *asn = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, vdecl.span);
                                wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, vdecl.span);
                                sid->as.ident.sym = cm->sym; sid->type = cm->sym->type;
                                asn->as.binary.op = WASMICC_CBIN_ASSIGN; asn->as.binary.lhs = sid; asn->as.binary.rhs = init; asn->type = cm->sym->type;
                                es->as.expr_stmt.expr = asn;
                                cx_add_init_stmt(p, es);
                            }
                            if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
                            if (cx_peek(p)->kind == WASMICC_TOK_IDENT &&
                                cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                                cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_COLONCOLON) {
                                wasmicc_cx_type *nrec = cx_lookup_tag(p, cx_peek(p)->text);
                                wasmicc_cx_member *ncm = (nrec != NULL && cx_peek_n(p, 2u)->kind == WASMICC_TOK_IDENT)
                                    ? cx_find_class_member(nrec, cx_peek_n(p, 2u)->text, -1) : NULL;
                                if (ncm != NULL && ncm->kind == WASMICC_CXMEM_STATIC_VAR) {
                                    cx_advance(p);
                                    cx_advance(p);
                                    cm = ncm;
                                }
                            }
                        }
                        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                        return;
                    }
                }
            }
        }

        for (;;) {
            cx_declarator decl;
            cx_parse_declarator(p, ds.type, 0, &decl);
            if (decl.name == NULL) {
                cx_error_at(p, cx_peek(p)->span, "expected identifier in declaration", NULL);
                cx_sync_stmt(p);
                return;
            }
            if (ds.is_typedef) {
                cx_insert_sym(p, decl.name, decl.type, WASMICC_CXSYM_TYPEDEF, decl.span);
            } else if (decl.type != NULL && decl.type->kind == WASMICC_CX_FUNC) {
                int true_ec = p->in_extern_c || (ns_cnt == 0u && !in_anon && strcmp(decl.name, "main") == 0);
                const char *mname = true_ec
                    ? decl.name
                    : wasmicc_cx_mangle_func(p->arena, ns_parts, ns_cnt, decl.name, decl.type);
                wasmicc_cx_sym *sym = cx_lookup_func_by_mangled(p->scope, mname);
                wasmicc_cx_decl *d;
                if (sym == NULL) {
                    sym = cx_insert_sym(p, decl.name, decl.type, WASMICC_CXSYM_FUNC, decl.span);
                    if (sym != NULL) {
                        sym->mangled_name = mname;
                        sym->is_static = ds.is_static || in_anon;
                        sym->is_inline = ds.is_inline || ds.is_constexpr;
                        sym->is_constexpr = ds.is_constexpr;
                        sym->is_extern_c = true_ec;
                    }
                } else {
                    if (ds.is_inline || ds.is_constexpr) sym->is_inline = 1;
                    if (ds.is_constexpr) sym->is_constexpr = 1;
                    if (ds.is_static || in_anon) sym->is_static = 1;
                }
                if (sym != NULL && decl.default_args != NULL && decl.param_count > 0u) {
                    size_t k;
                    if (sym->default_args == NULL || sym->default_arg_count < decl.param_count) {
                        wasmicc_cx_expr **nd = (wasmicc_cx_expr **)wasmicc_arena_calloc(
                            p->arena, decl.param_count, sizeof(wasmicc_cx_expr *));
                        if (sym->default_args != NULL && sym->default_arg_count > 0u) {
                            memcpy(nd, sym->default_args, sym->default_arg_count * sizeof(wasmicc_cx_expr *));
                        }
                        sym->default_args = nd;
                        sym->default_arg_count = decl.param_count;
                    }
                    for (k = 0u; k < decl.param_count; ++k) {
                        if (decl.default_args[k] != NULL) sym->default_args[k] = decl.default_args[k];
                    }
                }
                d = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
                d->kind = WASMICC_CXDECL_FUNC;
                d->sym = sym;
                d->span = decl.span;
                if (ns_cnt == 0u && !in_anon && strcmp(decl.name, "main") == 0 && !ds.is_static) {
                    d->export_name = "main";
                }
                if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                    size_t k;
                    const char *saved_fn = p->cur_func_name;
                    int saved_da = p->deduce_ret_auto;
                    const wasmicc_cx_type *saved_drt = p->deduced_ret_type;
                    d->param_count = decl.param_count;
                    if (decl.param_count > 0u) {
                        d->params = (wasmicc_cx_sym **)wasmicc_arena_alloc(
                            p->arena, decl.param_count * sizeof(wasmicc_cx_sym *));
                    }
                    p->cur_func_name = decl.name;
                    cx_push_scope_kind(p, CXSCOPE_FUNC);
                    for (k = 0u; k < decl.param_count; ++k) {
                        const char *pn = decl.param_names != NULL ? decl.param_names[k] : NULL;
                        wasmicc_span psp = decl.param_spans != NULL ? decl.param_spans[k] : decl.span;
                        wasmicc_cx_sym *ps;
                        if (pn == NULL) pn = cx_fmt_temp_name(p, "_arg", p->temp_counter++);
                        ps = cx_insert_sym(p, pn, decl.type->params[k], WASMICC_CXSYM_PARAM, psp);
                        d->params[k] = ps;
                    }
                    if (ds.is_auto && !decl.has_trailing_ret) {
                        p->deduce_ret_auto = ds.is_decltype_auto ? 2 : 1;
                        p->deduced_ret_type = NULL;
                        p->cur_ret_type = NULL;
                    } else {
                        p->deduce_ret_auto = 0;
                        p->deduced_ret_type = NULL;
                        p->cur_ret_type = decl.type->ret;
                    }
                    d->body = cx_parse_block(p);
                    if (sym != NULL && sym->is_constexpr) sym->constexpr_decl = d;
                    if (ds.is_auto && !decl.has_trailing_ret && sym != NULL) {
                        const wasmicc_cx_type *rt = p->deduced_ret_type != NULL
                            ? p->deduced_ret_type : wasmicc_cx_type_prim(WASMICC_CX_VOID);
                        sym->type = wasmicc_cx_type_func(
                            p->arena, rt, decl.type->params, decl.type->param_count, decl.type->is_variadic);
                    }
                    p->deduce_ret_auto = saved_da;
                    p->deduced_ret_type = saved_drt;
                    p->cur_ret_type = NULL;
                    cx_pop_scope(p);
                    p->cur_func_name = saved_fn;
                    cx_append_tu_decl(p, tu, d, tu_cap);
                    return;
                }
                cx_append_tu_decl(p, tu, d, tu_cap);
            } else {
                wasmicc_cx_expr *init = NULL;
                wasmicc_cx_expr **cargs = NULL;
                size_t cacnt = 0u, cacap = 0u;
                int has_paren = 0;
                int is_cls_ty = (decl.type != NULL &&
                                 (decl.type->kind == WASMICC_CX_STRUCT || decl.type->kind == WASMICC_CX_UNION));
                int cls_has_ctor = (is_cls_ty && decl.type->cls != NULL &&
                                    (decl.type->cls->has_user_ctor || decl.type->cls->def_ctor_sym != NULL));
                wasmicc_cx_sym *sym;
                wasmicc_cx_decl *d;
                const char *mname = p->in_extern_c
                    ? decl.name
                    : wasmicc_cx_mangle_var(p->arena, ns_parts, ns_cnt, decl.name);

                if (cx_match_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
                    has_paren = 1;
                    while (!cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_RPAREN)) {
                        wasmicc_cx_expr *a = cx_parse_assign(p);
                        if (cacnt == cacap) {
                            size_t nc = cacap == 0u ? 4u : cacap * 2u;
                            wasmicc_cx_expr **na = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_expr *));
                            if (cacnt > 0u) memcpy(na, cargs, cacnt * sizeof(wasmicc_cx_expr *));
                            cargs = na; cacap = nc;
                        }
                        cargs[cacnt++] = a;
                        if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
                    }
                    cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
                    if (!is_cls_ty && cacnt >= 1u) {
                        init = cx_decay(p, cargs[0]);
                        has_paren = 0;
                    }
                } else if (is_cls_ty && decl.type->cls != NULL && decl.type->cls->has_user_ctor && cx_match_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                    has_paren = 1;
                    while (!cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_RBRACE)) {
                        wasmicc_cx_expr *a = cx_parse_assign(p);
                        if (cacnt == cacap) {
                            size_t nc = cacap == 0u ? 4u : cacap * 2u;
                            wasmicc_cx_expr **na = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_expr *));
                            if (cacnt > 0u) memcpy(na, cargs, cacnt * sizeof(wasmicc_cx_expr *));
                            cargs = na; cacap = nc;
                        }
                        cargs[cacnt++] = a;
                        if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
                    }
                    cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACE, "expected '}'", "insert '}'");
                } else if (cx_match_punct(p, WASMICC_CPPPUNCT_ASSIGN) || cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                    init = cx_parse_initializer(p, &decl.type);
                } else if (cls_has_ctor && !ds.is_extern) {
                    has_paren = 1;
                }
                if (ds.is_auto) {
                    decl.type = cx_deduce_auto_type(p, &ds, decl.type, init);
                }
                if (decl.type != NULL && wasmicc_cx_type_is_ref(decl.type) && init != NULL) {
                    init = cx_bind_ref_arg(p, decl.type, init, decl.span);
                }
                sym = cx_lookup_sym_in(p->scope, decl.name);
                if (sym == NULL) {
                    sym = cx_insert_sym(p, decl.name, decl.type, WASMICC_CXSYM_GLOBAL, decl.span);
                } else {
                    sym->type = decl.type;
                }
                if (sym != NULL) {
                    sym->mangled_name = mname;
                    sym->is_static = ds.is_static || in_anon;
                    sym->is_extern = ds.is_extern;
                    sym->is_inline = ds.is_inline;
                    sym->is_constexpr = ds.is_constexpr;
                    if (decl.type != NULL && decl.type->is_const && init != NULL &&
                        cx_eval_int(init, &sym->const_int_val)) {
                        sym->has_const_int = 1;
                        if (ds.is_constexpr && init->kind != WASMICC_CXEXPR_INT_LIT &&
                            !wasmicc_cx_type_is_ref(decl.type) && !is_cls_ty) {
                            wasmicc_cx_expr *lit = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, decl.span);
                            lit->as.int_lit.val = sym->const_int_val;
                            lit->type = wasmicc_cx_type_unqual(p->arena, decl.type);
                            init = lit;
                        }
                    }
                }
                d = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
                d->kind = WASMICC_CXDECL_GLOBAL_VAR;
                d->sym = sym;
                d->span = decl.span;
                d->init = (!has_paren && cx_is_static_init_const(init)) ? init : NULL;
                cx_append_tu_decl(p, tu, d, tu_cap);

                if (ds.is_constexpr && sym != NULL && is_cls_ty && !has_paren &&
                    init != NULL && init->kind == WASMICC_CXEXPR_INIT_LIST) {
                    cx_ce_eval_const_struct(p->arena, sym, decl.type, NULL, init);
                }
                if (!ds.is_extern) {
                    if (has_paren && cls_has_ctor) {
                        wasmicc_cx_expr *sid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, decl.span);
                        wasmicc_cx_stmt *cs;
                        sid->as.ident.sym = sym; sid->type = decl.type;
                        cs = cx_emit_object_init_stmts(
                            p, cx_make_addr_of(p, sid, decl.span), decl.type, cargs, cacnt, decl.span);
                        if (ds.is_constexpr && cs != NULL) cx_ce_eval_const_struct(p->arena, sym, decl.type, cs, NULL);
                        cx_add_init_stmt(p, cs);
                    } else if (init != NULL && !cx_is_static_init_const(init)) {
                        wasmicc_cx_expr *sid = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, decl.span);
                        wasmicc_cx_expr *asn = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, decl.span);
                        wasmicc_cx_stmt *es = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, decl.span);
                        sid->as.ident.sym = sym; sid->type = decl.type;
                        asn->as.binary.op = WASMICC_CBIN_ASSIGN; asn->as.binary.lhs = sid; asn->as.binary.rhs = init; asn->type = decl.type;
                        es->as.expr_stmt.expr = asn;
                        cx_add_init_stmt(p, es);
                    }
                    if (wasmicc_cx_type_has_dtor(decl.type)) {
                        wasmicc_cx_sym *dsym = cx_synth_global_dtor_fn(p, sym, decl.type, decl.span);
                        wasmicc_cx_expr **aa = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_expr *));
                        wasmicc_cx_expr *did = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, decl.span);
                        wasmicc_cx_stmt *ae = cx_alloc_stmt(p, WASMICC_CXSTMT_EXPR, decl.span);
                        did->as.ident.sym = dsym; did->type = dsym->type;
                        aa[0] = cx_make_addr_of(p, did, decl.span);
                        ae->as.expr_stmt.expr = cx_make_call_expr(p, cx_get_rt_atexit(p), aa, 1u, decl.span);
                        cx_add_init_stmt(p, ae);
                    }
                }
            }
            if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
        }
        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after declaration", "insert ';'");
    }
}

int wasmicc_cx_parse(
    wasmicc_arena *arena,
    wasmicc_diag_list *diags,
    const wasmicc_tok *toks,
    size_t tok_count,
    wasmicc_cx_tu *out_tu
)
{
    cx_parser p;
    size_t cap = 0u;
    if (arena == NULL || toks == NULL || out_tu == NULL) return 0;

    memset(&p, 0, sizeof(p));
    p.arena = arena;
    p.diags = diags;
    p.toks = toks;
    p.count = tok_count;
    p.pack_elem_cursor = -1;
    cx_push_scope(&p);
    p.global_scope = p.scope;
    p.global_ns = (cx_namespace *)wasmicc_arena_calloc(arena, 1u, sizeof(cx_namespace));
    p.global_ns->scope = p.global_scope;
    p.cur_ns = p.global_ns;

    memset(out_tu, 0, sizeof(*out_tu));
    out_tu->arena = arena;
    p.cur_tu = out_tu;
    p.cur_tu_cap = &cap;

    while (!cx_at_eof(&p)) {
        size_t loop_start = p.pos;
        cx_parse_top_decl(&p, out_tu, &cap);
        if (p.panic) cx_sync_stmt(&p);
        if (p.pos == loop_start && !cx_at_eof(&p)) cx_advance(&p);
    }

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
