/* What the brackets of a lambda capture: named variables, packs, this, and what a default capture finds. */
#include "cpp_internal.h"

#include <string.h>

#define THIS_FIELD "__this" /* holds a captured this */
#define SELF_FIELD "__self" /* holds a captured *this */

static int in_lambda(const cx_parser *p)
{
    return p->cur_class != NULL && p->cur_class->cls != NULL && p->cur_class->cls->is_lambda;
}

static const wasmicc_cx_member *own_field(const cx_parser *p, const char *name)
{
    return in_lambda(p) ? cx_find_class_member(p->cur_class, name, WASMICC_CXMEM_FIELD) : NULL;
}

/* The class whose members a plain name can mean here, seen through the lambdas around; NULL without an object. */
static const wasmicc_cx_type *class_here(const cx_parser *p)
{
    const wasmicc_cx_member *m;
    if (!in_lambda(p)) return p->cur_this_sym != NULL ? p->cur_class : NULL;
    m = own_field(p, THIS_FIELD);
    if (m != NULL) return m->type->pointee;
    m = own_field(p, SELF_FIELD);
    return m != NULL ? m->type : NULL;
}

/* Says whether this is captured, or needs no capture because no lambda is around. */
int cx_has_this(const cx_parser *p)
{
    return !in_lambda(p) || own_field(p, THIS_FIELD) != NULL || own_field(p, SELF_FIELD) != NULL;
}

/* ---------- Packs ---------- */

/* The field that holds element i of a captured pack; no written name can be the same. */
static const char *element_field(const cx_parser *p, const char *name, size_t i)
{
    return cx_join(p, name, ".", cx_number_text(p, (uint32_t)i));
}

/* The field of the lambda around that holds the pack element which name means now, else name itself. */
const char *cx_captured_element(const cx_parser *p, const char *name)
{
    const cx_scope *s;
    const char *field;
    size_t i;
    if (p->pack_elem_cursor < 0 || !in_lambda(p) || cx_lookup_ppack(p, name) == NULL) return name;
    for (s = p->scope; s != NULL; s = s->parent) {
        for (i = 0u; i < s->ppack_count; ++i) if (strcmp(s->ppacks[i].name, name) == 0) return name;
        if (s->kind == CXSCOPE_FUNC) break;
    }
    field = element_field(p, name, (size_t)p->pack_elem_cursor);
    return own_field(p, field) != NULL ? field : name;
}

/* ---------- Adding captures ---------- */

static const cx_capture *find_capture(const cx_captures *caps, const char *name)
{
    size_t i;
    for (i = 0u; i < caps->count; ++i) if (strcmp(caps->v[i].name, name) == 0) return &caps->v[i];
    return NULL;
}

/* Adds a field of the closure that holds value, or refers to it. */
static void add_capture(cx_parser *p, cx_captures *caps, const char *name, wasmicc_cx_expr *value, int is_ref)
{
    const wasmicc_cx_type *t = value != NULL && value->type != NULL
        ? wasmicc_cx_type_strip_ref(value->type) : wasmicc_cx_type_prim(WASMICC_CX_INT);
    cx_capture *c;
    if (caps->count == caps->cap) {
        size_t nc = caps->cap == 0u ? 8u : caps->cap * 2u;
        cx_capture *grown = (cx_capture *)wasmicc_arena_alloc(p->arena, nc * sizeof(cx_capture));
        if (caps->count > 0u) memcpy(grown, caps->v, caps->count * sizeof(cx_capture));
        caps->v = grown;
        caps->cap = nc;
    }
    c = &caps->v[caps->count++];
    c->name = name;
    c->value = value;
    c->type = is_ref || t->kind == WASMICC_CX_FUNC ? (const wasmicc_cx_type *)wasmicc_cx_type_lref(p->arena, t)
                                                   : (const wasmicc_cx_type *)wasmicc_cx_type_unqual(p->arena, t);
}

