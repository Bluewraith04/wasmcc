/* Literals: numbers, characters, strings and the user-defined literals made from them. */
#include "cpp_internal.h"

#include <stdlib.h>
#include <string.h>

/* ---------- Numbers, characters and strings ---------- */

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

/* Reads the first n characters of a whole number; too_large tells whether it needs more than 64 bits. */
static wasmicc_cx_expr *parse_int_lit(cx_parser *p, const wasmicc_tok *t, size_t n, int *too_large)
{
    wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
    const char *s = t->text;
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
    } else if (n >= 2u && s[0] == '0' && ((s[1] >= '0' && s[1] <= '9') || s[1] == '\'')) {
        base = 8;
        i = 1u;
    }
    *too_large = 0;
    while (i < n) {
        char c = s[i];
        int d;
        if (c == '\'') { i++; continue; }
        d = (base == 16) ? hex_val(c) : (c >= '0' && c <= '9' ? c - '0' : -1);
        if (d >= base) {
            wasmicc_span sp = t->span;
            sp.offset += (uint32_t)i;
            sp.length = 1u;
            cx_error_with(p, sp, base == 2 ? "'%1' does not belong in a binary number"
                                           : "'%1' does not belong in an octal number", NULL,
                          wasmicc_arena_strndup(p->arena, s + i, 1u), NULL, NULL);
        }
        if (d < 0 || d >= base) break;
        if (val > (UINT64_MAX - (uint64_t)d) / (uint64_t)base) *too_large = 1;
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
        if (val > 0xffffffffULL && (has_u || (base != 10 && val > 0x7fffffffffffffffULL))) {
            e->type = wasmicc_cx_type_prim(WASMICC_CX_ULLONG);
        } else if (val > 0xffffffffULL) {
            e->type = wasmicc_cx_type_prim(WASMICC_CX_LLONG);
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

/* Reads the first len characters of a floating-point number. */
static wasmicc_cx_expr *parse_float_lit(cx_parser *p, const wasmicc_tok *t, size_t len)
{
    wasmicc_cx_expr *e = cx_alloc_expr(p, WASMICC_CXEXPR_FLOAT_LIT, t->span);
    size_t n = 0u, i;
    char last = len > 0u ? t->text[len - 1u] : '0';
    int is_hex = len > 1u && (t->text[1] == 'x' || t->text[1] == 'X');
    int is_float = !is_hex && (last == 'f' || last == 'F'), is_long = last == 'l' || last == 'L';
    char *digits = (char *)wasmicc_arena_alloc(p->arena, len + 1u);
    if (is_hex && (last == 'f' || last == 'F')) is_float = memchr(t->text, 'p', len) != NULL || memchr(t->text, 'P', len) != NULL;
    for (i = 0u; i < len; ++i) {
        if (t->text[i] != '\'') digits[n++] = t->text[i];
    }
    if (is_float || is_long) n--;
    digits[n] = '\0';
    if (is_hex && strpbrk(digits, "pP") == NULL) {
        cx_error_at(p, t->span, "a hexadecimal floating-point literal needs an exponent", NULL);
    }
    e->as.float_lit.val = is_float ? (double)strtof(digits, NULL) : strtod(digits, NULL);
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
wasmicc_cx_expr *cx_parse_string(cx_parser *p)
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

/* ---------- User-defined literals ---------- */

/* Takes the suffix written directly behind a string or character literal, or returns NULL. */
static const char *match_suffix(cx_parser *p)
{
    const wasmicc_tok *t = cx_peek(p);
    if (t->kind != WASMICC_TOK_IDENT && t->kind != WASMICC_TOK_KEYWORD) return NULL;
    if ((t->flags & (WASMICC_TOK_SPACE | WASMICC_TOK_BOL)) != 0u) return NULL;
    return cx_advance(p)->text;
}

static int is_int_suffix(const char *s, size_t n)
{
    static const char *const known[] = { "", "u", "l", "ul", "lu", "ll", "LL", "ull", "llu", "uLL", "LLu" };
    char low[4];
    size_t i, k;
    if (n > 3u) return 0;
    for (i = 0u; i < n; ++i) low[i] = s[i] == 'U' ? 'u' : s[i];
    low[n] = '\0';
    for (k = 0u; k < sizeof(known) / sizeof(known[0]); ++k) {
        if (strcmp(low, known[k]) == 0) return 1;
    }
    for (i = 0u; i < n; ++i) if (low[i] == 'L') low[i] = 'l';
    return strcmp(low, "l") == 0 || strcmp(low, "ul") == 0 || strcmp(low, "lu") == 0;
}

/* The length of a number without its user-defined suffix. */
static size_t number_length(const wasmicc_tok *t)
{
    const char *s = t->text;
    size_t n = t->text_len, i = 0u;
    int is_hex = n > 1u && s[0] == '0' && (s[1] == 'x' || s[1] == 'X');
    int is_bin = n > 1u && s[0] == '0' && (s[1] == 'b' || s[1] == 'B');
    if (is_hex || is_bin) i = 2u;
    while (i < n && (s[i] == '\'' || s[i] == '.' || (is_hex ? hex_val(s[i]) >= 0 : s[i] >= '0' && s[i] <= '9'))) i++;
    if (i < n && (is_hex ? s[i] == 'p' || s[i] == 'P' : !is_bin && (s[i] == 'e' || s[i] == 'E'))) {
        i++;
        if (i < n && (s[i] == '+' || s[i] == '-')) i++;
        while (i < n && ((s[i] >= '0' && s[i] <= '9') || s[i] == '\'')) i++;
    }
    if (t->kind == WASMICC_TOK_INT_LIT) return is_int_suffix(s + i, n - i) ? n : i;
    if (n - i == 1u && strchr("fFlL", s[i]) != NULL) return n;
    return i;
}

static int takes_only(const wasmicc_cx_sym *fn, wasmicc_cx_type_kind kind)
{
    const wasmicc_cx_type *t = fn->type != NULL && fn->type->param_count == 1u ? fn->type->params[0] : NULL;
    return t != NULL && t->kind == kind;
}

/* The name under which the literal operator for a suffix is known. */
const char *cx_literal_operator_name(cx_parser *p, const char *suffix)
{
    static const char start[] = "operator\"\"";
    size_t n = strlen(suffix);
    char *name = (char *)wasmicc_arena_alloc(p->arena, sizeof(start) + n);
    memcpy(name, start, sizeof(start) - 1u);
    memcpy(name + sizeof(start) - 1u, suffix, n + 1u);
    return name;
}

/* Calls the literal operator for a suffix; number is the text of a number, or NULL for characters. */
static wasmicc_cx_expr *call_literal_operator(
    cx_parser *p, const char *suffix, wasmicc_cx_expr **args, size_t acnt, const char *number, int too_large,
    wasmicc_span sp)
{
    const char *name = cx_literal_operator_name(p, suffix);
    wasmicc_cx_sym **syms = NULL;
    cx_template_def *tmpls = NULL;
    wasmicc_cx_targ_desc *chars = NULL;
    size_t cnt = 0u, cap = 0u, i, n = 0u;
    int cooked = number == NULL, raw = 0;
    cx_collect_lexical_cands(p, name, &syms, &cnt, &cap, &tmpls);
    if (cnt == 0u && tmpls == NULL) {
        cx_error_with(p, sp, "there is no '%1' for this literal", NULL, name, NULL, NULL);
        return cx_int_lit(p, 0, p->soft_mode == CXSOFT_NONE ? cx_unknown_type(p) : args[0]->type, sp);
    }
    for (i = 0u; i < cnt && number != NULL; ++i) {
        if (takes_only(syms[i], args[0]->type->kind)) cooked = 1;
        if (takes_only(syms[i], WASMICC_CX_PTR)) raw = 1;
    }
    if (!cooked && raw) {
        const wasmicc_cx_type *elem = wasmicc_cx_type_qual(p->arena, wasmicc_cx_type_prim(WASMICC_CX_CHAR), 1, 0);
        args[0] = cx_alloc_expr(p, WASMICC_CXEXPR_STR_LIT, sp);
        args[0]->as.str_lit.bytes = number;
        args[0]->as.str_lit.len = strlen(number);
        args[0]->type = wasmicc_cx_type_array(p->arena, elem, (uint32_t)(strlen(number) + 1u));
    } else if (!cooked && tmpls != NULL) {
        n = strlen(number);
        chars = (wasmicc_cx_targ_desc *)wasmicc_arena_calloc(p->arena, n, sizeof(wasmicc_cx_targ_desc));
        for (i = 0u; i < n; ++i) {
            chars[i].kind = 1;
            chars[i].val = number[i];
            chars[i].val_ty = wasmicc_cx_type_prim(WASMICC_CX_CHAR);
            chars[i].tparam_idx = -1;
        }
        cnt = 0u;
        acnt = 0u;
    } else {
        if (too_large) cx_error_always(p, sp, "this number is too large for every integer type", NULL);
        tmpls = NULL;
    }
    return cx_resolve_and_build_call_tmpl(p, syms, cnt, tmpls, chars, n, NULL, NULL, 0, 0, args, acnt, sp);
}

/* Parses the literal that comes next, with its user-defined suffix if it has one. */
wasmicc_cx_expr *cx_parse_literal(cx_parser *p)
{
    const wasmicc_tok *t = cx_peek(p);
    wasmicc_cx_expr *args[2];
    const char *suffix;
    if (t->kind == WASMICC_TOK_INT_LIT || t->kind == WASMICC_TOK_FLOAT_LIT) {
        size_t n = number_length(t);
        int is_int = t->kind == WASMICC_TOK_INT_LIT, too_large = 0;
        cx_advance(p);
        args[0] = is_int ? parse_int_lit(p, t, n, &too_large) : parse_float_lit(p, t, n);
        if (n == t->text_len) {
            if (too_large) cx_error_always(p, t->span, "this number is too large for every integer type", NULL);
            return args[0];
        }
        args[0]->type = wasmicc_cx_type_prim(is_int ? WASMICC_CX_ULLONG : WASMICC_CX_LDOUBLE);
        return call_literal_operator(p, t->text + n, args, 1u, wasmicc_arena_strndup(p->arena, t->text, n), too_large,
                                     t->span);
    }
    if (t->kind == WASMICC_TOK_CHAR_LIT) {
        cx_advance(p);
        args[0] = parse_char_lit(p, t);
        suffix = match_suffix(p);
        return suffix == NULL ? args[0] : call_literal_operator(p, suffix, args, 1u, NULL, 0, t->span);
    }
    args[0] = cx_parse_string(p);
    suffix = match_suffix(p);
    if (suffix == NULL) return args[0];
    while (cx_peek(p)->kind == WASMICC_TOK_STR_LIT) {
        const wasmicc_cx_expr *a = args[0];
        const wasmicc_cx_expr *more = cx_parse_string(p);
        const char *again = match_suffix(p);
        char *bytes = (char *)wasmicc_arena_alloc(p->arena, a->as.str_lit.len + more->as.str_lit.len + 8u);
        if (again != NULL && strcmp(again, suffix) != 0) {
            cx_error_always(p, more->span, "adjacent string literals have different suffixes", NULL);
        }
        if (a->type->elem->kind != more->type->elem->kind) {
            cx_error_always(p, more->span, "adjacent string literals have different prefixes", NULL);
            continue;
        }
        memcpy(bytes, a->as.str_lit.bytes, a->as.str_lit.len);
        args[0] = cx_alloc_expr(p, WASMICC_CXEXPR_STR_LIT, t->span);
        args[0]->as.str_lit.len = a->type->elem->c_type->size * (a->type->array_len - 1u);
        memcpy(bytes + args[0]->as.str_lit.len, more->as.str_lit.bytes, more->as.str_lit.len + 1u);
        args[0]->as.str_lit.bytes = bytes;
        args[0]->as.str_lit.len += more->as.str_lit.len;
        args[0]->type = wasmicc_cx_type_array(p->arena, a->type->elem, a->type->array_len + more->type->array_len - 1u);
    }
    args[1] = cx_int_lit(p, (int64_t)args[0]->type->array_len - 1, wasmicc_cx_type_prim(WASMICC_CX_ULONG), t->span);
    return call_literal_operator(p, suffix, args, 2u, NULL, 0, t->span);
}
