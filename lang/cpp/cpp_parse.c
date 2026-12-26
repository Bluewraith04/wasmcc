#include "cpp_parse.h"
#include "cpp_internal.h"
#include "cpp_mangle.h"

#include <string.h>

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
static const wasmicc_cx_type *parse_record_spec(cx_parser *p, int is_union, int is_class);
static wasmicc_cx_expr *parse_braced_list(cx_parser *p);
static int is_simple_type_kw(const wasmicc_tok *t);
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
    int is_float = 0, is_long = 0;

    if (n > 0u && (s[n - 1u] == 'f' || s[n - 1u] == 'F')) {
        is_float = 1;
        n--;
    } else if (n > 0u && (s[n - 1u] == 'l' || s[n - 1u] == 'L')) {
        is_long = 1;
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
        e->type = wasmicc_cx_type_prim(is_float ? WASMICC_CX_FLOAT : is_long ? WASMICC_CX_LDOUBLE : WASMICC_CX_DOUBLE);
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
    e->type = wasmicc_cx_type_prim(is_float ? WASMICC_CX_FLOAT : is_long ? WASMICC_CX_LDOUBLE : WASMICC_CX_DOUBLE);
    return e;
}

/* The character type that the prefix of a character or string literal selects. */
static wasmicc_cx_type_kind literal_char_kind(const wasmicc_tok *t)
{
    if (t->text[0] == 'L') return WASMICC_CX_WCHAR;
    if (t->text[0] == 'U') return WASMICC_CX_CHAR32;
    if (t->text[0] == 'u' && t->text_len > 1u && t->text[1] != '8') return WASMICC_CX_CHAR16;
    return WASMICC_CX_CHAR;
}

/* Reads one character of a literal; *out_is_cp says it is a code point and not a code unit. */
static uint32_t read_literal_char(const char *s, size_t end, size_t *pos, int *out_is_cp)
{
    size_t i = *pos;
    unsigned char ch = (unsigned char)s[i];
    *out_is_cp = 0;
    if (ch == '\\' && i + 1u < end && (s[i + 1u] == 'u' || s[i + 1u] == 'U')) {
        int left = s[i + 1u] == 'u' ? 4 : 8;
        uint32_t v = 0u;
        for (i += 2u; left > 0 && i < end && hex_val(s[i]) >= 0; --left) v = (v << 4u) | (uint32_t)hex_val(s[i++]);
        *pos = i;
        *out_is_cp = 1;
        return v;
    }
    if (ch >= 0xc0u) {
        int extra = ch >= 0xf0u ? 3 : ch >= 0xe0u ? 2 : 1;
        uint32_t v = ch & (0x3fu >> extra);
        for (++i; extra > 0 && i < end && ((unsigned char)s[i] & 0xc0u) == 0x80u; --extra) {
            v = (v << 6u) | ((unsigned char)s[i++] & 0x3fu);
        }
        *pos = i;
        *out_is_cp = 1;
        return v;
    }
    return decode_escape(s, end, pos);
}

static wasmicc_cx_expr *parse_char_lit(cx_parser *p, const wasmicc_tok *t)
{
    wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
    wasmicc_cx_type_kind kind = literal_char_kind(t);
    size_t pos = 0u;
    size_t end = t->text_len > 0u ? t->text_len - 1u : 0u;
    uint32_t v = 0u;
    int n = 0, is_cp = 0;
    while (pos < t->text_len && t->text[pos] != '\'') pos++;
    if (pos < end) pos++;
    for (; pos < end; ++n) {
        uint32_t c = read_literal_char(t->text, end, &pos, &is_cp);
        v = n > 0 && kind == WASMICC_CX_CHAR ? (v << 8u) | (c & 0xffu) : c;
    }
    if (n == 0) cx_error_always(p, t->span, "empty character literal", NULL);
    if (kind != WASMICC_CX_CHAR && n > 1) {
        cx_error_always(p, t->span, "a wide character literal holds one character", NULL);
    }
    if (kind == WASMICC_CX_CHAR && is_cp && v > 0x7fu) {
        cx_error_always(p, t->span, "character does not fit in type 'char'", NULL);
    }
    if (kind == WASMICC_CX_CHAR && n > 1) {
        kind = WASMICC_CX_INT;
        e->as.int_lit.val = (int32_t)v;
    } else if (kind == WASMICC_CX_CHAR) {
        e->as.int_lit.val = (int8_t)(v & 0xffu);
    } else if (kind == WASMICC_CX_WCHAR) {
        e->as.int_lit.val = (int32_t)v;
    } else {
        e->as.int_lit.val = kind == WASMICC_CX_CHAR16 ? (int64_t)(v & 0xffffu) : (int64_t)v;
    }
    e->type = wasmicc_cx_type_prim(kind);
    return e;
}

typedef struct lit_buf {
    char *bytes;
    size_t len;
    size_t cap;
} lit_buf;

/* Appends v as unit little-endian bytes. */
static void put_unit(cx_parser *p, lit_buf *b, uint32_t v, size_t unit)
{
    size_t k;
    if (b->len + unit > b->cap) {
        size_t nc = b->cap == 0u ? 64u : b->cap * 2u;
        char *nb = (char *)wasmicc_arena_alloc(p->arena, nc);
        if (nb == NULL) return;
        if (b->len > 0u) memcpy(nb, b->bytes, b->len);
        b->bytes = nb;
        b->cap = nc;
    }
    for (k = 0u; k < unit; ++k) b->bytes[b->len++] = (char)((v >> (8u * k)) & 0xffu);
}

/* Appends one character in UTF-8, UTF-16 or UTF-32, as the unit size asks. */
static void put_literal_char(cx_parser *p, lit_buf *b, uint32_t v, int is_cp, size_t unit)
{
    if (unit == 1u && is_cp && v >= 0x80u) {
        int extra = v >= 0x10000u ? 3 : v >= 0x800u ? 2 : 1;
        put_unit(p, b, ((0xff00u >> (extra + 1)) & 0xffu) | (v >> (6 * extra)), 1u);
        while (extra-- > 0) put_unit(p, b, 0x80u | ((v >> (6 * extra)) & 0x3fu), 1u);
    } else if (unit == 2u && is_cp && v >= 0x10000u) {
        put_unit(p, b, 0xd800u + ((v - 0x10000u) >> 10u), 2u);
        put_unit(p, b, 0xdc00u + ((v - 0x10000u) & 0x3ffu), 2u);
    } else {
        put_unit(p, b, v, unit);
    }
}

