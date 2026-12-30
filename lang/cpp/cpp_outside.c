/* cpp_outside.c: definitions written outside their class or namespace, as in "int *Outer::Inner::f() {}". */
#include "cpp_internal.h"
#include <string.h>

static int punct_at(const cx_parser *p, size_t pos, wasmicc_cpp_punct_id pu)
{
    return pos < p->count && p->toks[pos].kind == WASMICC_TOK_PUNCT && p->toks[pos].subkind == (int)pu;
}

static int kw_at(const cx_parser *p, size_t pos, wasmicc_cpp_kw_id kw)
{
    return pos < p->count && p->toks[pos].kind == WASMICC_TOK_KEYWORD && p->toks[pos].subkind == (int)kw;
}

static int ident_at(const cx_parser *p, size_t pos)
{
    return pos < p->count && p->toks[pos].kind == WASMICC_TOK_IDENT;
}

/* ---------- Names with a qualifier ---------- */

/* Reads "A::B<C>::" from pos; end gets the place after the last "::", last the final name. */
static int scan_qualifier(const cx_parser *p, size_t pos, size_t *end, size_t *last)
{
    int found = 0;
    if (punct_at(p, pos, WASMICC_CPPPUNCT_COLONCOLON)) {
        *end = ++pos;
        *last = pos;
        found = 1;
    }
    while (ident_at(p, pos)) {
        size_t next = pos + 1u;
        if (punct_at(p, next, WASMICC_CPPPUNCT_LT) && !cx_skip_tmpl_angle_pos(p, next, &next)) break;
        if (!punct_at(p, next, WASMICC_CPPPUNCT_COLONCOLON)) break;
        *last = pos;
        pos = next + 1u;
        if (kw_at(p, pos, WASMICC_CPPKW_TEMPLATE)) pos++; /* it only says that the next name is a template */
        *end = pos;
        found = 1;
    }
    return found;
}

/* Says whether a qualified name such as Outer::f starts here; end gets the place of f. */
int cx_at_outside_name(const cx_parser *p, size_t *end)
{
    size_t last;
    return scan_qualifier(p, p->pos, end, &last) &&
           (ident_at(p, *end) || kw_at(p, *end, WASMICC_CPPKW_OPERATOR));
}

/* Says whether a pointer to member such as "Outer::Inner::*" starts at pos; end gets the place of the star. */
int cx_at_member_star(const cx_parser *p, size_t pos, size_t *end)
{
    size_t last;
    return scan_qualifier(p, pos, end, &last) && punct_at(p, *end, WASMICC_CPPPUNCT_STAR);
}

/* Gives the class that the qualifier from here to end names, or NULL; does not move. */
const wasmicc_cx_type *cx_qualifier_class(cx_parser *p, size_t end)
{
    const size_t start = p->pos;
    const int saved_gt = p->pending_gt;
    cx_namespace *ns = NULL;
    const wasmicc_cx_type *rec = end == start + 2u && ident_at(p, start) ? cx_lookup_tag(p, p->toks[start].text) : NULL;
    if (rec == NULL) (void)cx_resolve_operator_scope(p, end, &ns, &rec);
    p->pos = start;
    p->pending_gt = saved_gt;
    return rec != NULL && rec->unqual_self != NULL ? rec->unqual_self : rec;
}

/* Says whether the name at end is the same as the one before its last "::", as in A<int>::A. */
int cx_repeats_qualifier(const cx_parser *p, size_t end)
{
    size_t e, last;
    return ident_at(p, end) && scan_qualifier(p, p->pos, &e, &last) && e == end && ident_at(p, last) &&
           strcmp(p->toks[last].text, p->toks[end].text) == 0;
}

/* Says whether the qualified name that starts at pos and ends at end names a constructor. */
static int names_ctor(const cx_parser *p, size_t pos, size_t end)
{
    size_t e, last;
    return ident_at(p, end) && punct_at(p, end + 1u, WASMICC_CPPPUNCT_LPAREN) &&
           scan_qualifier(p, pos, &e, &last) && e == end && ident_at(p, last) &&
           strcmp(p->toks[last].text, p->toks[end].text) == 0;
}

/* ---------- Entering a class or namespace ---------- */

