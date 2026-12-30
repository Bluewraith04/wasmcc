/* C++ error messages: reporting, template instantiation notes and spelling suggestions. */
#include "cpp_internal.h"
#include "cpp_mangle.h"

#include <string.h>

/* Says whether sp lies in a header that comes with the compiler. */
int cx_in_library(const cx_parser *p, wasmicc_span sp) { return wasmicc_source_is_library(p->src, sp); }

/* Says whether a note at sp is left out, as something inside a library that the user did not call. */
int cx_hides(const cx_parser *p, wasmicc_span sp) { return p->is_moved && p->diags->max_steps > 0u && cx_in_library(p, sp); }

static int is_helper_ns(const cx_namespace *ns);
static const char *library_prefix(const cx_parser *p, const cx_namespace *ns);

/* What a step reads, such as "std::vector<int>::push_back"; names of helper classes are left out. */
static const char *step_text(const cx_parser *p, const cx_inst_frame *f)
{
    const char *home = f->rec != NULL ? cx_type_text(p, f->rec) : "", *name = f->name;
    if (name == NULL || (f->rec != NULL && f->rec->cls != NULL && f->rec->cls->is_lambda)) return home;
    if (f->arg_count > 0u && f->td != NULL && !cx_in_library(p, f->td->span)) name = cx_name_with_args(p, name, f->args, f->arg_count);
    if (f->rec == NULL) return f->td != NULL && f->td->def_ns != NULL ? cx_join(p, library_prefix(p, f->td->def_ns), name, "") : name;
    return f->rec->tmpl_def != NULL && is_helper_ns(((const cx_template_def *)f->rec->tmpl_def)->def_ns) ? name : cx_join(p, home, "::", name);
}

/* Says whether the notes show step f: what led there, without the steps inside a library. */
static int is_shown_step(const cx_parser *p, const cx_inst_frame *f)
{
    const cx_inst_frame *o = f->outer;
    if (o != NULL && o->rec == f->rec && o->name == f->name && o->span.offset == f->span.offset && o->span.file_id == f->span.file_id) return 0;
    return p->diags->max_steps == 0u || !cx_in_library(p, f->span);
}

/* Adds notes about the uses that led to f: the nearest ones and the first. */
static void emit_inst_notes(const cx_parser *p, const cx_inst_frame *first)
{
    const uint32_t max = p->diags->max_steps;
    const cx_inst_frame *f;
    uint32_t total = 0u, n = 0u;
    for (f = first; f != NULL; f = f->outer) total += (uint32_t)is_shown_step(p, f);
    for (f = first; f != NULL; f = f->outer) {
        if (!is_shown_step(p, f)) continue;
        if (++n < total && max > 0u && n >= max) continue;
        cx_note_with(p, f->span, max > 0u && n > max ? "in '%1', used here, %2 steps earlier" : "in '%1', used here", step_text(p, f),
                     cx_number_text(p, n > max ? n - max + 1u : 0u), NULL);
    }
}

/* Starts parsing in a mode where errors are recorded, not reported. */
void cx_soft_enter(cx_parser *p, cx_soft_ctx *ctx, cx_soft_mode mode)
{
    ctx->mode = p->soft_mode;
    ctx->failed = p->soft_failed;
    ctx->panic = p->panic;
    ctx->is_quiet = p->is_quiet;
    ctx->pos = p->pos;
    ctx->count = p->count;
    ctx->pending_gt = p->pending_gt;
    ctx->scope = p->scope;
    ctx->full_temp_count = p->full_temp_count;
    p->soft_mode = mode;
    p->soft_failed = 0;
    p->panic = 0;
    p->is_quiet = 0;
}

/* Puts the state back; returns 1 when an error was recorded. */
int cx_soft_leave(cx_parser *p, const cx_soft_ctx *ctx)
{
    int failed = p->soft_failed;
    p->soft_mode = ctx->mode;
    p->soft_failed = ctx->failed;
    p->panic = ctx->panic;
    p->is_quiet |= ctx->is_quiet;
    p->pos = ctx->pos;
    p->count = ctx->count;
    p->pending_gt = ctx->pending_gt;
    p->scope = ctx->scope;
    if (failed) p->full_temp_count = ctx->full_temp_count;
    return failed;
}

/* Says whether msg names t in quotes. */
static int is_named_in(const wasmicc_tok *t, const char *msg)
{
    const char *at = strchr(msg, '\'');
    return at != NULL && t->text_len > 0u && strncmp(at + 1, t->text, t->text_len) == 0 && at[1u + t->text_len] == '\'';
}

/* Adds a note about the macro that the token at sp came from: the one that msg names, else the last one read. */
static void emit_macro_note(const cx_parser *p, wasmicc_span sp, const char *msg)
{
    const wasmicc_tok *found = NULL;
    size_t k = p->pos < p->total ? p->pos + 1u : p->total, left;
    for (left = 64u; k > 0u && left > 0u; --k, --left) {
        const wasmicc_tok *t = &p->toks[k - 1u];
        if ((t->flags & WASMICC_TOK_FROM_MACRO) == 0u || t->span.file_id != sp.file_id || t->span.offset != sp.offset) continue;
        if (found == NULL || k == p->pos) found = t;
        if (!is_named_in(t, msg)) continue;
        found = t;
        break;
    }
    if (found != NULL) {
        wasmicc_diag_add(p->diags, WASMICC_DIAG_NOTE, found->macro_def_span, "expanded from macro defined here", NULL);
    }
}

