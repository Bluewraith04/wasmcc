/* C++ error messages: reporting, template instantiation notes and spelling suggestions. */
#include "cpp_internal.h"

#include <string.h>

static void emit_inst_notes(const cx_parser *p)
{
    size_t i, shown = 0u;
    if (p->diags == NULL || p->inst_depth == 0u) return;
    for (i = p->inst_depth; i > 0u && shown < 3u; --i, ++shown) {
        const cx_inst_frame *f = &p->inst_stack[i - 1u];
        const char *msg = f->desc != NULL ? f->desc : "in template instantiation required here";
        wasmicc_diag_add(p->diags, WASMICC_DIAG_NOTE, f->span, msg, NULL);
    }
}

/* Starts parsing in a mode where errors are recorded, not reported. */
void cx_soft_enter(cx_parser *p, cx_soft_ctx *ctx, cx_soft_mode mode)
{
    ctx->mode = p->soft_mode;
    ctx->failed = p->soft_failed;
    ctx->panic = p->panic;
    ctx->pos = p->pos;
    ctx->count = p->count;
    ctx->pending_gt = p->pending_gt;
    ctx->scope = p->scope;
    ctx->full_temp_count = p->full_temp_count;
    p->soft_mode = mode;
    p->soft_failed = 0;
    p->panic = 0;
}

/* Puts the state back; returns 1 when an error was recorded. */
int cx_soft_leave(cx_parser *p, const cx_soft_ctx *ctx)
{
    int failed = p->soft_failed;
    p->soft_mode = ctx->mode;
    p->soft_failed = ctx->failed;
    p->panic = ctx->panic;
    p->pos = ctx->pos;
    p->count = ctx->count;
    p->pending_gt = ctx->pending_gt;
    p->scope = ctx->scope;
    if (failed) p->full_temp_count = ctx->full_temp_count;
    return failed;
}

void cx_error_at(cx_parser *p, wasmicc_span sp, const char *msg, const char *fix)
{
    if (p->soft_mode != CXSOFT_NONE) {
        p->soft_failed = 1;
        p->panic = 1;
        return;
    }
    if (p->panic) return;
    if (p->error_count >= 32) return;
    p->error_count++;
    p->panic = 1;
    if (p->diags != NULL) {
        wasmicc_diag_add(p->diags, WASMICC_DIAG_ERROR, sp, msg, fix);
        emit_inst_notes(p);
    }
}

void cx_error_always(cx_parser *p, wasmicc_span sp, const char *msg, const char *fix)
{
    if (p->soft_mode != CXSOFT_NONE) {
        p->soft_failed = 1;
        return;
    }
    if (p->error_count >= 32) return;
    p->error_count++;
    if (p->diags != NULL) {
        wasmicc_diag_add(p->diags, WASMICC_DIAG_ERROR, sp, msg, fix);
        emit_inst_notes(p);
    }
}

/* Reports templates that need each other without end, also while an error would only rule a template out. */
void cx_error_too_deep(cx_parser *p, wasmicc_span sp)
{
    const cx_soft_mode saved = p->soft_mode;
    p->soft_failed = 1;
    if (p->is_too_deep) return;
    p->is_too_deep = 1;
    p->soft_mode = CXSOFT_NONE;
    cx_error_always(p, sp, "template instantiation depth exceeded", NULL);
    p->soft_mode = saved;
}

static uint32_t cx_edit_dist(const char *a, const char *b)
{
    size_t la = strlen(a), lb = strlen(b);
    uint32_t dp[33];
    size_t i, j;
    if (la > 32u || lb > 32u) return 99u;
    for (j = 0u; j <= lb; ++j) dp[j] = (uint32_t)j;
    for (i = 1u; i <= la; ++i) {
        uint32_t prev = dp[0];
        dp[0] = (uint32_t)i;
        for (j = 1u; j <= lb; ++j) {
            uint32_t cur = dp[j];
            uint32_t cost = (a[i - 1u] == b[j - 1u]) ? 0u : 1u;
            uint32_t d1 = dp[j] + 1u;
            uint32_t d2 = dp[j - 1u] + 1u;
            uint32_t d3 = prev + cost;
            uint32_t m = d1 < d2 ? d1 : d2;
            if (d3 < m) m = d3;
            dp[j] = m;
            prev = cur;
        }
    }
    return dp[lb];
}

/* Puts three texts together. */
const char *cx_join(const cx_parser *p, const char *a, const char *b, const char *c)
{
    const size_t an = strlen(a), bn = strlen(b), cn = strlen(c);
    char *s = (char *)wasmicc_arena_alloc(p->arena, an + bn + cn + 1u);
    if (s == NULL) return a;
    memcpy(s, a, an);
    memcpy(s + an, b, bn);
    memcpy(s + an + bn, c, cn + 1u);
    return s;
}