/* Captures the elements of the parameter pack name. */
static void add_pack(cx_parser *p, cx_captures *caps, const char *name, int is_ref, wasmicc_span sp)
{
    const int saved = p->pack_elem_cursor;
    const size_t n = cx_lookup_ppack(p, name)->count;
    size_t i;
    for (i = 0u; i < n; ++i) {
        p->pack_elem_cursor = (int)i;
        add_capture(p, caps, element_field(p, name, i), cx_name_expr(p, name, sp), is_ref);
    }
    p->pack_elem_cursor = saved;
}

static void add_this(cx_parser *p, cx_captures *caps, int is_copy, wasmicc_span sp)
{
    wasmicc_cx_expr *e = cx_this_expr(p, sp), *obj;
    if (!is_copy || cx_type_is_dependent(e->type)) {
        add_capture(p, caps, THIS_FIELD, e, 0);
        return;
    }
    obj = cx_alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
    obj->as.unary.op = WASMICC_CUNOP_DEREF;
    obj->as.unary.operand = e;
    obj->type = e->type->pointee;
    add_capture(p, caps, SELF_FIELD, obj, 0);
}

static int holds_this(const cx_captures *caps)
{
    return find_capture(caps, THIS_FIELD) != NULL || find_capture(caps, SELF_FIELD) != NULL;
}

/* ---------- Named captures ---------- */

/* Says whether name is a variable that a lambda can capture here, and reports it when it is not. */
static int check_variable(cx_parser *p, const char *name, wasmicc_span sp)
{
    const wasmicc_cx_sym *sym;
    int is_local;
    if (own_field(p, cx_captured_element(p, name)) != NULL && cx_lookup_local_above_class(p, name) == NULL) return 1;
    sym = cx_lookup_sym(p, name);
    is_local = sym != NULL && (sym->kind == WASMICC_CXSYM_LOCAL || sym->kind == WASMICC_CXSYM_PARAM);
    if (!is_local && class_here(p) != NULL && cx_find_member_in_hierarchy(class_here(p), name, -1, NULL, NULL) != NULL) {
        cx_error_with(p, sp, "'%1' is a member, so it cannot be captured by itself", "write [this]", name, NULL, NULL);
    } else if (sym == NULL && cx_lookup_template(p, name) == NULL) {
        cx_error_undeclared(p, name, sp);
    } else if (sym != NULL && cx_type_is_dependent(sym->type)) {
        return 1;
    } else if (sym != NULL && (sym->kind == WASMICC_CXSYM_GLOBAL || (is_local && (sym->is_static || sym->is_extern)))) {
        cx_error_with(p, sp, "'%1' can be used in a lambda without a capture", "remove it from the brackets", name, NULL, NULL);
    } else if (!is_local) {
        cx_error_with(p, sp, "'%1' is not a variable, so it cannot be captured", NULL, name, NULL, NULL);
    } else {
        return 1;
    }
    return 0;
}

/* Reads the value of a capture such as [n = f()]; NULL when there is none. */
static wasmicc_cx_expr *parse_capture_value(cx_parser *p)
{
    wasmicc_cx_expr *e;
    if (cx_match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) return cx_parse_assign(p);
    if (cx_match_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
        e = cx_parse_assign(p);
        cx_expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
        return e;
    }
    if (!cx_match_punct(p, WASMICC_CPPPUNCT_LBRACE)) return NULL;
    e = cx_parse_assign(p);
    cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACE, "expected '}'", "insert '}'");
    return e;
}