void cx_save_place(const cx_parser *p, cx_place *pl)
{
    pl->scope = p->scope;
    pl->ns = p->cur_ns;
    pl->cls = p->cur_class;
}

void cx_restore_place(cx_parser *p, const cx_place *pl)
{
    p->scope = pl->scope;
    p->cur_ns = pl->ns;
    p->cur_class = pl->cls;
}

/* Copies the class scopes of s so that they look outward into base, which holds template parameters. */
static cx_scope *rebase_class_scope(cx_parser *p, const cx_scope *s, cx_scope *base)
{
    cx_scope *copy;
    while (s != NULL && s->class_scope == NULL) s = s->parent;
    if (s == NULL) return base;
    copy = (cx_scope *)wasmicc_arena_alloc(p->arena, sizeof(cx_scope));
    *copy = *s;
    memset(copy->index, 0, sizeof(copy->index)); /* s goes on using its own */
    copy->parent = rebase_class_scope(p, s->parent, base);
    return copy;
}

/* Continues inside rec, or inside ns when rec is NULL. */
void cx_enter_place(cx_parser *p, cx_namespace *ns, wasmicc_cx_type *rec)
{
    cx_scope *s;
    int in_template = p->scope != p->cur_ns->scope;
    if (rec == NULL) {
        for (s = p->scope; s != NULL && s != ns->scope; s = s->parent) {}
        if (s == NULL) p->scope = ns->scope;
        p->cur_ns = ns;
        return;
    }
    p->cur_class = rec;
    if (rec->cls->scope == NULL) return;
    for (s = p->scope; s != NULL && s->class_scope != rec; s = s->parent) {}
    if (s == NULL) {
        s = (cx_scope *)rec->cls->scope;
        p->scope = in_template ? rebase_class_scope(p, s, p->scope) : s;
    }
    p->cur_ns = (cx_namespace *)rec->cls->def_ns;
}

/* Moves past the qualifier that ends at end and enters what it names; 0 when there is no such thing. */
int cx_enter_qualifier(cx_parser *p, size_t end, cx_namespace **out_ns, wasmicc_cx_type **out_rec)
{
    const wasmicc_cx_type *rec = NULL;
    wasmicc_span sp = cx_peek(p)->span;
    int ok = cx_resolve_operator_scope(p, end, out_ns, &rec);
    p->pos = end;
    p->pending_gt = 0;
    *out_rec = (wasmicc_cx_type *)rec;
    if (!ok || (*out_ns == NULL && rec == NULL)) {
        cx_error_with(p, sp, "'%1' is not a class or namespace", NULL, cx_punct_at(p, end - 1u, WASMICC_CPPPUNCT_COLONCOLON) && end > 1u &&
                      p->toks[end - 2u].kind == WASMICC_TOK_IDENT ? p->toks[end - 2u].text : "this", NULL, NULL);
        p->panic = 1;
        *out_ns = NULL;
        *out_rec = NULL;
        return 0;
    }
    cx_enter_place(p, *out_ns, *out_rec);
    return 1;
}

/* ---------- Member functions ---------- */

/* Reads const, &, && and noexcept after a parameter list. */
static void parse_fn_quals(cx_parser *p, int *is_const, int *rq)
{
    for (;;) {
        if (cx_match_kw(p, WASMICC_CPPKW_CONST)) *is_const = 1;
        else if (cx_match_punct(p, WASMICC_CPPPUNCT_AMP)) *rq = 1;
        else if (cx_match_punct(p, WASMICC_CPPPUNCT_ANDAND)) *rq = 2;
        else if (cx_match_kw(p, WASMICC_CPPKW_NOEXCEPT)) {
            if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) cx_skip_balanced_parens(p);
        } else return;
    }
}

/* Adds default arguments that only the definition gives. */
static void merge_default_args(cx_parser *p, wasmicc_cx_sym *sym, const cx_declarator *decl)
{
    wasmicc_cx_expr **args;
    size_t k, n = decl->param_count;
    if (decl->default_args == NULL || n == 0u) return;
    args = (wasmicc_cx_expr **)wasmicc_arena_calloc(p->arena, n, sizeof(wasmicc_cx_expr *));
    for (k = 0u; k < n; ++k) {
        args[k] = sym->default_args != NULL && k < sym->default_arg_count ? sym->default_args[k] : NULL;
        if (args[k] != NULL && decl->default_args[k] != NULL && p->in_outside == CXOUT_NONE) {
            cx_error_always(p, decl->param_spans[k], "this parameter has a default value already", "remove this one");
        }
        if (args[k] == NULL) args[k] = decl->default_args[k];
    }
    sym->default_args = args;
    sym->default_arg_count = n;
}

