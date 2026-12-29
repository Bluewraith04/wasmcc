/* Linked names of the Itanium C++ ABI. Names are first written in full, then shortened (see shorten). */
#include "cpp_mangle.h"

#include <string.h>

typedef struct mangle_buf {
    wasmicc_arena *arena;
    char *data;
    size_t len;
    size_t cap;
} mangle_buf;

static void mb_grow(mangle_buf *b, size_t extra)
{
    size_t need = b->len + extra + 1u;
    size_t nc;
    char *nd;
    if (need <= b->cap) return;
    nc = b->cap == 0u ? 64u : b->cap * 2u;
    while (nc < need) nc *= 2u;
    nd = (char *)wasmicc_arena_alloc(b->arena, nc);
    if (nd == NULL) return;
    if (b->len > 0u && b->data != NULL) memcpy(nd, b->data, b->len);
    b->data = nd;
    b->cap = nc;
}

static void mb_ch(mangle_buf *b, char c)
{
    mb_grow(b, 1u);
    if (b->data != NULL) {
        b->data[b->len++] = c;
        b->data[b->len] = '\0';
    }
}

static void mb_str(mangle_buf *b, const char *s, size_t n)
{
    if (s == NULL || n == 0u) return;
    mb_grow(b, n);
    if (b->data != NULL) {
        memcpy(b->data + b->len, s, n);
        b->len += n;
        b->data[b->len] = '\0';
    }
}

static void mb_u64(mangle_buf *b, uint64_t v)
{
    char tmp[24];
    size_t n = 0u;
    if (v == 0u) {
        mb_ch(b, '0');
        return;
    }
    while (v > 0u && n < sizeof(tmp)) {
        tmp[n++] = (char)('0' + (v % 10u));
        v /= 10u;
    }
    while (n > 0u) {
        mb_ch(b, tmp[--n]);
    }
}

static void mangle_type(mangle_buf *b, const wasmicc_cx_type *ty, int top_level);

static void mb_source_name(mangle_buf *b, const char *name)
{
    size_t n = name != NULL ? strlen(name) : 0u;
    if (n == 0u) {
        mb_str(b, "1_", 2u);
        return;
    }
    if (name[0] >= '0' && name[0] <= '9') {
        mb_str(b, name, n);
        return;
    }
    mb_u64(b, n);
    mb_str(b, name, n);
}

/* Writes the namespaces and classes around a name. */
static void mb_scope(mangle_buf *b, const char *const *parts, size_t count)
{
    size_t i;
    for (i = 0u; i < count; ++i) {
        if (i == 0u && strcmp(parts[i], "std") == 0) mb_str(b, "St", 2u);
        else mb_source_name(b, parts[i]);
    }
}

/* Says whether a name with this scope is written between N and E. */
static int is_nested(const char *const *parts, size_t count)
{
    return count > 1u || (count == 1u && strcmp(parts[0], "std") != 0);
}

/* ---------- Shortening ---------- */

/* A piece of the full name; a repeated piece is written as a reference to the first one. */
typedef struct name_piece {
    const char *s;
    size_t n;
} name_piece;

typedef struct shortener {
    mangle_buf out;
    const char *s;
    size_t pos;
    name_piece *seen;
    size_t cnt;
    size_t cap;
} shortener;

/* The names in std that have an abbreviation of their own. */
static const char *const std_names[][2] = {
    { "St9allocator", "Sa" },
    { "St12basic_string", "Sb" },
    { "St12basic_stringIcSt11char_traitsIcESt9allocatorIcEE", "Ss" },
    { "St13basic_istreamIcSt11char_traitsIcEE", "Si" },
    { "St13basic_ostreamIcSt11char_traitsIcEE", "So" },
    { "St14basic_iostreamIcSt11char_traitsIcEE", "Sd" }
};