/* Says whether an error at sp would only repeat or follow from an earlier one. */
static int is_known_error(const cx_parser *p, wasmicc_span sp, const char *msg)
{
    size_t i;
    if (p->diags->error_count == 0u) return 0;
    if (p->is_unbalanced) return 1; /* what comes later is read with the wrong meaning */
    if (cx_in_library(p, sp)) return 1;
    for (i = 0u; i < p->diags->count; ++i) {
        const wasmicc_diag *d = &p->diags->items[i];
        if (d->severity == WASMICC_DIAG_ERROR && d->span.file_id == sp.file_id && d->span.offset == sp.offset) return 1;
        if (d->severity == WASMICC_DIAG_ERROR && p->is_moved && strcmp(d->message, msg) == 0) return 1;
    }
    return 0;
}

/* Adds a note about the first brace without a partner, unless msg is about a brace. */
static void emit_brace_note(const cx_parser *p, const char *msg)
{
    size_t k, depth = 0u;
    const wasmicc_tok *last = NULL;
    if (strstr(msg, "'}'") != NULL || strstr(msg, "'{'") != NULL) return;
    for (k = 0u; k < p->total; ++k) {
        if (cx_punct_at(p, k, WASMICC_CPPPUNCT_LBRACE)) {
            if (depth++ == 0u) last = &p->toks[k];
        } else if (cx_punct_at(p, k, WASMICC_CPPPUNCT_RBRACE) && depth-- == 0u) {
            wasmicc_diag_add(p->diags, WASMICC_DIAG_NOTE, p->toks[k].span, "this '}' has no matching '{'", NULL);
            return;
        }
    }
    if (last != NULL) wasmicc_diag_add(p->diags, WASMICC_DIAG_NOTE, last->span, "this '{' has no matching '}'", NULL);
}

/* Reports an error and goes on parsing; only the first error of a statement is shown. */
void cx_error_always(cx_parser *p, wasmicc_span sp, const char *msg, const char *fix)
{
    const cx_inst_frame *from = p->inst;
    const wasmicc_span inside = sp;
    wasmicc_cx_class_info *home;
    if (p->soft_mode != CXSOFT_NONE) {
        p->soft_failed = 1;
        return;
    }
    if (p->is_quiet || p->is_over || p->is_too_deep) return;
    p->is_quiet = 1;
    if (p->diags == NULL) return;
    if (cx_in_library(p, sp)) { /* show the user's line that led there */
        while (from != NULL && cx_in_library(p, from->span)) from = from->outer;
        if (from != NULL) sp = from->span;
    }
    p->is_moved = cx_in_library(p, inside) && !cx_in_library(p, sp);
    home = p->is_moved && from->rec != NULL ? from->rec->cls : NULL;
    if ((home != NULL && home->has_error) || is_known_error(p, sp, msg) ||
        !wasmicc_diag_add(p->diags, WASMICC_DIAG_ERROR, sp, msg, p->is_moved ? NULL : fix)) {
        return;
    }
    if (home != NULL) home->has_error = 1;
    p->error_at = sp;
    if (!p->is_moved) emit_macro_note(p, sp, msg);
    if (p->is_unbalanced) emit_brace_note(p, msg);
    if (p->is_moved && p->diags->max_steps == 0u) cx_note_with(p, inside, "the error is here, inside the library", NULL, NULL, NULL);
    emit_inst_notes(p, p->diags->max_steps == 0u ? p->inst : from);
}

/* Reports an error after which the rest of the statement cannot be read. */
void cx_error_at(cx_parser *p, wasmicc_span sp, const char *msg, const char *fix)
{
    if (!p->panic) cx_error_always(p, sp, msg, fix);
    p->panic = 1;
}

/* Says whether the code being read is nested as deeply as the stack allows. */
int cx_is_nested_too_deep(const cx_parser *p) { return p->nesting >= CX_NESTING_MAX; }

/* Reports templates that need each other without end, also while an error would only rule a template out. */
void cx_error_too_deep(cx_parser *p, wasmicc_span sp, uint32_t max)
{
    const cx_soft_mode saved = p->soft_mode;
    p->soft_failed = 1;
    if (p->is_too_deep) return;
    p->soft_mode = CXSOFT_NONE;
    if (cx_is_nested_too_deep(p)) {
        cx_error_always(p, sp, "these template instantiations contain too much nested code", "end the recursion of the templates earlier");
    } else {
        cx_error_with(p, sp, "template instantiation depth exceeds %1", "end the recursion with a specialization or 'if constexpr'",
                      cx_number_text(p, max), NULL, NULL);
    }
    p->soft_mode = saved;
    p->is_too_deep = 1;
}

/* Adds a warning at sp, or, when a library is used wrongly, where that use is. */
void cx_warn_use(cx_parser *p, wasmicc_span sp, const char *msg, const char *fix, const wasmicc_cx_type *a, const wasmicc_cx_type *b)
{
    const cx_inst_frame *from = p->inst;
    const char *at, *bt;
    if (p->soft_mode != CXSOFT_NONE || p->is_quiet || p->in_unevaluated > 0 || p->diags == NULL) return;
    if (cx_in_library(p, sp)) {
        while (from != NULL && cx_in_library(p, from->span)) from = from->outer;
        if (from == NULL) return;
        sp = from->span;
    }
    at = a != NULL ? cx_type_text(p, wasmicc_cx_type_unqual(p->arena, a)) : NULL;
    bt = b != NULL ? cx_type_text(p, wasmicc_cx_type_unqual(p->arena, b)) : NULL;
    msg = cx_fill_in(p, msg, at, bt, NULL);
    if (wasmicc_diag_has(p->diags, p->diags->count, sp, msg)) return;
    (void)wasmicc_diag_add(p->diags, WASMICC_DIAG_WARNING, sp, msg, fix != NULL ? cx_fill_in(p, fix, at, bt, NULL) : NULL);
    emit_inst_notes(p, from);
}

