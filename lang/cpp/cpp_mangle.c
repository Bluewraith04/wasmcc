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

static void mb_u32(mangle_buf *b, uint32_t v)
{
    char tmp[16];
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
    mb_u32(b, (uint32_t)n);
    mb_str(b, name, n);
}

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
        if (strcmp(op, "[]") == 0) { mb_str(b, "ix", 2u); return; }
        if (strcmp(op, "()") == 0) { mb_str(b, "cl", 2u); return; }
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
            mb_u32(b, ty->array_len);
            mb_ch(b, '_');
            mangle_type(b, ty->elem, 0);
        }
        break;
    case WASMICC_CX_STRUCT:
    case WASMICC_CX_UNION:
    case WASMICC_CX_ENUM:
        if (ty->mangled_tag != NULL) {
            mb_str(b, ty->mangled_tag, strlen(ty->mangled_tag));
        } else {
            mb_source_name(b, ty->tag);
        }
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
        mangle_type(b, ty->pointee, 1);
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
    if (ns_count > 0u) {
        mb_ch(&b, 'N');
        for (i = 0u; i < ns_count; ++i) {
            mb_source_name(&b, ns_parts[i]);
        }
        mb_op_or_name(&b, name, func_type, 1);
        mb_ch(&b, 'E');
    } else {
        mb_op_or_name(&b, name, func_type, 1);
    }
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
    return b.data != NULL ? b.data : "_Z1_v";
}

const char *wasmicc_cx_mangle_var(
    wasmicc_arena *arena,
    const char *const *ns_parts,
    size_t ns_count,
    const char *name
)
{
    mangle_buf b;
    size_t i;
    if (ns_count == 0u) return name;
    memset(&b, 0, sizeof(b));
    b.arena = arena;
    mb_str(&b, "_ZN", 3u);
    for (i = 0u; i < ns_count; ++i) {
        mb_source_name(&b, ns_parts[i]);
    }
    mb_source_name(&b, name);
    mb_ch(&b, 'E');
    return b.data != NULL ? b.data : name;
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
                mb_u32(b, (uint32_t)uv);
            } else {
                mb_u32(b, (uint32_t)targs[i].val);
            }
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
    if (ns_count > 0u) {
        mb_ch(&b, 'N');
        for (i = 0u; i < ns_count; ++i) {
            mb_source_name(&b, ns_parts[i]);
        }
        mb_op_or_name(&b, name, func_type, 1);
        mb_tmpl_args(&b, targs, targ_count);
        mb_ch(&b, 'E');
    } else {
        mb_op_or_name(&b, name, func_type, 1);
        mb_tmpl_args(&b, targs, targ_count);
    }
    if (func_type != NULL && func_type->ret != NULL && targ_count > 0u) {
        mangle_type(&b, func_type->ret, 1);
    }
    if (func_type == NULL || (func_type->param_count == 0u && !func_type->is_variadic)) {
        mb_ch(&b, 'v');
    } else {
        for (i = 0u; i < func_type->param_count; ++i) {
            mangle_type(&b, func_type->params[i], 1);
        }
        if (func_type->is_variadic) mb_ch(&b, 'z');
    }
    return b.data != NULL ? b.data : "_Z1_v";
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
    for (i = 0u; i < ns_count; ++i) {
        mb_source_name(&b, ns_parts[i]);
    }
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
    return b.data != NULL ? b.data : "_ZN1_1_Ev";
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
    for (i = 0u; i < ns_count; ++i) {
        mb_source_name(&b, ns_parts[i]);
    }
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
    return b.data != NULL ? b.data : "_ZN1_1_Ev";
}