/* Replaces what was written since mark by the reference to an earlier s; returns 0 when s is new. */
static int refer(shortener *z, const char *s, size_t n, size_t mark)
{
    static const char digits[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    size_t i;
    for (i = 0u; i < sizeof(std_names) / sizeof(std_names[0]); ++i) {
        if (strlen(std_names[i][0]) == n && memcmp(std_names[i][0], s, n) == 0) {
            z->out.len = mark;
            mb_str(&z->out, std_names[i][1], 2u);
            return 1;
        }
    }
    for (i = 0u; i < z->cnt; ++i) {
        if (z->seen[i].n != n || memcmp(z->seen[i].s, s, n) != 0) continue;
        z->out.len = mark;
        mb_ch(&z->out, 'S');
        if (i > 36u) mb_ch(&z->out, digits[(i - 1u) / 36u]);
        if (i > 0u) mb_ch(&z->out, digits[(i - 1u) % 36u]);
        mb_ch(&z->out, '_');
        return 1;
    }
    return 0;
}

static void refer_or_keep(shortener *z, const char *s, size_t n, size_t mark)
{
    if (refer(z, s, n, mark)) return;
    if (z->cnt == z->cap) {
        size_t nc = z->cap == 0u ? 16u : z->cap * 2u;
        name_piece *ns = (name_piece *)wasmicc_arena_alloc(z->out.arena, nc * sizeof(name_piece));
        if (z->cnt > 0u) memcpy(ns, z->seen, z->cnt * sizeof(name_piece));
        z->seen = ns;
        z->cap = nc;
    }
    z->seen[z->cnt].s = s;
    z->seen[z->cnt].n = n;
    z->cnt++;
}

static void copy(shortener *z, size_t n)
{
    mb_str(&z->out, z->s + z->pos, n);
    z->pos += n;
}

static void shorten_type(shortener *z);

static void shorten_targs(shortener *z)
{
    copy(z, 1u); /* I or J */
    while (z->s[z->pos] != 'E') {
        if (z->s[z->pos] == 'J') {
            shorten_targs(z);
        } else if (z->s[z->pos] == 'L') {
            copy(z, 1u);
            shorten_type(z);
            while (z->s[z->pos] != 'E') copy(z, 1u);
            copy(z, 1u);
        } else {
            shorten_type(z);
        }
    }
    copy(z, 1u);
}

/* Shortens one name without its scope. */
static void shorten_part(shortener *z)
{
    const char *s = z->s + z->pos;
    size_t n = 0u, digits = 0u;
    while (s[digits] >= '0' && s[digits] <= '9') n = n * 10u + (size_t)(s[digits++] - '0');
    if (digits > 0u) {
        copy(z, digits + n);
        return;
    }
    copy(z, 2u);
    if (s[0] == 'c' && s[1] == 'v') shorten_type(z);
}

/* Shortens a name with its scope; the last part of a type can be referred to later, that of a function cannot. */
static void shorten_name(shortener *z, int is_type)
{
    size_t outer = z->out.len, mark, start;
    int nested = z->s[z->pos] == 'N', last;
    if (nested) copy(z, 1u);
    while (nested && strchr("KVRO", z->s[z->pos]) != NULL) copy(z, 1u);
    mark = z->out.len;
    start = z->pos;
    if (z->s[z->pos] == 'S') copy(z, 2u);
    do {
        shorten_part(z);
        last = !nested || z->s[z->pos] == 'E';
        if (z->s[z->pos] == 'I') {
            refer_or_keep(z, z->s + start, z->pos - start, mark);
            shorten_targs(z);
            last = !nested || z->s[z->pos] == 'E';
        }
        if (last && !is_type) break;
        if (last) mark = outer;
        refer_or_keep(z, z->s + start, z->pos - start, mark);
    } while (!last);
    if (!nested) return;
    /* a type that was seen before is only its reference */
    if (is_type && z->out.len > outer && z->out.data[outer] != 'N') z->pos++;
    else copy(z, 1u);
}

static void shorten_type(shortener *z)
{
    size_t start = z->pos, mark = z->out.len;
    char c = z->s[z->pos];
    if (c == 'N' || c == 'S' || (c >= '0' && c <= '9')) {
        shorten_name(z, 1);
        return;
    }
    switch (c) {
    case 'P':
    case 'R':
    case 'O':
        copy(z, 1u);
        shorten_type(z);
        break;
    case 'V':
    case 'K':
        while (z->s[z->pos] == 'V' || z->s[z->pos] == 'K') copy(z, 1u);
        if (z->s[z->pos] != 'F') {
            shorten_type(z);
            break;
        }
        /* fall through */
    case 'F':
        copy(z, 1u);
        while (z->s[z->pos] != 'E') shorten_type(z);
        copy(z, 1u);
        break;
    case 'A':
        while (z->s[z->pos] != '_') copy(z, 1u);
        copy(z, 1u);
        shorten_type(z);
        break;
    case 'M':
        copy(z, 1u);
        shorten_type(z);
        shorten_type(z);
        break;
    case 'D':
        copy(z, 2u);
        return;
    default: /* a built-in type */
        copy(z, 1u);
        return;
    }
    refer_or_keep(z, z->s + start, z->pos - start, mark);
}

/* Writes repeated parts of a full name as references, as the ABI asks. */
static const char *shorten(const mangle_buf *full)
{
    shortener z;
    if (full->data == NULL) return NULL;
    memset(&z, 0, sizeof(z));
    z.out.arena = full->arena;
    z.s = full->data;
    copy(&z, 2u); /* _Z */
    shorten_name(&z, 0);
    while (z.s[z.pos] != '\0') shorten_type(&z);
    return z.out.data;
}

/* ---------- Full names ---------- */

static void mb_op_or_name(mangle_buf *b, const char *name, const wasmicc_cx_type *func_type, int arity_offset)
{
    if (name != NULL && strncmp(name, "operator", 8) == 0) {
        const char *op = name + 8;
        int is_unary = (func_type != NULL && func_type->param_count == (size_t)arity_offset);
        if (strcmp(op, "$conv") == 0 && func_type != NULL && func_type->ret != NULL) {
            mb_str(b, "cv", 2u); mangle_type(b, func_type->ret, 1); return;
        }
        if (strcmp(op, "+") == 0) { mb_str(b, is_unary ? "ps" : "pl", 2u); return; }
        if (strcmp(op, "-") == 0) { mb_str(b, is_unary ? "ng" : "mi", 2u); return; }
        if (strcmp(op, "*") == 0) { mb_str(b, is_unary ? "de" : "ml", 2u); return; }
        if (strcmp(op, "&") == 0) { mb_str(b, is_unary ? "ad" : "an", 2u); return; }
        if (strcmp(op, "/") == 0) { mb_str(b, "dv", 2u); return; }
        if (strcmp(op, "%") == 0) { mb_str(b, "rm", 2u); return; }
        if (strcmp(op, "^") == 0) { mb_str(b, "eo", 2u); return; }
        if (strcmp(op, "|") == 0) { mb_str(b, "or", 2u); return; }
        if (strcmp(op, "~") == 0) { mb_str(b, "co", 2u); return; }
        if (strcmp(op, "!") == 0) { mb_str(b, "nt", 2u); return; }
        if (strcmp(op, "=") == 0) { mb_str(b, "aS", 2u); return; }
        if (strcmp(op, "+=") == 0) { mb_str(b, "pL", 2u); return; }
        if (strcmp(op, "-=") == 0) { mb_str(b, "mI", 2u); return; }
        if (strcmp(op, "*=") == 0) { mb_str(b, "mL", 2u); return; }
        if (strcmp(op, "/=") == 0) { mb_str(b, "dV", 2u); return; }
        if (strcmp(op, "%=") == 0) { mb_str(b, "rM", 2u); return; }
        if (strcmp(op, "&=") == 0) { mb_str(b, "aN", 2u); return; }
        if (strcmp(op, "|=") == 0) { mb_str(b, "oR", 2u); return; }
        if (strcmp(op, "^=") == 0) { mb_str(b, "eO", 2u); return; }
        if (strcmp(op, "<<") == 0) { mb_str(b, "ls", 2u); return; }
        if (strcmp(op, ">>") == 0) { mb_str(b, "rs", 2u); return; }
        if (strcmp(op, "<<=") == 0) { mb_str(b, "lS", 2u); return; }
        if (strcmp(op, ">>=") == 0) { mb_str(b, "rS", 2u); return; }
        if (strcmp(op, "==") == 0) { mb_str(b, "eq", 2u); return; }
        if (strcmp(op, "!=") == 0) { mb_str(b, "ne", 2u); return; }
        if (strcmp(op, "<") == 0) { mb_str(b, "lt", 2u); return; }
        if (strcmp(op, "<=") == 0) { mb_str(b, "le", 2u); return; }
        if (strcmp(op, ">") == 0) { mb_str(b, "gt", 2u); return; }
        if (strcmp(op, ">=") == 0) { mb_str(b, "ge", 2u); return; }
        if (strcmp(op, "&&") == 0) { mb_str(b, "aa", 2u); return; }
        if (strcmp(op, "||") == 0) { mb_str(b, "oo", 2u); return; }
        if (strcmp(op, "++") == 0) { mb_str(b, "pp", 2u); return; }
        if (strcmp(op, "--") == 0) { mb_str(b, "mm", 2u); return; }
        if (strcmp(op, ",") == 0) { mb_str(b, "cm", 2u); return; }
        if (strcmp(op, "->") == 0) { mb_str(b, "pt", 2u); return; }
        if (strcmp(op, "->*") == 0) { mb_str(b, "pm", 2u); return; }
        if (strcmp(op, "[]") == 0) { mb_str(b, "ix", 2u); return; }
        if (strcmp(op, "()") == 0) { mb_str(b, "cl", 2u); return; }
        if (op[0] == '"') { mb_str(b, "li", 2u); mb_source_name(b, op + 2); return; }
        if (strcmp(op, " new") == 0) { mb_str(b, "nw", 2u); return; }
        if (strcmp(op, " new[]") == 0) { mb_str(b, "na", 2u); return; }
        if (strcmp(op, " delete") == 0) { mb_str(b, "dl", 2u); return; }
        if (strcmp(op, " delete[]") == 0) { mb_str(b, "da", 2u); return; }
    }
    mb_source_name(b, name);
}

static void mangle_type(mangle_buf *b, const wasmicc_cx_type *ty, int top_level)
{
    if (ty == NULL) {
        mb_ch(b, 'i');
        return;
    }
    if (!top_level) {
        if (ty->is_volatile) mb_ch(b, 'V');
        if (ty->is_const) mb_ch(b, 'K');
    }
    switch (ty->kind) {
    case WASMICC_CX_VOID:   mb_ch(b, 'v'); break;
    case WASMICC_CX_BOOL:   mb_ch(b, 'b'); break;
    case WASMICC_CX_CHAR:   mb_ch(b, 'c'); break;
    case WASMICC_CX_SCHAR:  mb_ch(b, 'a'); break;
    case WASMICC_CX_UCHAR:  mb_ch(b, 'h'); break;
    case WASMICC_CX_WCHAR:  mb_ch(b, 'w'); break;
    case WASMICC_CX_CHAR16: mb_ch(b, 'D'); mb_ch(b, 's'); break;
    case WASMICC_CX_CHAR32: mb_ch(b, 'D'); mb_ch(b, 'i'); break;
    case WASMICC_CX_SHORT:  mb_ch(b, 's'); break;
    case WASMICC_CX_USHORT: mb_ch(b, 't'); break;
    case WASMICC_CX_INT:    mb_ch(b, 'i'); break;
    case WASMICC_CX_UINT:   mb_ch(b, 'j'); break;
    case WASMICC_CX_LONG:   mb_ch(b, 'l'); break;
    case WASMICC_CX_ULONG:  mb_ch(b, 'm'); break;
    case WASMICC_CX_LLONG:  mb_ch(b, 'x'); break;
    case WASMICC_CX_ULLONG: mb_ch(b, 'y'); break;
    case WASMICC_CX_FLOAT:  mb_ch(b, 'f'); break;
    case WASMICC_CX_DOUBLE: mb_ch(b, 'd'); break;
    case WASMICC_CX_LDOUBLE: mb_ch(b, 'e'); break;
    case WASMICC_CX_NULLPTR: mb_ch(b, 'D'); mb_ch(b, 'n'); break;
    case WASMICC_CX_PTR:
        mb_ch(b, 'P');
        mangle_type(b, ty->pointee, 0);
        break;
    case WASMICC_CX_LREF:
        mb_ch(b, 'R');
        mangle_type(b, ty->pointee, 0);
        break;
    case WASMICC_CX_RREF:
        mb_ch(b, 'O');
        mangle_type(b, ty->pointee, 0);
        break;
    case WASMICC_CX_ARRAY:
        if (top_level) {
            mb_ch(b, 'P');
            mangle_type(b, ty->elem, 0);
        } else {
            mb_ch(b, 'A');
            mb_u64(b, ty->array_len);
            mb_ch(b, '_');
            mangle_type(b, ty->elem, 0);
        }
        break;
    case WASMICC_CX_STRUCT:
    case WASMICC_CX_UNION:
    case WASMICC_CX_ENUM:
        if (is_nested(ty->ns_parts, ty->ns_count)) mb_ch(b, 'N');
        mb_scope(b, ty->ns_parts, ty->ns_count);
        mb_source_name(b, ty->mangled_tag != NULL ? ty->mangled_tag : ty->tag);
        if (is_nested(ty->ns_parts, ty->ns_count)) mb_ch(b, 'E');
        break;
    case WASMICC_CX_FUNC: {
        size_t i;
        mb_ch(b, 'F');
        mangle_type(b, ty->ret, 1);
        if (ty->param_count == 0u && !ty->is_variadic) {
            mb_ch(b, 'v');
        } else {
            for (i = 0u; i < ty->param_count; ++i) {
                mangle_type(b, ty->params[i], 1);
            }
            if (ty->is_variadic) mb_ch(b, 'z');
        }
        mb_ch(b, 'E');
        break;
    }
    case WASMICC_CX_MEMPTR:
        mb_ch(b, 'M');
        mangle_type(b, ty->owner_class, 1);
        mangle_type(b, ty->pointee, 0); /* its const tells member pointers apart */
        break;
    case WASMICC_CX_TPARAM:
        mb_source_name(b, ty->tag != NULL ? ty->tag : "T");
        break;
    }
}

const char *wasmicc_cx_mangle_func(
    wasmicc_arena *arena,
    const char *const *ns_parts,
    size_t ns_count,
    const char *name,
    const wasmicc_cx_type *func_type
)
{
    mangle_buf b;
    size_t i;
    memset(&b, 0, sizeof(b));
    b.arena = arena;
    mb_str(&b, "_Z", 2u);
    if (is_nested(ns_parts, ns_count)) mb_ch(&b, 'N');
    mb_scope(&b, ns_parts, ns_count);
    mb_op_or_name(&b, name, func_type, 1);
    if (is_nested(ns_parts, ns_count)) mb_ch(&b, 'E');
    if (func_type == NULL || (func_type->param_count == 0u && !func_type->is_variadic)) {
        mb_ch(&b, 'v');
    } else {
        for (i = 0u; i < func_type->param_count; ++i) {
            mangle_type(&b, func_type->params[i], 1);
        }
        if (func_type->is_variadic) {
            mb_ch(&b, 'z');
        }
    }
    return shorten(&b);
}

const char *wasmicc_cx_mangle_var(
    wasmicc_arena *arena,
    const char *const *ns_parts,
    size_t ns_count,
    const char *name
)
{
    mangle_buf b;
    if (ns_count == 0u) return name;
    memset(&b, 0, sizeof(b));
    b.arena = arena;
    mb_str(&b, "_Z", 2u);
    if (is_nested(ns_parts, ns_count)) mb_ch(&b, 'N');
    mb_scope(&b, ns_parts, ns_count);
    mb_source_name(&b, name);
    if (is_nested(ns_parts, ns_count)) mb_ch(&b, 'E');
    return shorten(&b);
}

static void mb_tmpl_args(mangle_buf *b, const wasmicc_cx_mangle_targ *targs, size_t cnt)
{
    size_t i;
    if (cnt == 0u || targs == NULL) return;
    mb_ch(b, 'I');
    for (i = 0u; i < cnt; ++i) {
        if (targs[i].kind == 0) {
            mangle_type(b, targs[i].type, 0);
        } else if (targs[i].kind == 1) {
            mb_ch(b, 'L');
            mangle_type(b, targs[i].val_ty != NULL ? targs[i].val_ty : wasmicc_cx_type_prim(WASMICC_CX_INT), 1);
            if (targs[i].val < 0) {
                uint64_t uv = (uint64_t)(-(targs[i].val + 1)) + 1u;
                mb_ch(b, 'n');
                mb_u64(b, uv);
            } else {
                mb_u64(b, (uint64_t)targs[i].val);
            }
            mb_ch(b, 'E');
        } else if (targs[i].kind == 3) {
            mb_ch(b, 'J');
        } else if (targs[i].kind == 4) {
            mb_ch(b, 'E');
        } else {
            mb_source_name(b, targs[i].tmpl_name != NULL ? targs[i].tmpl_name : "T");
        }
    }
    mb_ch(b, 'E');
}

const char *wasmicc_cx_mangle_tmpl_name(
    wasmicc_arena *arena,
    const char *name,
    const wasmicc_cx_mangle_targ *targs,
    size_t targ_count
)
{
    mangle_buf b;
    memset(&b, 0, sizeof(b));
    b.arena = arena;
    mb_source_name(&b, name);
    mb_tmpl_args(&b, targs, targ_count);
    return b.data != NULL ? b.data : name;
}

const char *wasmicc_cx_mangle_func_tmpl(
    wasmicc_arena *arena,
    const char *const *ns_parts,
    size_t ns_count,
    const char *name,
    const wasmicc_cx_type *func_type,
    const wasmicc_cx_mangle_targ *targs,
    size_t targ_count
)
{
    mangle_buf b;
    size_t i;
    memset(&b, 0, sizeof(b));
    b.arena = arena;
    mb_str(&b, "_Z", 2u);
    if (is_nested(ns_parts, ns_count)) mb_ch(&b, 'N');
    mb_scope(&b, ns_parts, ns_count);
    mb_op_or_name(&b, name, func_type, 1);
    mb_tmpl_args(&b, targs, targ_count);
    if (is_nested(ns_parts, ns_count)) mb_ch(&b, 'E');
    if (func_type == NULL) return shorten(&b); /* a variable */
    if (func_type->ret != NULL && targ_count > 0u) mangle_type(&b, func_type->ret, 1);
    if (func_type->param_count == 0u && !func_type->is_variadic) {
        mb_ch(&b, 'v');
    } else {
        for (i = 0u; i < func_type->param_count; ++i) {
            mangle_type(&b, func_type->params[i], 1);
        }
        if (func_type->is_variadic) mb_ch(&b, 'z');
    }
    return shorten(&b);
}

const char *wasmicc_cx_mangle_method_tmpl(
    wasmicc_arena *arena,
    const char *const *ns_parts,
    size_t ns_count,
    int is_const,
    int ctor_kind,
    const char *name,
    const wasmicc_cx_type *func_type,
    const wasmicc_cx_mangle_targ *targs,
    size_t targ_count
)
{
    mangle_buf b;
    size_t i;
    memset(&b, 0, sizeof(b));
    b.arena = arena;
    mb_str(&b, "_ZN", 3u);
    {
        int cv_const = (is_const & 1);
        int rq = (is_const >> 1) & 3;
        if (cv_const && ctor_kind == 0) mb_ch(&b, 'K');
        if (rq == 1 && ctor_kind == 0) mb_ch(&b, 'R');
        else if (rq == 2 && ctor_kind == 0) mb_ch(&b, 'O');
    }
    mb_scope(&b, ns_parts, ns_count);
    if (ctor_kind == 1) mb_str(&b, "C1", 2u);
    else if (ctor_kind == 2) mb_str(&b, "D1", 2u);
    else mb_op_or_name(&b, name, func_type, 0);
    mb_tmpl_args(&b, targs, targ_count);
    mb_ch(&b, 'E');
    if (func_type != NULL && func_type->ret != NULL && targ_count > 0u && ctor_kind == 0) {
        mangle_type(&b, func_type->ret, 1);
    }
    if (func_type == NULL || ctor_kind == 2 || (func_type->param_count == 0u && !func_type->is_variadic)) {
        mb_ch(&b, 'v');
    } else {
        for (i = 0u; i < func_type->param_count; ++i) {
            mangle_type(&b, func_type->params[i], 1);
        }
        if (func_type->is_variadic) mb_ch(&b, 'z');
    }
    return shorten(&b);
}

const char *wasmicc_cx_mangle_method(
    wasmicc_arena *arena,
    const char *const *ns_parts,
    size_t ns_count,
    int is_const,
    int ctor_kind,
    const char *name,
    const wasmicc_cx_type *func_type
)
{
    mangle_buf b;
    size_t i;
    memset(&b, 0, sizeof(b));
    b.arena = arena;
    mb_str(&b, "_ZN", 3u);
    {
        int cv_const = (is_const & 1);
        int rq = (is_const >> 1) & 3;
        if (cv_const && ctor_kind == 0) mb_ch(&b, 'K');
        if (rq == 1 && ctor_kind == 0) mb_ch(&b, 'R');
        else if (rq == 2 && ctor_kind == 0) mb_ch(&b, 'O');
    }
    mb_scope(&b, ns_parts, ns_count);
    if (ctor_kind == 1) {
        mb_str(&b, "C1", 2u);
    } else if (ctor_kind == 2) {
        mb_str(&b, "D1", 2u);
    } else {
        mb_op_or_name(&b, name, func_type, 0);
    }
    mb_ch(&b, 'E');
    if (func_type == NULL || ctor_kind == 2 || (func_type->param_count == 0u && !func_type->is_variadic)) {
        mb_ch(&b, 'v');
    } else {
        for (i = 0u; i < func_type->param_count; ++i) {
            mangle_type(&b, func_type->params[i], 1);
        }
        if (func_type->is_variadic) mb_ch(&b, 'z');
    }
    return shorten(&b);
}