/* Adds a warning about code that the user wrote. */
void cx_warn(cx_parser *p, wasmicc_span sp, const char *msg, const char *fix, const wasmicc_cx_type *a, const wasmicc_cx_type *b)
{
    if (!cx_in_library(p, sp)) cx_warn_use(p, sp, msg, fix, a, b);
}

/* Warns when an object of class to is made from one of a derived class, whose other parts are lost. */
void cx_warn_sliced(cx_parser *p, const wasmicc_cx_type *to, const wasmicc_cx_expr *from)
{
    const wasmicc_cx_type *ty = from->type;
    if (!cx_type_is_record(to) || !cx_type_is_record(ty) || to->cls == NULL || wasmicc_cx_type_equal_unqual(to, ty)) return;
    if (!to->cls->has_vtable && ty->c_type->size <= to->c_type->size) return; /* nothing is lost */
    if (!cx_is_derived(p, ty, to)) return;
    cx_warn(p, from->span, "this copies only the '%1' part of '%2'", "use a reference or a pointer to '%1'", to, ty);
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
    if (ty->cls != NULL && ty->cls->is_lambda) return "lambda";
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

/* Says whether ns holds the library's own helpers, which users do not know. */
static int is_helper_ns(const cx_namespace *ns) { return ns->name != NULL && strncmp(ns->name, "__", 2u) == 0; }

/* The start of names in ns: "std::" or "std::chrono::" for the library, nothing for the user's own unless asked. */
static const char *library_prefix(const cx_parser *p, const cx_namespace *ns)
{
    const char *text = "";
    for (; ns != NULL && ns->name != NULL; ns = ns->parent) {
        if (!ns->is_inline) text = cx_join(p, ns->name, "::", text);
        if (strcmp(ns->name, "std") == 0) return text;
    }
    return p->names_scopes ? text : "";
}

/* The value of a template argument, as its type writes it. */
static const char *value_text(const cx_parser *p, const wasmicc_cx_targ_desc *a)
{
    const wasmicc_cx_type *ty = a->val_ty;
    const int is_neg = a->val < 0 && !(ty != NULL && (ty->kind == WASMICC_CX_ULONG || ty->kind == WASMICC_CX_ULLONG));
    uint64_t v = is_neg ? (uint64_t)(-(a->val + 1)) + 1u : (uint64_t)a->val;
    char digits[22];
    size_t at = sizeof(digits) - 1u, i;
    if (ty != NULL && ty->kind == WASMICC_CX_BOOL) return a->val != 0 ? "true" : "false";
    for (i = 0u; ty != NULL && ty->kind == WASMICC_CX_ENUM && i < ty->enum_count; ++i) {
        if (ty->enum_vals[i] == a->val) return ty->is_scoped_enum ? cx_join(p, ty->tag, "::", ty->enum_names[i]) : ty->enum_names[i];
    }
    digits[at] = '\0';
    if (ty != NULL && ty->kind == WASMICC_CX_CHAR && v >= 32u && v < 127u) {
        digits[--at] = '\'';
        digits[--at] = (char)v;
        digits[--at] = '\'';
    } else {
        do digits[--at] = (char)('0' + v % 10u); while ((v /= 10u) != 0u);
        if (is_neg) digits[--at] = '-';
    }
    return cx_join(p, digits + at, "", "");
}

/* A name and its template arguments, such as "f<int, 3>". */
const char *cx_name_with_args(const cx_parser *p, const char *name, const wasmicc_cx_targ_desc *args, size_t acnt)
{
    const char *text = cx_join(p, name, "<", "");
    size_t i, k, n = 0u;
    for (i = 0u; i < acnt; ++i) {
        const wasmicc_cx_targ_desc *a = &args[i];
        const size_t cnt = a->kind == 3 ? a->pack_count : 1u;
        for (k = 0u; k < cnt; ++k) {
            const wasmicc_cx_targ_desc *e = a->kind == 3 ? &a->pack_elems[k] : a;
            const char *one = e->kind == 0 && e->type != NULL ? cx_type_text(p, e->type)
                : e->kind == 1 && !e->dependent && e->tparam_idx < 0 ? value_text(p, e)
                : e->kind == 2 && e->tmpl_name != NULL ? e->tmpl_name : "...";
            text = cx_join(p, text, n++ > 0u ? ", " : "", one);
        }
    }
    return cx_join(p, text, ">", "");
}

/* The iterators of the library by the container they belong to; NULL for other classes. */
static const char *iterator_text(const cx_parser *p, const wasmicc_cx_type *ty)
{
    const cx_template_def *td = (const cx_template_def *)ty->tmpl_def;
    const wasmicc_cx_targ_desc *args = ty->tmpl_args;
    const size_t len = strlen(td->name);
    const wasmicc_cx_type *elem;
    const char *of;
    if (!is_helper_ns(td->def_ns) || len < 9u || strcmp(td->name + len - 9u, "_iterator") != 0 || ty->tmpl_arg_count == 0u) return NULL;
    elem = args[0].type;
    if (elem == NULL) return NULL;
    if (strcmp(td->name, "bit_iterator") == 0) return cx_join(p, cx_type_text(p, elem), args[1].val != 0 ? "::const_iterator" : "::iterator", "");
    if (strcmp(td->name, "element_iterator") == 0) {
        of = cx_type_text(p, args[1].type);
    } else if (strcmp(td->name, "tree_iterator") == 0 || strcmp(td->name, "hash_iterator") == 0 || strcmp(td->name, "bucket_iterator") == 0) {
        return p->names_scopes ? NULL : cx_join(p, "(iterator over ", cx_type_text(p, elem), ")"); /* of a set or a map */
    } else {
        of = cx_join(p, "std::", wasmicc_arena_strndup(p->arena, td->name, len - 9u),
                     cx_join(p, "<", cx_type_text(p, wasmicc_cx_type_unqual(p->arena, elem)), ">"));
    }
    return cx_join(p, of, elem->is_const ? "::const_iterator" : "::iterator", "");
}

/* The usual name of a std::chrono::duration, such as "std::chrono::seconds"; NULL when it has none. */
static const char *duration_text(const wasmicc_cx_type *ty)
{
    static const struct { int64_t num, den; const char *name; } units[] = {
        {1, 1000000000, "std::chrono::nanoseconds"}, {1, 1000000, "std::chrono::microseconds"},
        {1, 1000, "std::chrono::milliseconds"}, {1, 1, "std::chrono::seconds"},
        {60, 1, "std::chrono::minutes"}, {3600, 1, "std::chrono::hours"}
    };
    const wasmicc_cx_type *rep, *per;
    size_t i;
    if (ty->tmpl_arg_count != 2u || strcmp(((const cx_template_def *)ty->tmpl_def)->name, "duration") != 0) return NULL;
    rep = ty->tmpl_args[0].type;
    per = ty->tmpl_args[1].type;
    if (rep == NULL || per == NULL || per->tmpl_arg_count != 2u || (rep->kind != WASMICC_CX_LLONG && rep->kind != WASMICC_CX_LONG)) return NULL;
    for (i = 0u; i < sizeof(units) / sizeof(units[0]); ++i) {
        if ((rep->kind == WASMICC_CX_LONG) == (units[i].num > 1) && per->tmpl_args[0].val == units[i].num &&
            per->tmpl_args[1].val == units[i].den) {
            return units[i].name;
        }
    }
    return NULL;
}

/* A scope of a class: a namespace, a class, or a class made from a template, which has its linked name. */
static const char *scope_text(const cx_parser *p, const char *part)
{
    return part[0] >= '0' && part[0] <= '9' ? wasmicc_cx_demangle(p->arena, cx_join(p, "_Z", part, "")) : part;
}

/* A class or enum as users write it: "std::string", "std::vector<int>", "Shape". */
static const char *class_text(const cx_parser *p, const wasmicc_cx_type *ty)
{
    const cx_template_def *td = (const cx_template_def *)ty->tmpl_def;
    const wasmicc_cx_targ_desc *args = ty->tmpl_args;
    size_t n = ty->tmpl_arg_count, used = 0u;
    const char *home;
    if (p->names_scopes && ty->tag == NULL && ty->unqual_self != NULL) ty = ty->unqual_self;
    if (ty->tag != NULL && ty->cls != NULL && ty->cls->is_lambda && p->names_scopes) return ty->tag;
    if (ty->tag == NULL || (ty->cls != NULL && ty->cls->is_lambda)) return plain_type_name(ty);
    home = library_prefix(p, cx_ns_of_type(p, ty, &used));
    if (td == NULL) {
        for (; (home[0] != '\0' || p->names_scopes) && used < ty->ns_count; ++used) home = cx_join(p, home, scope_text(p, ty->ns_parts[used]), "::");
        return cx_join(p, home, ty->tag, "");
    }
    if (iterator_text(p, ty) != NULL) return iterator_text(p, ty);
    if (home[0] != '\0' && duration_text(ty) != NULL) return duration_text(ty);
    while (n > 0u && args[n - 1u].kind != 3 && cx_is_default_targ((cx_parser *)p, ty, n - 1u)) --n;
    if (home[0] != '\0' && n == 1u && strncmp(td->name, "basic_", 6u) == 0 && args[0].type != NULL &&
        (args[0].type->kind == WASMICC_CX_CHAR || args[0].type->kind == WASMICC_CX_WCHAR)) {
        return cx_join(p, home, args[0].type->kind == WASMICC_CX_WCHAR ? "w" : "", td->name + 6u);
    }
    return cx_name_with_args(p, cx_join(p, home, td->name, ""), args, n);
}

/* The name of a type that no other type shares. */
static const char *full_name(const wasmicc_cx_type *ty) { return ty->tag != NULL ? ty->tag : plain_type_name(ty); }

/* Writes a type as in a declaration of inner, such as "const char *" or "int (*)(double)". */
static const char *type_around(const cx_parser *p, const wasmicc_cx_type *ty, const char *inner, int is_full)
{
    const char *mark = NULL, *text;
    size_t i;
    if (ty == NULL) return "(unknown type)";
    if (ty->kind == WASMICC_CX_PTR) mark = "*";
    else if (ty->kind == WASMICC_CX_LREF) mark = "&";
    else if (ty->kind == WASMICC_CX_RREF) mark = "&&";
    else if (ty->kind == WASMICC_CX_MEMPTR) mark = cx_join(p, ty->owner_class != NULL ? type_around(p, ty->owner_class, "", is_full) : "", "::*", "");
    if (mark != NULL) {
        text = cx_join(p, mark, ty->is_const ? "const" : "", inner);
        if (ty->pointee != NULL && (ty->pointee->kind == WASMICC_CX_FUNC || ty->pointee->kind == WASMICC_CX_ARRAY)) {
            text = cx_join(p, "(", text, ")");
        }
        return type_around(p, ty->pointee, text, is_full);
    }
    if (ty->kind == WASMICC_CX_ARRAY) {
        return type_around(p, ty->elem, cx_join(p, inner, cx_join(p, "[", ty->array_len_tparam_idx >= 0 ? "..." : cx_number_text(p, ty->array_len), "]"), ""), is_full);
    }
    if (ty->kind == WASMICC_CX_FUNC) {
        text = "(";
        for (i = 0u; i < ty->param_count; ++i) text = cx_join(p, text, i > 0u ? ", " : "", type_around(p, ty->params[i], "", is_full));
        if (ty->is_variadic) text = cx_join(p, text, ty->param_count > 0u ? ", " : "", "...");
        return type_around(p, ty->ret, cx_join(p, inner, text, ")"), is_full);
    }
    text = cx_join(p, ty->is_const ? "const " : "", ty->is_volatile ? "volatile " : "",
                   is_full ? full_name(ty)
                       : ty->kind == WASMICC_CX_TPARAM && ty->tmpl_arg_count > 0u ? cx_name_with_args(p, plain_type_name(ty), ty->tmpl_args, ty->tmpl_arg_count)
                       : ty->kind == WASMICC_CX_STRUCT || ty->kind == WASMICC_CX_UNION || ty->kind == WASMICC_CX_ENUM ? class_text(p, ty)
                       : plain_type_name(ty));
    return inner[0] == '\0' ? text : cx_join(p, text, inner[0] == '[' ? "" : " ", inner);
}

/* The text of a type for messages, as short as users write it. */
const char *cx_type_text(const cx_parser *p, const wasmicc_cx_type *ty) { return type_around(p, ty, "", 0); }

/* The text of a type with all its arguments, for names. */
const char *cx_full_type_text(const cx_parser *p, const wasmicc_cx_type *ty) { return type_around(p, ty, "", 1); }

/* ---------- Errors that name things ---------- */

/* Puts names in the places of %1, %2 and %3. */
static const char *fill_in(const cx_parser *p, const char *text, const char *const *names)
{
    const char *out = "", *at;
    if (text == NULL) return NULL;
    while ((at = strchr(text, '%')) != NULL && at[1] >= '1' && at[1] <= '3') {
        const char *name = names[at[1] - '1'];
        out = cx_join(p, out, wasmicc_arena_strndup(p->arena, text, (size_t)(at - text)), name != NULL ? name : "?");
        text = at + 2;
    }
    return cx_join(p, out, text, "");
}

/* Puts a, b and c in the places of %1, %2 and %3. */
const char *cx_fill_in(const cx_parser *p, const char *text, const char *a, const char *b, const char *c)
{
    const char *names[3];
    names[0] = a;
    names[1] = b;
    names[2] = c;
    return fill_in(p, text, names);
}

/* Adds a note whose text names a, b and c. */
void cx_note_with(const cx_parser *p, wasmicc_span sp, const char *msg, const char *a, const char *b, const char *c)
{
    (void)wasmicc_diag_add(p->diags, WASMICC_DIAG_NOTE, sp, cx_fill_in(p, msg, a, b, c), NULL);
}

/* Like cx_error_with, and says whether the error was shown, so that notes may follow it. */
int cx_error_call(cx_parser *p, wasmicc_span sp, const char *msg, const char *a, const char *b, const char *c)
{
    const uint32_t before = p->diags != NULL ? p->diags->error_count : 0u;
    cx_error_with(p, sp, msg, NULL, a, b, c);
    return p->diags != NULL && p->diags->error_count > before;
}

/* Reports an error whose text and fix name a, b and c as %1, %2 and %3. */
void cx_error_with(
    cx_parser *p, wasmicc_span sp, const char *msg, const char *fix, const char *a, const char *b, const char *c)
{
    const char *names[3];
    if (p->soft_mode != CXSOFT_NONE || p->is_quiet) { /* the text would not be shown */
        cx_error_always(p, sp, msg, fix);
        return;
    }
    names[0] = a;
    names[1] = b;
    names[2] = c;
    cx_error_always(p, sp, fill_in(p, msg, names), fill_in(p, fix, names));
}

/* Says whether an earlier error left ty unknown or without some of its members. */
int cx_is_broken_type(const wasmicc_cx_type *ty)
{
    while (ty != NULL && (wasmicc_cx_type_is_ref(ty) || ty->kind == WASMICC_CX_PTR)) ty = ty->pointee;
    while (ty != NULL && ty->kind == WASMICC_CX_ARRAY) ty = ty->elem;
    if (ty == NULL) return 0;
    if (ty->kind == WASMICC_CX_TPARAM) return 1;
    for (; ty != NULL && ty->cls != NULL; ty = ty->cls->base_class) if (ty->cls->is_broken) return 1;
    return 0;
}

/* Reports operands of types a and b that op does not take; b is NULL when there is one. */
void cx_error_operands(
    cx_parser *p, wasmicc_span sp, const char *op, const wasmicc_cx_type *a, const wasmicc_cx_type *b)
{
    if (p->soft_mode != CXSOFT_NONE || p->is_quiet) {
        cx_error_always(p, sp, "", NULL);
        return;
    }
    if (cx_is_broken_type(a) || cx_is_broken_type(b)) return;
    cx_error_with(p, sp, b != NULL ? "no '%1' for '%2' and '%3'" : "no '%1' for '%2'", NULL, op, cx_type_text(p, a),
                  b != NULL ? cx_type_text(p, b) : NULL);
}

/* Says whether the value of e comes from more than names and operators. */
static int has_call(const wasmicc_cx_expr *e)
{
    switch (e->kind) {
    case WASMICC_CXEXPR_INT_LIT:
    case WASMICC_CXEXPR_FLOAT_LIT:
    case WASMICC_CXEXPR_IDENT:
        return 0;
    case WASMICC_CXEXPR_UNARY:
        return has_call(e->as.unary.operand);
    case WASMICC_CXEXPR_BINARY:
        return has_call(e->as.binary.lhs) || has_call(e->as.binary.rhs);
    default:
        return 1;
    }
}

/* Reports that e is not constant, unless that may follow from an error in what it calls. */
void cx_error_constant(cx_parser *p, const wasmicc_cx_expr *e, wasmicc_span sp, const char *msg)
{
    const uint32_t before = p->diags != NULL ? p->diags->error_count : 0u;
    if (e != NULL && (cx_type_is_dependent(e->type) || (before > 0u && has_call(e)))) return;
    cx_error_always(p, sp, msg, NULL);
    if (p->eval_stop.why != NULL && p->diags != NULL && p->diags->error_count > before) {
        cx_note_with(p, p->eval_stop.at, p->eval_stop.why, NULL, NULL, NULL);
    }
}

/* Reports an error whose text and fix name the types a and b as %1 and %2. */
void cx_error_types(
    cx_parser *p, wasmicc_span sp, const char *msg, const char *fix, const wasmicc_cx_type *a, const wasmicc_cx_type *b)
{
    const int is_shown = p->soft_mode == CXSOFT_NONE && !p->is_quiet;
    if (is_shown && (cx_is_broken_type(a) || (b != NULL && cx_is_broken_type(b)))) return;
    cx_error_with(p, sp, msg, fix, is_shown ? cx_type_text(p, a) : NULL,
                  is_shown && b != NULL ? cx_type_text(p, b) : NULL, NULL);
}

/* The type of something that an error left unknown; checks leave it alone. */
const wasmicc_cx_type *cx_unknown_type(const cx_parser *p) { return wasmicc_cx_type_tparam(p->arena, -1, "(unknown type)"); }

const char *cx_number_text(const cx_parser *p, uint32_t n)
{
    char digits[11];
    size_t at = sizeof(digits) - 1u;
    digits[at] = '\0';
    do digits[--at] = (char)('0' + n % 10u); while ((n /= 10u) != 0u);
    return cx_join(p, digits + at, "", "");
}

static const wasmicc_cx_sym *find_similar_sym(const cx_parser *p, const char *name);

/* The scoped enum that has an enumerator of this name and can be seen from here. */
static const wasmicc_cx_type *enum_with(const cx_parser *p, const char *name)
{
    const cx_scope *s;
    size_t i;
    uint32_t k;
    for (s = p->scope; s != NULL; s = s->parent) {
        for (i = 0u; i < s->tag_count; ++i) {
            const wasmicc_cx_type *t = s->tags[i].type;
            if (t == NULL || t->kind != WASMICC_CX_ENUM || !t->is_scoped_enum) continue;
            for (k = 0u; k < t->enum_count; ++k) {
                if (strcmp(t->enum_names[k], name) == 0) return t;
            }
        }
    }
    return NULL;
}

/* Says whether scope s itself declares name. */
static int declares(const cx_scope *s, const char *name)
{
    size_t i;
    if (cx_lookup_sym_in(s, name) != NULL) return 1;
    for (i = 0u; i < s->tag_count; ++i) if (s->tags[i].name != NULL && strcmp(s->tags[i].name, name) == 0) return 1;
    for (i = 0u; i < s->template_count; ++i) if (strcmp(s->templates[i]->name, name) == 0) return 1;
    return 0;
}

/* Says whether names of std are used here without "std::". */
static int opens_std(const cx_parser *p, const cx_namespace *std_ns)
{
    const cx_scope *s;
    size_t i;
    for (s = p->scope; s != NULL; s = s->parent) {
        for (i = 0u; i < s->using_ns_count; ++i) if (s->using_ns[i] == std_ns) return 1;
    }
    return 0;
}

/* Reports a name of the standard library whose header or feature is missing, once for each; 0 when it is not such a name. */
int cx_error_missing_header(cx_parser *p, const char *name, int is_qualified, wasmicc_span sp)
{
    const cx_namespace *std_ns = cx_lookup_ns_unqual(p, "std");
    const cx_std_names *known = cx_find_std_name(name);
    size_t i;
    const char **list, *header;
    if (std_ns != NULL && declares(std_ns->scope, name)) return 0;
    if (cx_feature_of_std_name(name) != CXFEAT_NONE && (is_qualified || (std_ns != NULL && opens_std(p, std_ns)))) {
        cx_error_unsupported(p, cx_feature_of_std_name(name), sp);
        return 1;
    }
    if (known == NULL) return 0;
    header = known->header;
    if (p->soft_mode == CXSOFT_NONE && !p->is_quiet) {
        for (i = 0u; i < p->missing_header_count; ++i) {
            if (strcmp(p->missing_headers[i], header) != 0) continue;
            p->is_quiet = 1;
            return 1;
        }
        list = (const char **)wasmicc_arena_alloc(p->arena, (i + 1u) * sizeof(*list));
        if (i > 0u) memcpy(list, p->missing_headers, i * sizeof(*list));
        list[p->missing_header_count++] = header;
        p->missing_headers = list;
    }
    cx_error_with(p, sp, is_qualified ? "'std::%1' is not declared" : "use of undeclared identifier '%1'",
                  is_qualified || known->is_global || (std_ns != NULL && opens_std(p, std_ns))
                      ? "add '#include <%2>'" : "add '#include <%2>' and write 'std::%1'",
                  name, header, NULL);
    return 1;
}

/* Says whether the program uses the unknown name at sp in the way that the library's name is used. */
static int fits_std_name(const cx_parser *p, const char *name, wasmicc_span sp)
{
    const cx_std_names *known = cx_find_std_name(name);
    size_t k = p->pos + 1u < p->count ? p->pos + 1u : p->pos;
    if (known != NULL && known->use != CXSTD_CALLED) return known->use == CXSTD_ANYWHERE;
    while (k > 0u && (p->toks[k].span.file_id != sp.file_id || p->toks[k].span.offset != sp.offset)) {
        k--;
    }
    return p->toks[k + 1u].kind == WASMICC_TOK_IDENT || cx_punct_at(p, k + 1u, WASMICC_CPPPUNCT_LPAREN) ||
           cx_punct_at(p, k + 1u, WASMICC_CPPPUNCT_LT);
}

/* Reports a name that nothing declares, with a likely fix when there is one. */
void cx_error_undeclared(cx_parser *p, const char *name, wasmicc_span sp)
{
    const wasmicc_cx_type *en;
    const wasmicc_cx_sym *like;
    const cx_namespace *std_ns = NULL;
    const char *near = NULL, *fix = NULL;
    int is_in_std = 0;
    if (p->soft_mode == CXSOFT_NONE && !p->is_quiet) {
        const wasmicc_cx_sym *seen = cx_lookup_sym(p, name);
        if ((seen != NULL && seen->is_missing) || (p->cur_class != NULL && p->cur_class->cls != NULL && p->cur_class->cls->lacks_base)) {
            p->is_quiet = 1;
            return;
        }
        if (cx_feature_of_word(name) != CXFEAT_NONE) {
            cx_error_unsupported(p, cx_feature_of_word(name), sp);
            return;
        }
        en = enum_with(p, name);
        like = find_similar_sym(p, name);
        std_ns = cx_lookup_ns_unqual(p, "std");
        near = en != NULL ? en->tag : like != NULL ? like->name : NULL;
        if (near != NULL) fix = en != NULL ? "write '%2::%1'" : "did you mean '%2'?";
        if (en == NULL && (like == NULL || cx_in_library(p, like->span) || cx_find_std_name(near) != NULL) && fits_std_name(p, name, sp)) {
            is_in_std = std_ns != NULL && declares(std_ns->scope, name);
            if (is_in_std) fix = "write 'std::%1'"; /* better than a name like it */
            else if (cx_error_missing_header(p, name, 0, sp)) return;
        }
    }
    cx_error_with(p, sp, "use of undeclared identifier '%1'", fix, name, near, NULL);
    if (is_in_std) { /* go on as if the program said so */
        cx_scope *here = p->scope;
        p->scope = p->global_scope;
        (void)cx_import_name(p, std_ns, name);
        p->scope = here;
    }
}

/* The name in ns that is most like name, or NULL. */
const char *cx_find_similar_in_ns(const cx_namespace *ns, const char *name)
{
    const cx_scope *s = ns->scope;
    const char *best = NULL;
    uint32_t best_d = strlen(name) <= 4u ? 2u : 3u, d;
    size_t i, n = strlen(name) < 2u ? 0u : s->sym_count + s->tag_count + s->template_count;
    for (i = 0u; i < n; ++i) {
        const char *cand = i < s->sym_count ? s->syms[i]->name
            : i < s->sym_count + s->tag_count ? s->tags[i - s->sym_count].name
            : s->templates[i - s->sym_count - s->tag_count]->name;
        if (cand == NULL || cand[0] == '_') continue;
        d = cx_edit_dist(name, cand);
        if (d == 0u || d >= best_d) continue;
        best_d = d;
        best = cand;
    }
    return best;
}

/* The member of rec or a base class whose name is most like name, or NULL. */
const char *cx_find_similar_member(const wasmicc_cx_type *rec, const char *name, int only_virtual)
{
    const char *best = NULL;
    uint32_t best_d = 3u, d;
    size_t n = strlen(name), i;
    if (n < 2u) return NULL;
    for (; rec != NULL; rec = rec->cls->base_class) {
        if (rec->unqual_self != NULL) rec = rec->unqual_self;
        if (rec->cls == NULL) break;
        for (i = 0u; i < rec->cls->member_count; ++i) {
            const wasmicc_cx_member *m = &rec->cls->members[i];
            if (m->name == NULL || m->name[0] == '_' || m->kind == WASMICC_CXMEM_CTOR || m->kind == WASMICC_CXMEM_DTOR ||
                strncmp(m->name, "operator", 8u) == 0 || (only_virtual && !m->is_virtual)) {
                continue;
            }
            d = cx_edit_dist(name, m->name);
            if (d > 0u && d < best_d && d <= (n <= 4u ? 1u : 2u)) {
                best_d = d;
                best = m->name;
            }
        }
    }
    return best;
}

/* Says whether the declaration of this member of rec has an error, so that rec seems to lack it. */
int cx_is_broken_member(const wasmicc_cx_type *rec, const char *name)
{
    const wasmicc_cx_sym *sym =
        rec != NULL && rec->cls != NULL && rec->cls->scope != NULL ? cx_lookup_sym_in(rec->cls->scope, name) : NULL;
    return sym != NULL && cx_type_is_dependent(sym->type);
}

/* Reports a member name that type rec does not have. */
void cx_error_no_member(cx_parser *p, const wasmicc_cx_type *rec, const char *name, wasmicc_span sp)
{
    const char *near;
    if (cx_type_is_dependent(rec) || cx_is_broken_type(rec) || cx_is_broken_member(rec, name)) return;
    if (rec != NULL && rec->kind == WASMICC_CX_ENUM) {
        cx_error_with(p, sp, "'%1' has no enumerator named '%2'", NULL, rec->tag, name, NULL);
        return;
    }
    if (!cx_type_is_record(rec)) {
        cx_error_types(p, sp, "'%1' is not a class, so it has no members", NULL, rec, NULL);
        return;
    }
    near = cx_find_similar_member(rec, name, 0);
    cx_error_with(p, sp, "'%1' has no member named '%2'", near != NULL ? "did you mean '%3'?" : NULL,
                  cx_type_text(p, wasmicc_cx_type_unqual(p->arena, rec)), name, near);
}

/* Reports an object of a class that lacks the body of a virtual function. */
void cx_error_abstract(cx_parser *p, const wasmicc_cx_type *ty, wasmicc_span sp)
{
    const wasmicc_cx_class_info *ci = ty->cls;
    size_t k;
    for (k = 0u; k < ci->vtable_size && ci->vtable_entries[k] != NULL; ++k) {}
    cx_error_with(p, sp, "'%1' is abstract, because it does not define '%2'", "define '%2' in a derived class and use that",
                  cx_type_text(p, wasmicc_cx_type_unqual(p->arena, ty)), k < ci->vtable_size && ci->vtable_members[k] != NULL ? ci->vtable_members[k]->name : NULL, NULL);
}

/* Reports a change to e, which is const. */
void cx_error_const(cx_parser *p, const wasmicc_cx_expr *e, wasmicc_span sp)
{
    const wasmicc_cx_expr *base;
    if (e->kind == WASMICC_CXEXPR_UNARY && e->as.unary.op == WASMICC_CUNOP_DEREF &&
        e->as.unary.operand->kind == WASMICC_CXEXPR_IDENT && wasmicc_cx_type_is_ref(e->as.unary.operand->type)) {
        e = e->as.unary.operand;
    }
    if (e->kind == WASMICC_CXEXPR_IDENT && e->as.ident.sym != NULL) {
        cx_error_with(p, e->span, "'%1' is const, so it cannot be changed", NULL, e->as.ident.sym->name, NULL, NULL);
        return;
    }
    if (e->kind != WASMICC_CXEXPR_MEMBER || e->as.member.field_name == NULL) {
        cx_error_always(p, sp, "this value is const, so it cannot be changed", NULL);
        return;
    }
    base = e->as.member.base;
    cx_error_with(p, e->span,
                  base->kind == WASMICC_CXEXPR_IDENT && base->as.ident.sym == p->cur_this_sym && p->cur_this_sym != NULL &&
                          e->as.member.decl_type != NULL && !e->as.member.decl_type->is_const
                      ? "'%1' cannot be changed in a const member function" : "'%1' is const, so it cannot be changed",
                  NULL, e->as.member.field_name, NULL, NULL);
}

/* Reports why the lambda type lam does not convert to the function pointer type to. */
static void error_lambda_convert(cx_parser *p, const wasmicc_cx_type *to, const wasmicc_cx_type *lam, wasmicc_span sp)
{
    const wasmicc_cx_type *want = to->pointee, *have = NULL;
    const wasmicc_cx_member *call = cx_find_class_member(lam, "operator()", WASMICC_CXMEM_METHOD);
    const char *ptr = cx_type_text(p, to);
    size_t i;
    if (!lam->cls->is_captureless_lambda) {
        cx_error_with(p, sp, "a lambda with captures does not convert to '%1'",
                      "leave '[]' empty and pass the values as parameters, or take a std::function", ptr, NULL, NULL);
        return;
    }
    if (call != NULL && call->sym != NULL) have = call->type; /* without the hidden object */
    if (have == NULL) {
        cx_error_with(p, sp, "this generic lambda does not give a function for '%1'", NULL, ptr, NULL, NULL);
        return;
    }
    if (have->param_count != want->param_count) {
        cx_error_with(p, sp, have->param_count > want->param_count ? "this lambda has too many parameters for '%1'" : "this lambda has too few parameters for '%1'",
                      NULL, ptr, NULL, NULL);
        return;
    }
    for (i = 0u; i < have->param_count; ++i) {
        if (wasmicc_cx_type_equal_unqual(have->params[i], want->params[i])) continue;
        cx_error_with(p, sp, "this lambda does not convert to '%1': it has a parameter of type '%2', not '%3'", NULL, ptr,
                      cx_type_text(p, have->params[i]), cx_type_text(p, want->params[i]));
        return;
    }
    cx_error_with(p, sp, "this lambda does not convert to '%1': it returns '%2'", "write '-> %3' after its parameters", ptr,
                  cx_type_text(p, call->sym->type->ret), cx_type_text(p, want->ret));
}

/* Reports value e, which does not convert to type to. */
void cx_error_convert(cx_parser *p, const wasmicc_cx_type *to, const wasmicc_cx_expr *e, wasmicc_span sp)
{
    const wasmicc_cx_type *from = e->type;
    const char *fix = NULL;
    if (from == NULL || to == NULL || cx_type_is_dependent(from) || cx_type_is_dependent(to)) return;
    if (to->kind == WASMICC_CX_PTR && to->pointee->kind == WASMICC_CX_FUNC && from->cls != NULL && from->cls->is_lambda) {
        error_lambda_convert(p, to, from, sp);
        return;
    }
    if (from->kind == WASMICC_CX_ARRAY || from->kind == WASMICC_CX_FUNC) from = wasmicc_cx_type_decay(p->arena, from);
    if (to->kind == WASMICC_CX_PTR) {
        if (from->kind == WASMICC_CX_PTR && from->pointee->kind == WASMICC_CX_VOID) fix = "use static_cast<%2>";
        else if (cx_is_lvalue_expr(e) && wasmicc_cx_type_equal_unqual(from, to->pointee)) fix = "use '&' to take the address";
    } else if (from->kind == WASMICC_CX_PTR && wasmicc_cx_type_equal_unqual(from->pointee, to)) {
        fix = "use '*' to read the value";
    }
    cx_error_types(p, sp, "cannot convert '%1' to '%2'", fix, wasmicc_cx_type_unqual(p->arena, from), wasmicc_cx_type_unqual(p->arena, to));
}

/* The variable or function that can be seen here whose name is most like name, or NULL. */
static const wasmicc_cx_sym *find_similar_sym(const cx_parser *p, const char *name)
{
    const cx_scope *s;
    const wasmicc_cx_sym *best = NULL;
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
                best = s->syms[i];
            }
        }
    }
    return best;
}