/* Reads what follows the declarator of member m: a body, "= default" or ";". */
static void finish_member_fn(cx_parser *p, wasmicc_cx_type *rec, wasmicc_cx_member *m, const cx_declarator *decl)
{
    wasmicc_span sp = cx_peek(p)->span;
    if (m == NULL || m->sym == NULL || (m->is_defaulted && m->kind != WASMICC_CXMEM_METHOD)) {
        if (decl->name == NULL) cx_error_types(p, decl->span, "'%1' declares no such function", NULL, rec, NULL);
        else cx_error_with(p, decl->span, "'%1' declares no function '%2' with these parameters", NULL, cx_type_text(p, rec), decl->name, NULL);
        p->panic = 1;
        return;
    }
    if (m->body_end > m->body_start && p->in_outside == CXOUT_GENERIC) return; /* an explicit one came first */
    if (p->in_outside == CXOUT_EXPLICIT && m->sym->fn_body != NULL) { /* it replaces the body from the template */
        const cx_fn_body *b = (const cx_fn_body *)m->sym->fn_body;
        if (b->done || b->is_chosen) {
            cx_error_with(p, decl->span, "this specialization comes after '%1' was used", "move it before the first use",
                          m->name, NULL, NULL);
            p->panic = 1;
            return;
        }
        m->sym->fn_body = NULL;
        m->body_start = 0u;
        m->body_end = 0u;
    }
    if (m->body_end > m->body_start && m->sym->fn_body == NULL) {
        cx_error_with(p, decl->span, "'%1' already has a body", NULL, decl->name != NULL ? decl->name : "this function", NULL, NULL);
        p->panic = 1;
        return;
    }
    m->param_names = decl->param_names;
    m->param_count = decl->param_count;
    cx_keep_fn_pack(p, m, decl);
    merge_default_args(p, m->sym, decl);
    if (cx_match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
        if (!cx_match_kw(p, WASMICC_CPPKW_DEFAULT)) {
            cx_error_at(p, sp, "only '= default' can be written outside the class", NULL);
            return;
        }
        cx_default_member(p, rec, m, sp);
        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
    } else if (cx_at_punct(p, WASMICC_CPPPUNCT_COLON) || cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        cx_parse_member_body_range(p, m);
        cx_finish_method_body(p, rec, m);
    } else {
        cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
    }
}

/* Parses the unqualified name and parameters of a constructor, destructor or conversion function; gives the member of rec or NULL. */
static wasmicc_cx_member *parse_special_name(cx_parser *p, wasmicc_cx_type *rec, cx_declarator *out)
{
    const wasmicc_cx_type *void_ty = wasmicc_cx_type_prim(WASMICC_CX_VOID);
    cx_declarator decl;
    wasmicc_cx_member *m;
    int is_const = 0, rq = 0;
    memset(&decl, 0, sizeof(decl));
    decl.span = cx_peek(p)->span;
    if (cx_match_punct(p, WASMICC_CPPPUNCT_TILDE)) {
        size_t after;
        if (ident_at(p, p->pos)) cx_advance(p);
        if (cx_at_punct(p, WASMICC_CPPPUNCT_LT) && cx_skip_tmpl_angle_pos(p, p->pos, &after)) p->pos = after;
        cx_skip_balanced_parens(p);
        m = cx_find_class_member(rec, cx_class_short_name(rec), WASMICC_CXMEM_DTOR);
        parse_fn_quals(p, &is_const, &rq);
    } else if (cx_match_kw(p, WASMICC_CPPKW_OPERATOR)) {
        decl.name = "operator";
        decl.type = wasmicc_cx_type_func(p->arena, cx_parse_conversion_type(p), NULL, 0u, 0);
        cx_skip_balanced_parens(p);
        parse_fn_quals(p, &is_const, &rq);
        m = cx_match_class_method_decl(rec, decl.name, decl.type, is_const, rq, 1);
    } else {
        cx_parse_declarator(p, void_ty, 0, &decl);
        parse_fn_quals(p, &is_const, &rq);
        m = cx_match_class_ctor_decl(rec, decl.type);
    }
    *out = decl;
    return m;
}