/* Parses adjacent string literals into one; as.str_lit.len leaves out the last zero byte. */
static wasmicc_cx_expr *parse_str_lit(cx_parser *p)
{
    wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_STR_LIT, cx_peek(p)->span);
    wasmicc_cx_type_kind kind = WASMICC_CX_CHAR;
    const wasmicc_cx_type *elem;
    lit_buf b = { NULL, 0u, 0u };
    size_t unit, k;
    int is_cp = 0;

    for (k = p->pos; k < p->count && p->toks[k].kind == WASMICC_TOK_STR_LIT; ++k) {
        wasmicc_cx_type_kind lk = literal_char_kind(&p->toks[k]);
        if (lk == WASMICC_CX_CHAR) continue;
        if (kind != WASMICC_CX_CHAR && kind != lk) {
            cx_error_always(p, p->toks[k].span, "adjacent string literals have different prefixes", NULL);
        }
        kind = lk;
    }
    elem = wasmicc_cx_type_prim(kind);
    unit = elem->c_type->size;

    while (cx_peek(p)->kind == WASMICC_TOK_STR_LIT) {
        const wasmicc_tok *st = cx_advance(p);
        const char *s = st->text;
        size_t pos = 0u, end = st->text_len > 0u ? st->text_len - 1u : 0u;
        while (pos < st->text_len && s[pos] != '"') pos++;
        if (pos > 0u && pos < end && s[pos - 1u] == 'R') {
            size_t open = pos + 1u;
            while (open < end && s[open] != '(') open++;
            end = end > open - pos ? end - (open - pos) : open;
            for (pos = open + 1u; pos < end;) {
                uint32_t v = (unsigned char)s[pos];
                is_cp = 0;
                if (v >= 0xc0u) v = read_literal_char(s, end, &pos, &is_cp);
                else pos++;
                put_literal_char(p, &b, v, is_cp, unit);
            }
        } else {
            for (++pos; pos < end;) {
                uint32_t v = read_literal_char(s, end, &pos, &is_cp);
                put_literal_char(p, &b, v, is_cp, unit);
            }
        }
    }
    put_unit(p, &b, 0u, unit);
    e->as.str_lit.bytes = b.bytes;
    e->as.str_lit.len = b.len - 1u;
    e->type = wasmicc_cx_type_array(
        p->arena, wasmicc_cx_type_qual(p->arena, elem, 1, 0), (uint32_t)(b.len / unit));
    return e;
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

static wasmicc_cx_expr *parse_full_expr(cx_parser *p)
{
    size_t mark = p->full_temp_count;
    wasmicc_span sp = cx_peek(p)->span;
    wasmicc_cx_expr *e = parse_expr(p);
    return cx_wrap_full_expr_temps(p, e, mark, 1, sp);
}