/* The name of a type that is not built from others. */
static const char *plain_type_name(const wasmicc_cx_type *ty)
{
    if (ty->tag != NULL) return ty->tag;
    switch (ty->kind) {
    case WASMICC_CX_VOID: return "void";
    case WASMICC_CX_BOOL: return "bool";
    case WASMICC_CX_CHAR: return "char";
    case WASMICC_CX_SCHAR: return "signed char";
    case WASMICC_CX_UCHAR: return "unsigned char";
    case WASMICC_CX_WCHAR: return "wchar_t";
    case WASMICC_CX_CHAR16: return "char16_t";
    case WASMICC_CX_CHAR32: return "char32_t";
    case WASMICC_CX_SHORT: return "short";
    case WASMICC_CX_USHORT: return "unsigned short";
    case WASMICC_CX_INT: return "int";
    case WASMICC_CX_UINT: return "unsigned int";
    case WASMICC_CX_LONG: return "long";
    case WASMICC_CX_ULONG: return "unsigned long";
    case WASMICC_CX_LLONG: return "long long";
    case WASMICC_CX_ULLONG: return "unsigned long long";
    case WASMICC_CX_FLOAT: return "float";
    case WASMICC_CX_DOUBLE: return "double";
    case WASMICC_CX_LDOUBLE: return "long double";
    case WASMICC_CX_NULLPTR: return "std::nullptr_t";
    case WASMICC_CX_STRUCT: case WASMICC_CX_UNION: return "(unnamed class)";
    case WASMICC_CX_ENUM: return "(unnamed enum)";
    default: return "(type parameter)";
    }
}

/* Writes a type as in a declaration of inner, such as "const char *" or "int (*)(double)". */
static const char *type_around(const cx_parser *p, const wasmicc_cx_type *ty, const char *inner)
{
    const char *mark = NULL, *text;
    size_t i;
    if (ty == NULL) return "(unknown type)";
    if (ty->kind == WASMICC_CX_PTR) mark = "*";
    else if (ty->kind == WASMICC_CX_LREF) mark = "&";
    else if (ty->kind == WASMICC_CX_RREF) mark = "&&";
    else if (ty->kind == WASMICC_CX_MEMPTR) mark = cx_join(p, ty->owner_class != NULL ? plain_type_name(ty->owner_class) : "", "::*", "");
    if (mark != NULL) {
        text = cx_join(p, mark, ty->is_const ? "const" : "", inner);
        if (ty->pointee != NULL && (ty->pointee->kind == WASMICC_CX_FUNC || ty->pointee->kind == WASMICC_CX_ARRAY)) {
            text = cx_join(p, "(", text, ")");
        }
        return type_around(p, ty->pointee, text);
    }
    if (ty->kind == WASMICC_CX_ARRAY) {
        char digits[11];
        uint32_t n = ty->array_len;
        size_t at = sizeof(digits) - 1u;
        digits[at] = '\0';
        do digits[--at] = (char)('0' + n % 10u); while ((n /= 10u) != 0u);
        return type_around(p, ty->elem, cx_join(p, inner, cx_join(p, "[", digits + at, "]"), ""));
    }
    if (ty->kind == WASMICC_CX_FUNC) {
        text = "(";
        for (i = 0u; i < ty->param_count; ++i) text = cx_join(p, text, i > 0u ? ", " : "", type_around(p, ty->params[i], ""));
        if (ty->is_variadic) text = cx_join(p, text, ty->param_count > 0u ? ", " : "", "...");
        return type_around(p, ty->ret, cx_join(p, inner, text, ")"));
    }
    text = cx_join(p, ty->is_const ? "const " : "", ty->is_volatile ? "volatile " : "", plain_type_name(ty));
    return inner[0] == '\0' ? text : cx_join(p, text, inner[0] == '[' ? "" : " ", inner);
}

/* The text of a type for messages and names. */
const char *cx_type_text(const cx_parser *p, const wasmicc_cx_type *ty) { return type_around(p, ty, ""); }

const char *cx_find_similar_sym(const cx_parser *p, const char *name)
{
    const cx_scope *s;
    const char *best = NULL;
    uint32_t best_d = 3u;
    size_t nlen = strlen(name);
    if (nlen < 2u) return NULL;
    for (s = p->scope; s != NULL; s = s->parent) {
        size_t i;
        for (i = 0u; i < s->sym_count; ++i) {
            const char *cand = s->syms[i]->name;
            uint32_t d;
            if (cand == NULL || s->syms[i]->kind == WASMICC_CXSYM_TYPEDEF) continue;
            d = cx_edit_dist(name, cand);
            if (d < best_d && d <= (nlen <= 4u ? 1u : 2u)) {
                best_d = d;
                best = cand;
            }
        }
    }
    return best;
}