/* Enters the class of "C::C(...)", "C::~C()" or "C::operator T()", which have no return type; NULL when none is here. */
static wasmicc_cx_type *enter_special_outside(cx_parser *p, cx_place *saved, int *out_constexpr)
{
    cx_namespace *ns = NULL;
    const wasmicc_cx_type *rec = NULL;
    size_t start = p->pos, q = p->pos, end, last;
    int is_constexpr = 0;
    while (kw_at(p, q, WASMICC_CPPKW_INLINE) || kw_at(p, q, WASMICC_CPPKW_CONSTEXPR)) {
        if (kw_at(p, q, WASMICC_CPPKW_CONSTEXPR)) is_constexpr = 1;
        q++;
    }
    if (!scan_qualifier(p, q, &end, &last)) return NULL;
    if (!punct_at(p, end, WASMICC_CPPPUNCT_TILDE) && !kw_at(p, end, WASMICC_CPPKW_OPERATOR) &&
        !names_ctor(p, q, end)) {
        return NULL;
    }
    p->pos = q;
    if (!cx_resolve_operator_scope(p, end, &ns, &rec) || rec == NULL) {
        p->pos = start;
        p->pending_gt = 0;
        return NULL;
    }
    p->pos = end;
    p->pending_gt = 0;
    cx_save_place(p, saved);
    cx_enter_place(p, ns, (wasmicc_cx_type *)rec);
    *out_constexpr = is_constexpr;
    return (wasmicc_cx_type *)rec;
}

/* Defines a constructor, destructor or conversion function outside its class; 0 when none is here. */
int cx_define_special_outside(cx_parser *p)
{
    cx_place saved;
    cx_declarator decl;
    wasmicc_cx_member *m;
    int is_constexpr;
    wasmicc_cx_type *rec = enter_special_outside(p, &saved, &is_constexpr);
    if (rec == NULL) return 0;
    m = parse_special_name(p, rec, &decl);
    if (m != NULL && m->sym != NULL && is_constexpr) m->sym->is_constexpr = 1;
    finish_member_fn(p, rec, m, &decl);
    cx_restore_place(p, &saved);
    return 1;
}

/* Reads such a name without defining it; out gets the function, or NULL when the class has no such one. */
int cx_find_special_outside(cx_parser *p, wasmicc_cx_type **out_rec, cx_declarator *decl, wasmicc_cx_sym **out)
{
    cx_place saved;
    const wasmicc_cx_member *m;
    int is_constexpr;
    wasmicc_cx_type *rec = enter_special_outside(p, &saved, &is_constexpr);
    if (rec == NULL) return 0;
    *out_rec = rec;
    m = parse_special_name(p, rec, decl);
    *out = m != NULL ? m->sym : NULL;
    cx_restore_place(p, &saved);
    return 1;
}

/* ---------- Members with a type ---------- */

static void define_static_member(cx_parser *p, cx_decl_specs *ds, cx_declarator *decl)
{
    wasmicc_cx_type *rec = decl->qual_rec;
    wasmicc_cx_member *m = cx_find_class_member(rec, decl->name, WASMICC_CXMEM_STATIC_VAR);
    wasmicc_cx_expr **args;
    size_t acnt;
    cx_init_form form;
    cx_inst_ctx ctx;
    size_t after;
    int after_gt;
    if (m == NULL) {
        cx_error_with(p, decl->span, "'%1' declares no static member '%2'", NULL, cx_type_text(p, rec), decl->name, NULL);
        p->panic = 1;
        return;
    }
    if (m->is_defined && p->in_outside == CXOUT_GENERIC) {
        p->panic = 1; /* an explicit one came first; its initialiser is not read */
        return;
    }
    if (!ds->is_auto && !ds->is_constexpr && !cx_check_variable_type(p, m->sym->type, decl)) {
        p->panic = 1;
        return;
    }
    if (m->is_defined) {
        cx_error_with(p, decl->span, "'%1' is already defined", NULL, decl->name, NULL, NULL);
        p->panic = 1;
        return;
    }
    m->is_defined = 1;
    cx_use_fn(p, m->sym, decl->span);
    cx_inst_enter(p, &ctx, p->cur_ns, rec, p->soft_mode);
    if (cx_parse_init_clause(p, &args, &acnt, &form) || !m->sym->is_constexpr) {
        decl->type = cx_complete_decl_type(p, ds, decl->type, &args, &acnt, &form, decl->span);
        if (rec->tmpl_def != NULL || ctx.in_outside != CXOUT_NONE || ds->is_inline) m->sym->is_inline = 1;
        if (acnt > 0u || !m->sym->has_const_int) {
            m->sym->type = decl->type;
            m->type = decl->type;
            cx_set_align(p, m->sym, ds);
            cx_define_global(p, m->sym, args, acnt, form, decl->span);
        }
    }
    after = p->pos;
    after_gt = p->pending_gt;
    (void)cx_inst_leave(p, &ctx);
    p->pos = after;
    p->pending_gt = after_gt;
}