/* Parses the condition of a statement. */
static wasmicc_cx_expr *parse_condition(cx_parser *p)
{
    size_t mark = p->full_temp_count;
    wasmicc_span sp = cx_peek(p)->span;
    wasmicc_cx_expr *e = cx_decay(p, cx_coerce_contextual_bool(p, parse_expr(p), sp));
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
static void cx_keep_fn_pack(cx_parser *p, wasmicc_cx_member *m, const cx_declarator *decl)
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
    const cx_deferred *d;
    cx_inst_ctx ctx;
    wasmicc_span sp;
    if (e == NULL || e->kind != WASMICC_CXEXPR_DEFERRED) return e;
    d = (const cx_deferred *)e->as.deferred;
    sp = e->span;
    cx_inst_enter(p, &ctx, d->ns, d->cls, p->soft_mode);
    p->scope = d->scope;
    p->pos = d->pos;
    p->cur_this_sym = this_sym;
    p->in_unevaluated = ctx.in_unevaluated;
    e = parse_init_value(p);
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
    size_t close, end;
    if (t[k].kind == WASMICC_TOK_KEYWORD && t[k].subkind == WASMICC_CPPKW_TYPENAME) k++;
    if (is_simple_type_kw(&t[k])) {
        while (is_simple_type_kw(&t[k])) k++;
    } else {
        for (;;) {
            if (t[k].kind == WASMICC_TOK_PUNCT && t[k].subkind == WASMICC_CPPPUNCT_COLONCOLON) k++;
            if (t[k].kind != WASMICC_TOK_IDENT) return 0;
            k++;
            if (t[k].kind == WASMICC_TOK_PUNCT && t[k].subkind == WASMICC_CPPPUNCT_LT &&
                cx_skip_tmpl_angle_pos(p, k, &end)) {
                k = end;
            }
            if (t[k].kind != WASMICC_TOK_PUNCT || t[k].subkind != WASMICC_CPPPUNCT_COLONCOLON) break;
        }
    }
    if (t[k].kind != WASMICC_TOK_PUNCT) return 0;
    if (t[k].subkind == WASMICC_CPPPUNCT_LBRACE) return 1;
    if (t[k].subkind != WASMICC_CPPPUNCT_LPAREN) return 0;
    k++;
    close = find_closing(p, k, WASMICC_CPPPUNCT_LPAREN, WASMICC_CPPPUNCT_RPAREN);
    if (close + 1u >= p->count) return 0;
    if (t[close + 1u].kind != WASMICC_TOK_PUNCT) return 1;
    switch ((wasmicc_cpp_punct_id)t[close + 1u].subkind) {
    case WASMICC_CPPPUNCT_COMMA:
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
    return !is_type_start_at(p, k - p->pos);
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

    cx_bind_fn_pack(p, decl != NULL ? decl : (const cx_declarator *)m->fn_decl, params != NULL && !m->is_static ? params + 1 : params);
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
    const char *parts[16];
    size_t cnt = 0u, i;
    const char *mname;
    wasmicc_cx_sym *sym;
    wasmicc_cx_sym **nh;
    cx_collect_ns_parts(p->cur_ns, parts, &cnt);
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

/* Parses what follows "friend" in a class: a class, a function or a function definition. */
static void parse_friend(cx_parser *p, wasmicc_cx_type *ty)
{
    cx_decl_specs ds;
    cx_declarator decl;
    wasmicc_cx_sym *sym;
    size_t start = p->pos, k;
    if ((cx_at_kw(p, WASMICC_CPPKW_CLASS) || cx_at_kw(p, WASMICC_CPPKW_STRUCT)) &&
        cx_peek_n(p, 2u)->kind == WASMICC_TOK_PUNCT && cx_peek_n(p, 2u)->subkind == WASMICC_CPPPUNCT_SEMI) {
        int is_class = cx_at_kw(p, WASMICC_CPPKW_CLASS);
        cx_scope *saved_sc = p->scope;
        const wasmicc_cx_type *ft;
        cx_advance(p);
        while (p->scope->class_scope != NULL && p->scope->parent != NULL) p->scope = p->scope->parent;
        ft = parse_record_spec(p, 0, is_class);
        p->scope = saved_sc;
        if (ft != NULL) add_friend_class(p, ty->cls, ft);
        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
        return;
    }
    cx_parse_decl_specs(p, &ds);
    if (cx_match_punct(p, WASMICC_CPPPUNCT_SEMI)) {
        if (ds.type != NULL && ds.type->cls != NULL) add_friend_class(p, ty->cls, ds.type);
        return;
    }
    cx_parse_declarator(p, ds.type, 0, &decl);
    if (decl.name == NULL || decl.type == NULL || decl.type->kind != WASMICC_CX_FUNC) {
        cx_error_at(p, cx_peek(p)->span, "expected a class or function after 'friend'", NULL);
        return;
    }
    cx_add_friend_name(p, ty->cls, decl.name);
    (void)cx_match_kw(p, WASMICC_CPPKW_CONST);
    for (k = start + 1u; k < p->pos; ++k) {
        if (p->toks[k].kind == WASMICC_TOK_IDENT && strcmp(p->toks[k].text, decl.name) == 0 &&
            p->toks[k - 1u].kind == WASMICC_TOK_PUNCT &&
            p->toks[k - 1u].subkind == WASMICC_CPPPUNCT_COLONCOLON) {
            cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
            return; /* a member of another class, already declared there */
        }
    }
    sym = declare_friend_fn(p, &ds, &decl);
    add_friend_sym(p, ty->cls, sym);
    if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        size_t body_end = 0u;
        cx_fn_body *b = (cx_fn_body *)wasmicc_arena_calloc(p->arena, 1u, sizeof(cx_fn_body));
        b->sym = sym;
        b->scope = p->scope;
        b->ns = p->cur_ns;
        b->decl = decl;
        b->is_auto = ds.is_auto && !decl.has_trailing_ret;
        b->is_decltype_auto = ds.is_decltype_auto;
        b->has_body = 1;
        b->desc = decl.name;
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
    return p->inst_depth > 0u && p->cur_func_name == NULL;
}

/* Parses the body of a member function now, or keeps it until the function is used. */
void cx_finish_method_body(cx_parser *p, wasmicc_cx_type *rec, wasmicc_cx_member *m)
{
    cx_fn_body *b;
    if (m->sym == NULL || m->body_end <= m->body_start) return;
    if (!bodies_are_lazy(p) || m->is_virtual || m->sym->is_virtual || m->is_auto_ret ||
        m->kind == WASMICC_CXMEM_DTOR) {
        cx_parse_method_body(p, rec, m, NULL);
        return;
    }
    b = (cx_fn_body *)wasmicc_arena_calloc(p->arena, 1u, sizeof(cx_fn_body));
    b->sym = m->sym;
    b->rec = rec;
    b->member = (wasmicc_cx_member *)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_member));
    *b->member = *m;
    b->scope = p->scope;
    b->ns = p->cur_ns;
    b->has_body = 1;
    b->body_pos = m->body_start;
    b->desc = p->inst_stack[p->inst_depth - 1u].desc;
    b->span = p->inst_stack[p->inst_depth - 1u].span;
    m->sym->fn_body = b;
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
                parse_friend(p, ty);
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
                    cx_keep_fn_pack(p, cm, &cdecl);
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
                            for (i = 0u; fds.type->cls != NULL && i < fds.type->cls->member_count; ++i) {
                                wasmicc_cx_member *cm;
                                if (fds.type->cls->members[i].kind != WASMICC_CXMEM_FIELD) continue;
                                cm = cx_add_class_member(p, ty->cls);
                                *cm = fds.type->cls->members[i];
                                cm->access = access;
                                cm->owner_class = ty; /* reached through the unnamed field */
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
                        wasmicc_cx_expr **sargs;
                        size_t sacnt;
                        cx_init_form sform;
                        int has_init = cx_parse_init_clause(p, &sargs, &sacnt, &sform);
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
                        ssym->is_inline = fds.is_inline || fds.is_constexpr || has_init;
                        ssym->is_constexpr = fds.is_constexpr;
                        if (ssym->is_inline) cx_define_global(p, ssym, sargs, sacnt, sform, mdecl.span);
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
                        if (cx_match_punct(p, WASMICC_CPPPUNCT_COLON)) {
                            int64_t bval = 0;
                            wasmicc_cx_expr *be = cx_parse_cond(p);
                            (void)cx_eval_int(be, &bval);
                            is_bf = 1;
                            bw = (uint8_t)bval;
                        } else if (cx_match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
                            dinit = parse_member_default(p);
                        } else if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                            dinit = parse_member_default(p);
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
                    cx_finish_method_body(p, ty, &ty->cls->members[i]);
                }
            }
            for (i = 0u; p->inst_depth == 0u && i < ty->cls->friend_sym_count; ++i) {
                cx_complete_fn(p, ty->cls->friend_syms[i]);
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
            } else if (p->soft_mode == CXSOFT_PLACEHOLDER &&
                       cx_range_is_dependent(p, p->pos, find_closing(
                           p, p->pos, WASMICC_CPPPUNCT_LPAREN, WASMICC_CPPPUNCT_RPAREN))) {
                p->pos = find_closing(p, p->pos, WASMICC_CPPPUNCT_LPAREN, WASMICC_CPPPUNCT_RPAREN);
                base = wasmicc_cx_type_tparam(p->arena, -1, "decltype");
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
            if (!cx_at_punct(p, WASMICC_CPPPUNCT_RBRACKET) && !skip_dependent_bound(p, &len, &len_tp)) {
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
                    (is_type_start_at(p, 1u) && !first_arg_is_expression(p, p->pos + 1u)))) {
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
                            else if (stk->subkind == WASMICC_CPPPUNCT_RSHIFT && scan_ad > 0) scan_ad -= scan_ad > 1 ? 2 : 1;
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
            if (ty->kind == WASMICC_CX_VOID) cx_error_always(p, sp, "cannot form a reference to void", NULL);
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

void cx_check_assign_types(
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
    int braced = cx_match_punct(p, WASMICC_CPPPUNCT_LBRACE);
    wasmicc_cpp_punct_id close_p = braced ? WASMICC_CPPPUNCT_RBRACE : WASMICC_CPPPUNCT_RPAREN;
    if (!braced) cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
    if (ty != NULL && (cx_type_is_record(ty) || ty->kind == WASMICC_CX_ARRAY)) {
        wasmicc_cx_expr **args = NULL;
        size_t acnt = 0u;
        if (ty->cls != NULL && ty->cls->is_abstract) {
            cx_error_always(p, sp, "cannot instantiate abstract class", NULL);
        }
        cx_parse_arg_list(p, close_p, &args, &acnt);
        ty = cx_complete_array(p, ty, args, acnt);
        return cx_make_object(p, ty, args, acnt, braced ? CXINIT_LIST : CXINIT_DIRECT, sp);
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
        if (ty != NULL && cx_type_is_record(ty)) return cx_make_object(p, ty, &arg, 1u, CXINIT_DIRECT, t->span);
        return cx_make_cast(p, ty, cx_decay(p, arg), t->span);
    }
    if (cx_at_kw(p, WASMICC_CPPKW_TYPENAME) || cx_at_kw(p, WASMICC_CPPKW_DECLTYPE)) {
        cx_decl_specs ds;
        cx_parse_decl_specs(p, &ds);
        return parse_temp_or_cast(p, ds.type, t->span);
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

        if (strcmp(t->text, "__func__") == 0) {
            cx_advance(p);
            return parse_func_name(p, t->span);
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
                        } else if (((cm->kind == WASMICC_CXMEM_METHOD && cm->sym != NULL) ||
                                    cm->kind == WASMICC_CXMEM_TEMPLATE) &&
                                   p->cur_class->cls != NULL && (cm->is_static || p->cur_this_sym != NULL)) {
                            wasmicc_cx_sym **mc = NULL;
                            size_t mcnt = 0u, mcap = 0u;
                            cx_template_def *mtd = cx_find_class_member_template(p->cur_class, t->text);
                            cx_collect_hierarchy_methods(p->cur_class, t->text, &mc, &mcnt, &mcap, p->arena);
                            if (mtd != NULL && mtd->kind != CXTMPL_FUNC) mtd = NULL;
                            if (mcnt > 0u || mtd != NULL) {
                                wasmicc_cx_expr *th = NULL;
                                wasmicc_cx_expr *oe = cx_alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, t->span);
                                if (p->cur_this_sym != NULL) {
                                    th = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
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
                cx_template_def *ftd = NULL;
                cx_collect_lexical_cands(p, t->text, &cands, &cnt, &cap, &ftd);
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
            cx_parse_method_body(p, closure_ty, cm, NULL);
        }

        {
            wasmicc_cx_expr **vals = (wasmicc_cx_expr **)wasmicc_arena_calloc(
                p->arena, cap_cnt + 1u, sizeof(wasmicc_cx_expr *));
                for (ci_k = 0u; ci_k < cap_cnt; ++ci_k) {
                    wasmicc_cx_expr *val = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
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
                        val = caps[ci_k].init_expr;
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
                        val = oid;
                    }
                    vals[ci_k] = val;
                }
            return cx_make_object(p, closure_ty, vals, cap_cnt, CXINIT_LIST, t->span);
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
        cargs[k + 1u] = cx_convert_arg(p, pt, raw_args[k]);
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
static wasmicc_cx_expr *object_of_rvalue(cx_parser *p, wasmicc_cx_expr *e, wasmicc_span sp)
{
    const wasmicc_cx_type *ref = wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_qual(p->arena, e->type, 1, 0));
    wasmicc_cx_expr *d = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
    d->as.unary.op = WASMICC_CUNOP_DEREF;
    d->as.unary.operand = cx_make_cast(p, wasmicc_cx_type_ptr(p->arena, e->type), cx_bind_ref_arg(p, ref, e, sp), sp);
    d->type = e->type;
    return d;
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
            cx_parse_arg_list(p, WASMICC_CPPPUNCT_RPAREN, &raw_args, &acnt);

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
                        const char *sug = cx_find_similar_sym(p, e->as.overload_set.fn_name);
                        cx_error_always(p, e->span, "use of undeclared identifier", sug);
                        e = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                        continue;
                    }
                    e = cx_resolve_and_build_call_tmpl(
                        p, cands, cnt, tmpls,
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
                    const wasmicc_cx_type *pt = fty != NULL && fty->kind == WASMICC_CX_FUNC && k < fty->param_count
                        ? fty->params[k] : NULL;
                    args[k] = cx_convert_arg(p, pt, raw_args[k]);
                    if (pt != NULL) cx_check_assign_types(p, pt, args[k], args[k]->span);
                }
                n->as.call.callee = e;
                n->as.call.args = args;
                n->as.call.arg_count = acnt;
                n->type = (fty != NULL && fty->kind == WASMICC_CX_FUNC && fty->ret != NULL)
                    ? fty->ret : wasmicc_cx_type_prim(WASMICC_CX_INT);
                e = cx_finish_call(p, n);
            }
        } else if (cx_match_punct(p, WASMICC_CPPPUNCT_DOT) || cx_match_punct(p, WASMICC_CPPPUNCT_ARROW)) {
            int is_arrow = (cx_peek_n(p, -1)->subkind == WASMICC_CPPPUNCT_ARROW);
            const wasmicc_tok *mt;
            const wasmicc_cx_type *rec, *urec = NULL, *qual_rec = NULL;
            const wasmicc_cx_type *ft = NULL;
            const wasmicc_c_field *cf = NULL;
            const wasmicc_cx_member *cm = NULL;
            int is_qual = 0, of_rvalue = 0;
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
                            size_t ecnt = 0u, mcap = 0u;
                            wasmicc_cx_expr *oe = cx_alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, msp);
                            wasmicc_cx_expr *bthis = is_arrow ? cx_decay(p, e)
                                : (cx_is_lvalue_expr(e) ? cx_make_addr_of(p, e, sp)
                                   : cx_bind_ref_arg(p, wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_qual(p->arena, urec, 1, 0)), e, sp));
                            cx_check_member_access_combined(p, owner, cm, comb_acc, msp);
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
                                cx_template_def *mtd = cx_find_class_member_template(lrec, mname);
                                wasmicc_cx_targ_desc *ea = NULL;
                                size_t ecnt = 0u;
                                if (mtd != NULL && cx_at_punct(p, WASMICC_CPPPUNCT_LT)) {
                                    cx_parse_tmpl_arg_list(p, mtd->next_overload == NULL ? mtd : NULL, &ea, &ecnt, msp);
                                }
                                cx_collect_hierarchy_methods(lrec, mname, &mc, &mcnt, &mcap, p->arena);
                                if (cm->is_static && mcnt == 1u && mtd == NULL) {
                                    wasmicc_cx_expr *si = cx_alloc_expr(p, WASMICC_CXEXPR_IDENT, msp);
                                    si->as.ident.sym = cm->sym;
                                    si->type = cm->sym->type;
                                    e = si;
                                    continue;
                                }
                                {
                                    wasmicc_cx_expr *oe = cx_alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, msp);
                                    wasmicc_cx_expr *bthis = cm->is_static && mcnt == 1u && mtd == NULL ? NULL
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
                        e = object_of_rvalue(p, e, msp);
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
                            e = of_rvalue ? cx_make_xvalue_wrap(p, n, msp) : n;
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
                e = of_rvalue ? cx_make_xvalue_wrap(p, n, sp) : n;
            }
        } else if (cx_match_punct(p, WASMICC_CPPPUNCT_INC) || cx_match_punct(p, WASMICC_CPPPUNCT_DEC)) {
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
            }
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
    cx_init_form form = CXINIT_DEFAULT;
    wasmicc_cx_stmt **stmts = NULL;
    size_t scnt = 0u, scap = 0u;
    cx_stmt_list out;
    uint32_t esz;
    out.stmts = &stmts;
    out.cnt = &scnt;
    out.cap = &scap;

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
    }
    if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN) || cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        cx_parse_init_clause(p, &args, &acnt, &form);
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

        {
            size_t ak;
            for (ak = 0u; ak < acnt; ++ak) {
                wasmicc_cx_expr *idx_e = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                wasmicc_cx_expr *elem = cx_alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
                idx_e->as.int_lit.val = (int64_t)ak;
                idx_e->type = ulong_ty;
                elem->as.index_op.base = np_id;
                elem->as.index_op.index = idx_e;
                elem->type = ety;
                cx_init_object(p, &out, elem, &args[ak], 1u, CXINIT_COPY, sp);
            }
        }
        if (form != CXINIT_DEFAULT || cx_has_default_init(ety)) {
            wasmicc_cx_sym *ni_sym = cx_new_local(p, "_ni", ulong_ty);
            wasmicc_cx_stmt *for_s = cx_alloc_stmt(p, WASMICC_CXSTMT_FOR, sp);
            wasmicc_cx_stmt *body = cx_alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
            wasmicc_cx_expr *zero = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
            wasmicc_cx_expr *cond = cx_alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            wasmicc_cx_expr *step = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            wasmicc_cx_expr *elem = cx_alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
            size_t bcap = 0u, mark = p->full_temp_count;
            cx_stmt_list inner;
            inner.stmts = &body->as.block.stmts;
            inner.cnt = &body->as.block.count;
            inner.cap = &bcap;
            zero->as.int_lit.val = (int64_t)acnt; zero->type = ulong_ty;
            for_s->as.for_stmt.init = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
            for_s->as.for_stmt.init->as.var_decl.sym = ni_sym;
            for_s->as.for_stmt.init->as.var_decl.init = zero;
            cond->as.binary.op = WASMICC_CBIN_LT;
            cond->as.binary.lhs = cx_ident_of(p, ni_sym, sp);
            cond->as.binary.rhs = n_id;
            cond->type = wasmicc_cx_type_prim(WASMICC_CX_BOOL);
            step->as.unary.op = WASMICC_CUNOP_PRE_INC;
            step->as.unary.operand = cx_ident_of(p, ni_sym, sp);
            step->type = ulong_ty;
            elem->as.index_op.base = np_id;
            elem->as.index_op.index = cx_ident_of(p, ni_sym, sp);
            elem->type = ety;
            cx_init_object(p, &inner, elem, NULL, 0u, form == CXINIT_DEFAULT ? form : CXINIT_LIST, sp);
            cx_finish_temps(p, mark, &inner, 0u, sp);
            for_s->as.for_stmt.cond = cond;
            for_s->as.for_stmt.step = step;
            for_s->as.for_stmt.body = body;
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

        {
            wasmicc_cx_expr *obj = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            obj->as.unary.op = WASMICC_CUNOP_DEREF;
            obj->as.unary.operand = np_id;
            obj->type = ety;
            cx_init_object(p, &out, obj, args, acnt, form, sp);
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
        if (is_overloadable(opnd->type)) {
            wasmicc_cx_expr *res = cx_try_overloaded_op(p, is_inc ? "operator++" : "operator--", &opnd, 1u, sp);
            if (res != NULL) return res;
        }
        {
            wasmicc_cx_expr *n = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            n->as.unary.operand = cx_as_object(p, opnd);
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
            return cx_make_addr_of(p, opnd, sp);
        }
    }
    if (cx_match_punct(p, WASMICC_CPPPUNCT_STAR)) {
        wasmicc_cx_expr *opnd = parse_cast(p);
        if (is_overloadable(opnd->type)) {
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
        if (is_overloadable(opnd->type)) {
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
        if (is_overloadable(opnd->type)) {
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
        if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN) && is_type_start_at(p, 1u)) {
            wasmicc_cx_expr *n = cx_alloc_expr(p, WASMICC_CXEXPR_SIZEOF_TYPE, sp);
            cx_advance(p);
            n->as.sizeof_op.target_type = cx_parse_typename(p);
            cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            n->type = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
            return n;
        } else {
            wasmicc_cx_expr *n = cx_alloc_expr(p, WASMICC_CXEXPR_SIZEOF_EXPR, sp);
            size_t mark = p->full_temp_count;
            p->in_unevaluated++;
            n->as.sizeof_op.expr = parse_unary(p);
            p->in_unevaluated--;
            p->full_temp_count = mark;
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
                wasmicc_cx_expr *arg = parse_cast(p);
                return cx_make_object(p, ty, &arg, 1u, CXINIT_DIRECT, sp);
            }
            return cx_make_cast(p, ty, parse_cast(p), sp);
        }
        p->pos = saved_pos;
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
    th = parse_expr(p);
    cx_expect_punct(p, WASMICC_CPPPUNCT_COLON, "expected ':' in ternary expression", "insert ':'");
    el = cx_parse_assign(p);
    if (th->type != NULL && el->type != NULL && wasmicc_cx_type_equal_unqual(th->type, el->type) &&
        ((cx_is_lvalue_expr(th) && cx_is_lvalue_expr(el)) || (th->is_xvalue && el->is_xvalue)) &&
        th->kind != WASMICC_CXEXPR_STR_LIT && el->kind != WASMICC_CXEXPR_STR_LIT &&
        th->kind != WASMICC_CXEXPR_OVERLOAD_SET && th->type->kind != WASMICC_CX_FUNC &&
        !cx_eval_int(th, &val) && !cx_eval_int(el, &val)) {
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
    if (wasmicc_cx_type_is_arith(th->type) && wasmicc_cx_type_is_arith(el->type)) {
        n->type = wasmicc_cx_type_usual_arith(p->arena, th->type, el->type);
    } else if (th->is_null_const && el->type->kind == WASMICC_CX_PTR) {
        n->type = el->type;
    } else {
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

wasmicc_cx_expr *cx_parse_assign(cx_parser *p)
{
    wasmicc_cx_expr *lhs = cx_parse_cond(p);
    wasmicc_c_binop op;
    if (peek_assignop(p, &op)) {
        wasmicc_span sp = cx_peek(p)->span;
        wasmicc_cx_expr *rhs;
        const char *opname = cx_binop_to_opname(op);
        cx_advance(p);
        rhs = op == WASMICC_CBIN_ASSIGN && cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)
            ? parse_braced_list(p) : cx_parse_assign(p);
        if (rhs != NULL && rhs->kind == WASMICC_CXEXPR_OVERLOAD_SET) {
            rhs = cx_coerce_overload_for_target(p, rhs, lhs->type);
        }
        if (opname != NULL) {
            wasmicc_cx_expr *op_args[2] = { lhs, rhs };
            wasmicc_cx_expr *res = cx_try_overloaded_op(p, opname, op_args, 2u, sp);
            if (res != NULL) return res;
        }
        if (rhs->kind == WASMICC_CXEXPR_BRACED_INIT) rhs = cx_materialize_braced_arg(p, rhs, lhs->type);
        lhs = cx_as_object(p, lhs);
        rhs = cx_decay(p, cx_coerce_for_target(p, lhs->type, rhs, sp));
        if (op == WASMICC_CBIN_ASSIGN) {
            cx_check_assign_types(p, lhs->type, rhs, sp);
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

static wasmicc_cx_expr *parse_expr(cx_parser *p)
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
            cx_error_always(p, sp, "unresolved name in using-declaration", NULL);
            cx_sync_stmt(p);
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

static wasmicc_cx_stmt *parse_stmt(cx_parser *p);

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
        p->deduced_ret_type = deduce_return_expr_type(p, e, p->deduce_ret_auto);
        p->cur_ret_type = p->deduced_ret_type;
    }
    rt = p->cur_ret_type != NULL ? p->cur_ret_type : e->type;
    cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after return", "insert ';'");
    if (rt->kind == WASMICC_CX_VOID) {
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
        e = return_object(p, rt, e, sp);
    } else {
        e = cx_convert_arg(p, rt, e);
        cx_check_assign_types(p, rt, e, sp);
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
    cx_extend_list_arrays(p, mark);
    cx_finish_temps(p, mark, out, start, sp);
}

/* Declares one local variable; value is its initialiser unless that follows in the program. */
static wasmicc_cx_sym *declare_local(
    cx_parser *p, const cx_decl_specs *ds, cx_declarator *decl, wasmicc_cx_expr *value, size_t mark,
    const cx_stmt_list *out)
{
    wasmicc_cx_expr **args = &value;
    size_t acnt = 1u;
    cx_init_form form = CXINIT_COPY;
    int late = ds->is_auto || ds->ctad_td != NULL, has_init = value != NULL;
    wasmicc_cx_sym *sym = late ? NULL : cx_insert_sym(p, decl->name, decl->type, WASMICC_CXSYM_LOCAL, decl->span);
    if (value == NULL) has_init = cx_parse_init_clause(p, &args, &acnt, &form);
    decl->type = cx_complete_decl_type(p, ds, decl->type, &args, &acnt, &form, decl->span);
    if (late) sym = cx_insert_sym(p, decl->name, decl->type, WASMICC_CXSYM_LOCAL, decl->span);
    if (sym == NULL) return NULL;
    sym->type = decl->type;
    sym->is_static = ds->is_static;
    sym->is_extern = ds->is_extern;
    sym->is_constexpr = ds->is_constexpr;
    if (!has_init && (ds->is_extern || decl->type->kind == WASMICC_CX_FUNC)) {
        wasmicc_cx_stmt *vd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, decl->span);
        vd->as.var_decl.sym = sym;
        cx_append_stmt(p, out->stmts, out->cnt, out->cap, vd);
        return sym;
    }
    if (cx_type_is_record(decl->type) && decl->type->cls != NULL && decl->type->cls->is_abstract) {
        cx_error_always(p, decl->span, "cannot declare variable of abstract class type", NULL);
    }
    init_local(p, out, sym, args, acnt, form, mark, decl->span);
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

/* Declares a structured binding; value is its initialiser unless that follows in the program. */
static void declare_bindings(
    cx_parser *p, const cx_decl_specs *ds, wasmicc_cx_expr *value, size_t mark, const cx_stmt_list *out)
{
    int ref = cx_match_punct(p, WASMICC_CPPPUNCT_AMP) ? 1 : cx_match_punct(p, WASMICC_CPPPUNCT_ANDAND) ? 2 : 0;
    wasmicc_span sp = cx_peek(p)->span;
    const wasmicc_tok *names[32];
    const wasmicc_cx_type *ty = ds->type;
    wasmicc_cx_sym *whole;
    wasmicc_cx_expr *obj;
    size_t n = 0u, k, parts;

    cx_advance(p); /* '[' */
    while (cx_peek(p)->kind == WASMICC_TOK_IDENT) {
        if (n == 32u) {
            cx_error_always(p, cx_peek(p)->span, "a structured binding can have at most 32 names", NULL);
            return;
        }
        names[n++] = cx_advance(p);
        if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
    }
    cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACKET, "expected ']' in structured binding", "insert ']'");
    if (value == NULL) {
        wasmicc_cx_expr **args;
        size_t acnt;
        cx_init_form form;
        if (!cx_parse_init_clause(p, &args, &acnt, &form) || acnt != 1u) {
            cx_error_at(p, sp, "a structured binding needs one initializer", NULL);
            return;
        }
        value = args[0];
    }
    if (ref == 1) ty = wasmicc_cx_type_lref(p->arena, ds->type);
    if (ref == 2) ty = wasmicc_cx_type_rref(p->arena, ds->type);
    ty = ref == 0 && value->type != NULL && value->type->kind == WASMICC_CX_ARRAY
        ? value->type : cx_deduce_auto_type(p, ds, ref == 0 ? NULL : ty, value);
    whole = cx_new_local(p, "_sb", ty);
    init_local(p, out, whole, &value, 1u, CXINIT_COPY, mark, sp);
    obj = use_var(p, whole, sp);
    ty = obj->type;
    if (ty->unqual_self != NULL && ty->kind != WASMICC_CX_ARRAY) ty = ty->unqual_self;
    parts = ty->kind == WASMICC_CX_ARRAY ? ty->array_len : cx_type_is_record(ty) ? ty->field_count : 0u;
    if (parts != n) cx_error_always(p, sp, "the number of names does not match the number of elements", NULL);
    for (k = 0u; k < n && k < parts; ++k) {
        wasmicc_cx_expr *part;
        wasmicc_cx_stmt *vd = cx_alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, names[k]->span);
        const wasmicc_cx_type *pt = ty->kind == WASMICC_CX_ARRAY ? ty->elem : ty->field_types[k];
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
        }
        part->type = pt;
        if (!wasmicc_cx_type_is_ref(pt)) {
            if (obj->type->is_const) pt = wasmicc_cx_type_qual(p->arena, pt, 1, 0);
            part->type = pt;
            /* a by-value part is only visible through its name, so a scalar can be a plain copy */
            if (ref != 0 || cx_type_is_record(pt) || pt->kind == WASMICC_CX_ARRAY) {
                pt = wasmicc_cx_type_lref(p->arena, pt);
                part = cx_bind_ref_arg(p, pt, part, names[k]->span);
            }
        }
        vd->as.var_decl.sym = cx_insert_sym(p, names[k]->text, pt, WASMICC_CXSYM_LOCAL, names[k]->span);
        vd->as.var_decl.init = part;
        cx_append_stmt(p, out->stmts, out->cnt, out->cap, vd);
    }
}

static void parse_decl_into(cx_parser *p, wasmicc_cx_stmt ***stmts, size_t *cnt, size_t *cap)
{
    cx_decl_specs ds;
    cx_stmt_list out;
    out.stmts = stmts;
    out.cnt = cnt;
    out.cap = cap;
    cx_parse_decl_specs(p, &ds);
    if (cx_match_punct(p, WASMICC_CPPPUNCT_SEMI)) return;
    if (at_bindings(p, &ds)) {
        declare_bindings(p, &ds, NULL, p->full_temp_count, &out);
        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after structured binding", "insert ';'");
        return;
    }
    do {
        cx_declarator decl;
        cx_parse_declarator(p, ds.type, 0, &decl);
        if (decl.name == NULL) break;
        if (ds.is_typedef) cx_insert_sym(p, decl.name, decl.type, WASMICC_CXSYM_TYPEDEF, decl.span);
        else (void)declare_local(p, &ds, &decl, NULL, p->full_temp_count, &out);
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
    if (!cx_is_type_start(p)) {
        if (want_bool) return parse_condition(p);
        e = cx_decay(p, parse_expr(p));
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
    if (cx_is_type_start(p)) {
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
    if (!cx_eval_int(cond, &cv)) {
        cx_error_at(p, cond->span, "the condition of 'if constexpr' is not a constant expression", NULL);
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
        cx_error_at(p, cx_peek(p)->span, "expected 'while' after 'do' body", NULL);
    }
    cx_expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
    s->as.while_stmt.cond = parse_condition(p);
    cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
    cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after do-while", "insert ';'");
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
        cx_error_always(p, sp, "this range has no begin() and end()", NULL);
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
    outer.stmts = &outer_stmts;
    outer.cnt = &ocnt;
    outer.cap = &ocap;
    body.stmts = &body_stmts;
    body.cnt = &bcnt;
    body.cap = &bcap;

    cx_push_scope(p);
    p->pos = colon_pos + 1u;
    p->pending_gt = 0;
    range = cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE) ? parse_braced_list(p) : parse_expr(p);
    cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')' after range-for expression", "insert ')'");
    body_pos = p->pos;
    if (range->kind == WASMICC_CXEXPR_BRACED_INIT) range = cx_list_value(p, range, sp);
    rt = wasmicc_cx_type_strip_ref(range->type);
    range = range_var(p, &outer, "_rng",
                      cx_is_lvalue_expr(range) ? wasmicc_cx_type_lref(p->arena, rt)
                      : range->is_xvalue ? wasmicc_cx_type_rref(p->arena, rt)
                      : wasmicc_cx_type_unqual(p->arena, rt), range, mark, sp);

    if (rt->kind == WASMICC_CX_ARRAY) {
        it = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        it->type = ul;
        lim = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        lim->as.int_lit.val = (int64_t)rt->array_len;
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
    if (rt->kind == WASMICC_CX_ARRAY) {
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
    cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
    if (bcnt > 0u) {
        leave_unless(p, &body, s->as.for_stmt.cond, sp);
        s->as.for_stmt.cond = NULL;
    }
    if (!cx_at_punct(p, WASMICC_CPPPUNCT_RPAREN)) s->as.for_stmt.step = parse_full_expr(p);
    cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
    s->as.for_stmt.body = close_stmt_scope(p, &body, parse_stmt(p), sp);
    return close_stmt_scope(p, &outer, s, sp);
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
    s->as.switch_stmt.expr = parse_cond_or_decl(p, &out, 0);
    cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
    cx_push_scope_kind(p, CXSCOPE_SWITCH);
    s->as.switch_stmt.body = parse_stmt(p);
    cx_pop_scope(p);
    return close_stmt_scope(p, &out, s, sp);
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
    if (cx_match_kw(p, WASMICC_CPPKW_RETURN)) return parse_return(p, sp);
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
    if (cx_match_kw(p, WASMICC_CPPKW_IF)) return parse_if(p, sp);
    if (cx_match_kw(p, WASMICC_CPPKW_WHILE)) return parse_while(p, sp);
    if (cx_match_kw(p, WASMICC_CPPKW_DO)) return parse_do(p, sp);
    if (cx_match_kw(p, WASMICC_CPPKW_FOR)) return parse_for(p, sp);
    if (cx_match_kw(p, WASMICC_CPPKW_SWITCH)) return parse_switch(p, sp);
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
                    cx_finish_method_body(p, rec, dm);
                } else {
                    cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                }
                return;
            } else {
                cx_declarator cdecl;
                wasmicc_cx_member *cm;
                int has_body;
                cx_parse_declarator(p, wasmicc_cx_type_prim(WASMICC_CX_VOID), 0, &cdecl);
                cm = cx_match_class_ctor_decl(rec, cdecl.type);
                if (cm != NULL) {
                    cm->param_names = cdecl.param_names;
                    cm->param_count = cdecl.param_count;
                    cx_keep_fn_pack(p, cm, &cdecl);
                    has_body = cx_at_punct(p, WASMICC_CPPPUNCT_COLON) || cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE);
                    cx_parse_member_body_range(p, cm);
                    if (has_body) cx_finish_method_body(p, rec, cm);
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
                            cx_keep_fn_pack(p, cm, &mdecl);
                            if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                                cx_skip_braced_range(p, &cm->body_start, &cm->body_end);
                                cx_finish_method_body(p, rec, cm);
                            } else {
                                cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                            }
                            return;
                        }
                    }
                    if (cm->kind == WASMICC_CXMEM_STATIC_VAR) {
                        for (;;) {
                            cx_declarator vdecl;
                            wasmicc_cx_expr **vargs;
                            size_t vacnt;
                            cx_init_form vform;
                            cx_inst_ctx ictx;
                            size_t after;
                            int after_gt;
                            cx_parse_declarator(p, ds.type, 0, &vdecl);
                            /* the initialiser may name members of the class */
                            cx_inst_enter(p, &ictx, NULL, rec, p->soft_mode);
                            if (cx_parse_init_clause(p, &vargs, &vacnt, &vform) || !cm->sym->is_constexpr) {
                                vdecl.type = cx_complete_decl_type(p, &ds, vdecl.type, &vargs, &vacnt, &vform, vdecl.span);
                                if (is_tmpl_oom) cm->sym->is_inline = 1;
                                if (vacnt > 0u || !cm->sym->has_const_int) {
                                    cm->sym->type = vdecl.type;
                                    cx_define_global(p, cm->sym, vargs, vacnt, vform, vdecl.span);
                                }
                            }
                            after = p->pos;
                            after_gt = p->pending_gt;
                            (void)cx_inst_leave(p, &ictx);
                            p->pos = after;
                            p->pending_gt = after_gt;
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
                wasmicc_cx_sym *sym = cx_find_declared_fn(p, mname);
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
                wasmicc_cx_expr **args;
                size_t acnt;
                cx_init_form form;
                int has_init;
                wasmicc_cx_sym *sym;
                const char *mname = p->in_extern_c
                    ? decl.name
                    : wasmicc_cx_mangle_var(p->arena, ns_parts, ns_cnt, decl.name);

                has_init = cx_parse_init_clause(p, &args, &acnt, &form);
                decl.type = cx_complete_decl_type(p, &ds, decl.type, &args, &acnt, &form, decl.span);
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
                    if (ds.is_extern && !has_init) cx_declare_global(p, sym, decl.span);
                    else cx_define_global(p, sym, args, acnt, form, decl.span);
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

    cx_complete_used_fns(&p, out_tu);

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