static void parse_named(cx_parser *p, cx_captures *caps, int is_ref)
{
    const wasmicc_tok *t = cx_advance(p);
    const char *name = t->text;
    wasmicc_cx_expr *value = parse_capture_value(p);
    const int is_pack = value == NULL && cx_match_punct(p, WASMICC_CPPPUNCT_ELLIPSIS);
    size_t i;
    for (i = 0u; i < caps->named_count; ++i) {
        if (strcmp(caps->named[i], name) != 0) continue;
        cx_error_with(p, t->span, "'%1' is captured twice", "remove this one", name, NULL, NULL);
        return;
    }
    if (caps->named_count == caps->named_cap) {
        size_t nc = caps->named_cap == 0u ? 8u : caps->named_cap * 2u;
        const char **grown = (const char **)wasmicc_arena_alloc(p->arena, nc * sizeof(const char *));
        if (caps->named_count > 0u) memcpy(grown, caps->named, caps->named_count * sizeof(const char *));
        caps->named = grown;
        caps->named_cap = nc;
    }
    caps->named[caps->named_count++] = name;
    if (value != NULL) {
        add_capture(p, caps, name, is_ref ? value : cx_decay(p, value), is_ref);
        return;
    }
    if (caps->mode == (is_ref ? CXCAP_REF : CXCAP_COPY)) {
        cx_error_with(p, t->span, is_ref ? "[&] already captures '%1' by reference" : "[=] already captures '%1' by copy",
                      is_ref ? "write [&, %1] for a copy" : "write [=, &%1] for a reference", name, NULL, NULL);
        return;
    }
    if (is_pack) {
        if (cx_lookup_ppack(p, name) != NULL) add_pack(p, caps, name, is_ref, t->span);
        else cx_error_with(p, t->span, "'%1' is not a pack of parameters", "remove '...'", name, NULL, NULL);
    } else if (p->pack_elem_cursor < 0 && cx_lookup_ppack(p, name) != NULL && cx_lookup_local_above_class(p, name) == NULL) {
        cx_error_with(p, t->span, "'%1' is a pack of parameters", is_ref ? "write [&%1...]" : "write [%1...]", name, NULL, NULL);
    } else if (check_variable(p, name, t->span)) {
        add_capture(p, caps, name, cx_name_expr(p, name, t->span), is_ref);
    }
}

/* Reads "[" ... "]" from behind the first bracket. */
void cx_parse_captures(cx_parser *p, cx_captures *caps)
{
    int is_first = 1;
    memset(caps, 0, sizeof(*caps));
    if (cx_match_punct(p, WASMICC_CPPPUNCT_RBRACKET)) return;
    do {
        const wasmicc_span sp = cx_peek(p)->span;
        const int is_amp = cx_at_punct(p, WASMICC_CPPPUNCT_AMP);
        if (cx_at_punct(p, WASMICC_CPPPUNCT_ASSIGN) || (is_amp && cx_peek_n(p, 1u)->kind != WASMICC_TOK_IDENT)) {
            cx_advance(p);
            if (caps->mode != CXCAP_NONE) {
                cx_error_always(p, sp, "a lambda can have only one default capture", "remove this one");
            } else if (!is_first) {
                cx_error_always(p, sp, "a default capture must come first", is_amp ? "write [&, ...]" : "write [=, ...]");
            }
            caps->mode = is_amp ? CXCAP_REF : CXCAP_COPY;
        } else if (cx_at_kw(p, WASMICC_CPPKW_THIS) ||
                   (cx_at_punct(p, WASMICC_CPPPUNCT_STAR) && cx_peek_n(p, 1u)->subkind == WASMICC_CPPKW_THIS &&
                    cx_peek_n(p, 1u)->kind == WASMICC_TOK_KEYWORD)) {
            const int is_copy = cx_match_punct(p, WASMICC_CPPPUNCT_STAR);
            cx_advance(p);
            if (holds_this(caps)) cx_error_always(p, sp, "'this' is captured twice", "remove this one");
            else add_this(p, caps, is_copy, sp);
        } else {
            if (is_amp) cx_advance(p);
            if (cx_peek(p)->kind != WASMICC_TOK_IDENT) {
                cx_error_at(p, cx_peek(p)->span, "expected the name of a variable to capture", NULL);
                return;
            }
            parse_named(p, caps, is_amp);
        }
        is_first = 0;
    } while (cx_match_punct(p, WASMICC_CPPPUNCT_COMMA));
    cx_expect_punct(p, WASMICC_CPPPUNCT_RBRACKET, "expected ']' closing lambda captures", "insert ']'");
}

/* ---------- Default captures ---------- */