/* Defines the class member that decl names; returns 1 when that ended the whole declaration. */
int cx_define_member_outside(cx_parser *p, cx_decl_specs *ds, cx_declarator *decl)
{
    wasmicc_cx_type *rec = decl->qual_rec;
    const wasmicc_cx_type *fty = decl->type;
    wasmicc_cx_member *m;
    int is_const = 0, rq = decl->ref_qual;
    if (fty == NULL || fty->kind != WASMICC_CX_FUNC) {
        define_static_member(p, ds, decl);
        return 0;
    }
    if (fty->is_const) {
        is_const = 1; /* "const" before a trailing return type */
        fty = wasmicc_cx_type_unqual(p->arena, fty);
    }
    parse_fn_quals(p, &is_const, &rq);
    m = cx_match_class_method_decl(rec, decl->name, fty, is_const, rq, 0);
    if (m != NULL && !m->is_auto_ret && !(ds->is_auto && !decl->has_trailing_ret) &&
        !wasmicc_cx_type_equal_unqual(m->type->ret, fty->ret)) {
        m = NULL;
    }
    if (m != NULL && m->sym != NULL && ds->is_constexpr) m->sym->is_constexpr = 1;
    finish_member_fn(p, rec, m, decl);
    return 1;
}

/* ---------- Templates ---------- */

/* Finds the qualified name that a template declaration from start declares, such as Box<T>::get. */
int cx_find_outside_name(const cx_parser *p, size_t start, cx_outside_name *out)
{
    size_t k = start, end, last, after;
    while (k < p->count && p->toks[k].kind != WASMICC_TOK_EOF) {
        int after_typename = k > start && kw_at(p, k - 1u, WASMICC_CPPKW_TYPENAME);
        if (punct_at(p, k, WASMICC_CPPPUNCT_SEMI) || punct_at(p, k, WASMICC_CPPPUNCT_LBRACE) ||
            punct_at(p, k, WASMICC_CPPPUNCT_ASSIGN) || kw_at(p, k, WASMICC_CPPKW_OPERATOR)) {
            return 0;
        }
        if (kw_at(p, k, WASMICC_CPPKW_TEMPLATE) && cx_skip_tmpl_angle_pos(p, k + 1u, &after)) {
            k = after;
        } else if (scan_qualifier(p, k, &end, &last)) {
            size_t next = end + 1u;
            int is_name = kw_at(p, end, WASMICC_CPPKW_OPERATOR) || punct_at(p, end, WASMICC_CPPPUNCT_TILDE);
            if (ident_at(p, end) && !after_typename) {
                if (punct_at(p, next, WASMICC_CPPPUNCT_LT) && cx_skip_tmpl_angle_pos(p, next, &after)) next = after;
                is_name = punct_at(p, next, WASMICC_CPPPUNCT_ASSIGN) || punct_at(p, next, WASMICC_CPPPUNCT_SEMI) ||
                          punct_at(p, next, WASMICC_CPPPUNCT_LBRACKET) || punct_at(p, next, WASMICC_CPPPUNCT_LBRACE) ||
                          (punct_at(p, next, WASMICC_CPPPUNCT_LPAREN) &&
                           !punct_at(p, next + 1u, WASMICC_CPPPUNCT_STAR) &&
                           !punct_at(p, next + 1u, WASMICC_CPPPUNCT_AMP));
            }
            if (is_name) {
                out->start = k;
                out->end = end;
                out->is_ctor = names_ctor(p, k, end);
                out->is_fn = !ident_at(p, end) || punct_at(p, next, WASMICC_CPPPUNCT_LPAREN);
                return 1;
            }
            k = end;
        } else if (ident_at(p, k) && punct_at(p, k + 1u, WASMICC_CPPPUNCT_LT) &&
                   cx_skip_tmpl_angle_pos(p, k + 1u, &after)) {
            k = after;
        } else if (punct_at(p, k, WASMICC_CPPPUNCT_LPAREN)) {
            if (k > start && kw_at(p, k - 1u, WASMICC_CPPKW_DECLTYPE)) {
                int depth = 0;
                for (; k < p->count; ++k) {
                    if (punct_at(p, k, WASMICC_CPPPUNCT_LPAREN)) depth++;
                    else if (punct_at(p, k, WASMICC_CPPPUNCT_RPAREN) && --depth == 0) break;
                }
            } else if (!punct_at(p, k + 1u, WASMICC_CPPPUNCT_STAR) && !punct_at(p, k + 1u, WASMICC_CPPPUNCT_AMP) &&
                       !punct_at(p, k + 1u, WASMICC_CPPPUNCT_ANDAND)) {
                return 0; /* the parameters of a function without a qualifier */
            }
            k++;
        } else {
            k++;
        }
    }
    return 0;
}

/* Says whether the tokens from start to end use one of the parameters. */
static int range_uses_param(const cx_parser *p, size_t start, size_t end, const cx_tparam *params, size_t pcnt)
{
    size_t i;
    for (; start < end; ++start) {
        if (!ident_at(p, start)) continue;
        for (i = 0u; i < pcnt; ++i) {
            if (params[i].name != NULL && strcmp(params[i].name, p->toks[start].text) == 0) return 1;
        }
    }
    return 0;
}

/* Finds the class template in the qualifier whose arguments use params, or the first one when any is set. */
cx_template_def *cx_find_qualifier_template(
    cx_parser *p, size_t start, size_t end, const cx_tparam *params, size_t pcnt, int any,
    size_t *pat_start, size_t *pat_end)
{
    size_t pos = start;
    if (punct_at(p, pos, WASMICC_CPPPUNCT_COLONCOLON)) pos++;
    while (pos < end) {
        size_t next = pos + 1u;
        if (punct_at(p, next, WASMICC_CPPPUNCT_LT)) {
            if (!cx_skip_tmpl_angle_pos(p, next, &next)) return NULL;
            if (any || range_uses_param(p, pos + 1u, next, params, pcnt)) {
                const char *name = p->toks[pos].text;
                size_t saved_pos = p->pos;
                int saved_gt = p->pending_gt, ok = 1;
                cx_namespace *ns = NULL;
                const wasmicc_cx_type *rec = NULL;
                cx_template_def *td;
                p->pos = start;
                if (pos > start) ok = cx_resolve_operator_scope(p, pos, &ns, &rec);
                p->pos = saved_pos;
                p->pending_gt = saved_gt;
                if (!ok) return NULL;
                td = rec != NULL ? cx_find_class_member_template(rec, name)
                    : ns != NULL ? cx_lookup_template_in_scope_rec(ns->scope, name, 0) : cx_lookup_template(p, name);
                *pat_start = pos + 1u;
                *pat_end = next;
                td = cx_tmpl_canon(td);
                return td != NULL && td->kind == CXTMPL_CLASS ? td : NULL;
            }
        }
        pos = next + 1u;
    }
    return NULL;
}

/* The first template member of rec with this name; it keeps the definitions written outside. */
cx_template_def *cx_outside_holder(const wasmicc_cx_type *rec, const char *name, int is_ctor)
{
    size_t i;
    if (rec == NULL || rec->cls == NULL) return NULL;
    for (i = 0u; i < rec->cls->member_count; ++i) {
        const wasmicc_cx_member *m = &rec->cls->members[i];
        cx_template_def *td = (cx_template_def *)m->tmpl_def;
        if (m->kind == WASMICC_CXMEM_TEMPLATE && td != NULL && td->is_ctor == is_ctor &&
            strcmp(m->name, name) == 0) {
            return td;
        }
    }
    return NULL;
}