/* Finds the parameter called name in the list that opens at lparen; 0 when there is none. */
static size_t param_named(const cx_parser *p, size_t lparen, const char *name)
{
    size_t k;
    int depth = 0, in_default = 0;
    if (lparen == 0u) return 0u;
    for (k = lparen + 1u; k < p->count && depth >= 0; ++k) {
        const wasmicc_tok *t = &p->toks[k];
        if (t->kind == WASMICC_TOK_PUNCT) {
            if (cx_punct_at(p, k, WASMICC_CPPPUNCT_LPAREN) || cx_punct_at(p, k, WASMICC_CPPPUNCT_LBRACKET) ||
                cx_punct_at(p, k, WASMICC_CPPPUNCT_LBRACE)) {
                depth++;
            } else if (cx_punct_at(p, k, WASMICC_CPPPUNCT_RPAREN) || cx_punct_at(p, k, WASMICC_CPPPUNCT_RBRACKET) ||
                       cx_punct_at(p, k, WASMICC_CPPPUNCT_RBRACE)) {
                depth--;
            } else if (depth == 0 && cx_punct_at(p, k, WASMICC_CPPPUNCT_ASSIGN)) {
                in_default = 1;
            } else if (depth == 0 && cx_punct_at(p, k, WASMICC_CPPPUNCT_COMMA)) {
                in_default = 0;
            }
            continue;
        }
        if (in_default || t->kind != WASMICC_TOK_IDENT || strcmp(t->text, name) != 0) continue;
        if (depth == 0 && (cx_punct_at(p, k + 1u, WASMICC_CPPPUNCT_COMMA) || cx_punct_at(p, k + 1u, WASMICC_CPPPUNCT_RPAREN) ||
                           cx_punct_at(p, k + 1u, WASMICC_CPPPUNCT_ASSIGN) || cx_punct_at(p, k + 1u, WASMICC_CPPPUNCT_LBRACKET))) {
            return k;
        }
        if (depth == 1 && (cx_punct_at(p, k - 1u, WASMICC_CPPPUNCT_STAR) || cx_punct_at(p, k - 1u, WASMICC_CPPPUNCT_AMP))) {
            return k; /* as in int (*name)(int) */
        }
    }
    return 0u;
}

/* Reports a parameter with the name of a capture. */
void cx_check_capture_params(cx_parser *p, const cx_captures *caps, size_t lparen)
{
    size_t i, at;
    for (i = 0u; i < caps->named_count; ++i) {
        at = param_named(p, lparen, caps->named[i]);
        if (at == 0u) continue;
        cx_error_with(p, p->toks[at].span, "this lambda captures '%1', so no parameter can have that name", NULL, caps->named[i], NULL, NULL);
    }
}

/* Says whether every token of the call at k, behind its name, is a literal, so that it can be resolved at once. */
static int is_literal_call(const cx_parser *p, size_t k)
{
    if (!cx_punct_at(p, ++k, WASMICC_CPPPUNCT_LPAREN)) return 0;
    for (++k; !cx_punct_at(p, k, WASMICC_CPPPUNCT_RPAREN); ++k) {
        const wasmicc_tok_kind kind = p->toks[k].kind;
        if (kind == WASMICC_TOK_EOF || kind == WASMICC_TOK_IDENT || kind == WASMICC_TOK_KEYWORD) return 0;
        if (kind == WASMICC_TOK_PUNCT && !cx_punct_at(p, k, WASMICC_CPPPUNCT_COMMA)) return 0;
    }
    return 1;
}

/* Says whether the member called at token k of a lambda needs the object: not one that is static for certain. */
static int needs_object(cx_parser *p, const wasmicc_cx_type *rec, size_t k)
{
    const char *name = p->toks[k].text;
    const wasmicc_cx_member *m = cx_find_member_in_hierarchy(rec, name, -1, NULL, NULL);
    wasmicc_cx_sym **fns = NULL;
    size_t cnt = 0u, cap = 0u, i, members = 0u;
    cx_soft_ctx soft;
    const wasmicc_cx_expr *e;
    int is_static;
    if (m == NULL) return 0;
    if (m->kind == WASMICC_CXMEM_STATIC_VAR || m->kind == WASMICC_CXMEM_TYPEDEF) return 0;
    if (m->kind != WASMICC_CXMEM_METHOD || cx_find_class_member_template(rec, name) != NULL) return 1;
    cx_collect_hierarchy_methods(rec, name, &fns, &cnt, &cap, p->arena);
    for (i = 0u; i < cnt; ++i) members += fns[i]->is_member_func != 0;
    if (members == 0u || members == cnt || !is_literal_call(p, k)) return members > 0u;
    cx_soft_enter(p, &soft, CXSOFT_SUBST);
    p->pos = k;
    e = cx_parse_assign(p);
    while (e->kind == WASMICC_CXEXPR_UNARY) e = e->as.unary.operand;
    is_static = e->kind == WASMICC_CXEXPR_CALL && e->as.call.callee->kind == WASMICC_CXEXPR_IDENT &&
                e->as.call.callee->as.ident.sym != NULL && !e->as.call.callee->as.ident.sym->is_member_func;
    if (p->soft_failed) is_static = 0;
    (void)cx_soft_leave(p, &soft);
    return !is_static;
}

/* Gives the token after "sizeof (...)" at k, where nothing is captured, or k. */
static size_t skip_sizeof(const cx_parser *p, size_t k)
{
    size_t depth = 0u, at = k + 1u;
    if (p->toks[k].kind != WASMICC_TOK_KEYWORD || p->toks[k].subkind != WASMICC_CPPKW_SIZEOF ||
        !cx_punct_at(p, at, WASMICC_CPPPUNCT_LPAREN)) return k;
    for (; at < p->count; ++at) {
        if (cx_punct_at(p, at, WASMICC_CPPPUNCT_LPAREN)) depth++;
        if (cx_punct_at(p, at, WASMICC_CPPPUNCT_RPAREN) && --depth == 0u) return at;
    }
    return k;
}

/* Captures what the body between two tokens uses of the variables around it, when the lambda has a default capture. */
void cx_add_default_captures(cx_parser *p, cx_captures *caps, size_t lparen, size_t body_start, size_t body_end)
{
    const int is_ref = caps->mode == CXCAP_REF;
    size_t k;
    if (caps->mode == CXCAP_NONE) return;
    for (k = body_start + 1u; k < body_end && k < p->count; ++k) {
        const wasmicc_tok *t = &p->toks[k = skip_sizeof(p, k)];
        const cx_ppack_binding *pack;
        const wasmicc_cx_sym *sym;
        if (t->kind == WASMICC_TOK_KEYWORD && t->subkind == WASMICC_CPPKW_THIS) {
            if (class_here(p) != NULL && !holds_this(caps)) add_this(p, caps, 0, t->span);
            continue;
        }
        if (t->kind != WASMICC_TOK_IDENT || cx_punct_at(p, k - 1u, WASMICC_CPPPUNCT_DOT) ||
            cx_punct_at(p, k - 1u, WASMICC_CPPPUNCT_ARROW) || cx_punct_at(p, k - 1u, WASMICC_CPPPUNCT_COLONCOLON) ||
            cx_punct_at(p, k + 1u, WASMICC_CPPPUNCT_COLONCOLON) || find_capture(caps, t->text) != NULL ||
            param_named(p, lparen, t->text) != 0u) {
            continue;
        }
        sym = cx_lookup_local_above_class(p, t->text);
        pack = sym == NULL ? cx_lookup_ppack(p, t->text) : NULL;
        if (pack != NULL && (p->pack_elem_cursor < 0 || cx_is_expanded_inside(p, k, body_end))) {
            const int is_size = cx_punct_at(p, k - 2u, WASMICC_CPPPUNCT_ELLIPSIS) && cx_punct_at(p, k - 1u, WASMICC_CPPPUNCT_LPAREN);
            if (!is_size && pack->count > 0u && find_capture(caps, element_field(p, t->text, 0u)) == NULL) {
                add_pack(p, caps, t->text, is_ref, t->span);
            }
            continue;
        }
        if (pack != NULL) sym = cx_lookup_sym(p, t->text);
        if (sym != NULL ? (sym->kind == WASMICC_CXSYM_LOCAL || sym->kind == WASMICC_CXSYM_PARAM) && !sym->is_static && !sym->is_extern
                        : own_field(p, t->text) != NULL) {
            add_capture(p, caps, t->text, cx_name_expr(p, t->text, t->span), is_ref);
        } else if (sym == NULL && !holds_this(caps) && class_here(p) != NULL &&
                   needs_object(p, class_here(p), k)) {
            add_this(p, caps, 0, t->span);
        }
    }
}
