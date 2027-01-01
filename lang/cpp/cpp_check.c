/* Rules for declarations that parse but mean nothing valid: specifiers, operators and template parameters. */
#include "cpp_internal.h"

#include <string.h>

static int is_kw(const wasmcc_tok *t, wasmcc_cpp_kw_id id)
{
    return t->kind == WASMCC_TOK_KEYWORD && t->subkind == (int)id;
}

/* ---------- Members and functions ---------- */

/* Reports specifiers that the member decl of rec cannot have; is_static says the program wrote "static". */
void cx_check_member_specs(cx_parser *p, const wasmcc_cx_type *rec, cx_decl_specs *ds, const cx_declarator *decl)
{
    const int is_fn = decl->type != NULL && decl->type->kind == WASMCC_CX_FUNC;
    if (is_fn && decl->name != NULL && strcmp(decl->name, cx_class_short_name(rec)) == 0) {
        cx_error_always(p, decl->span, "a constructor has no return type", "remove the type in front of it");
    }
    if (ds->is_virtual && (!is_fn || ds->is_static || rec->kind == WASMCC_CX_UNION)) {
        if (!is_fn) cx_error_always(p, decl->span, "only a member function can be virtual", "remove 'virtual'");
        else if (ds->is_static) cx_error_always(p, decl->span, "a static member function cannot be virtual", "remove 'static' or 'virtual'");
        else cx_error_always(p, decl->span, "a union cannot have virtual functions", NULL);
        ds->is_virtual = 0;
    }
    if (ds->is_explicit) {
        cx_error_always(p, decl->span, "only a constructor or a conversion function can be explicit", "remove 'explicit'");
        ds->is_explicit = 0;
    }
    if (ds->is_mutable && is_fn) cx_error_always(p, decl->span, "a function cannot be mutable", "remove 'mutable'");
    if (rec->kind == WASMCC_CX_UNION && !is_fn && !ds->is_static && decl->type != NULL && wasmcc_cx_type_is_ref(decl->type)) {
        cx_error_with(p, decl->span, "a union cannot hold the reference '%1'", "use a pointer", decl->name, NULL, NULL);
    }
}

/* Reads what stands before the name of a destructor, whose '~' is at tilde; returns 1 for "virtual". */
int cx_read_dtor_start(cx_parser *p, const wasmcc_cx_type *rec, size_t tilde)
{
    const wasmcc_span sp = p->toks[tilde].span;
    const wasmcc_tok *name = &p->toks[tilde + 1u];
    int is_virtual = 0;
    for (; p->pos < tilde; cx_advance(p)) {
        const wasmcc_tok *t = cx_peek(p);
        if (is_kw(t, WASMCC_CPPKW_VIRTUAL)) is_virtual = 1;
        else if (is_kw(t, WASMCC_CPPKW_STATIC)) cx_error_always(p, t->span, "a destructor cannot be static", "remove 'static'");
        else if (is_kw(t, WASMCC_CPPKW_CONSTEXPR)) cx_error_always(p, t->span, "a destructor cannot be constexpr", "remove 'constexpr'");
        else if (!is_kw(t, WASMCC_CPPKW_INLINE)) cx_error_always(p, t->span, "a destructor has no return type", "remove the type in front of it");
    }
    cx_advance(p); /* '~' */
    if (is_virtual && rec->kind == WASMCC_CX_UNION) {
        cx_error_always(p, sp, "a union cannot have virtual functions", NULL);
        is_virtual = 0;
    }
    if (name->kind != WASMCC_TOK_IDENT) return is_virtual;
    cx_advance(p);
    if (strcmp(name->text, cx_class_short_name(rec)) != 0) {
        cx_error_with(p, name->span, "the destructor of '%1' must have its name", "write '~%1'", cx_class_short_name(rec), NULL, NULL);
    } else if (rec->cls->has_user_dtor) {
        cx_error_with(p, sp, "'%1' already has a destructor", NULL, name->text, NULL, NULL);
    }
    return is_virtual;
}

/* Reads the empty parameter list of a destructor or conversion; msg reports parameters in it. */
void cx_read_no_params(cx_parser *p, const char *msg)
{
    const size_t first = p->pos + 1u;
    const size_t end = first + (first < p->count && is_kw(&p->toks[first], WASMCC_CPPKW_VOID) ? 1u : 0u);
    if (cx_at_punct(p, WASMCC_CPPPUNCT_LPAREN) && !cx_punct_at(p, first, WASMCC_CPPPUNCT_RPAREN) &&
        !cx_punct_at(p, end, WASMCC_CPPPUNCT_RPAREN)) {
        cx_error_always(p, p->toks[first].span, msg, "leave the parentheses empty");
        cx_skip_balanced_parens(p);
        return;
    }
    cx_expect_punct(p, WASMCC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
    (void)cx_match_kw(p, WASMCC_CPPKW_VOID);
    cx_expect_punct(p, WASMCC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
}

/* Reports specifiers that belong inside a class, on a declaration outside of one. */
void cx_check_outside_specs(cx_parser *p, const cx_decl_specs *ds, const cx_declarator *decl)
{
    if (ds->is_virtual) cx_error_always(p, decl->span, "'virtual' can only be written inside a class", "remove 'virtual'");
    if (ds->is_explicit) cx_error_always(p, decl->span, "'explicit' can only be written inside a class", "remove 'explicit'");
    if (ds->is_static && decl->qual_rec != NULL) {
        cx_error_always(p, decl->span, "'static' can only be written inside the class", "remove 'static'");
    }
}

/* Reports a variable whose type is not the one that an earlier declaration gave it; 0 after an error. */
int cx_check_variable_type(cx_parser *p, const wasmcc_cx_type *known, const cx_declarator *decl)
{
    const wasmcc_cx_type *a = known, *b = decl->type;
    if (a == NULL || b == NULL || cx_type_is_dependent(a) || cx_type_is_dependent(b)) return 1;
    if (a->kind == WASMCC_CX_ARRAY && b->kind == WASMCC_CX_ARRAY && (a->array_len == 0u || b->array_len == 0u)) {
        a = a->elem;
        b = b->elem;
    }
    if (a->is_const == b->is_const && wasmcc_cx_type_equal_unqual(a, b)) return 1;
    cx_error_with(p, decl->span, "'%1' is already declared with type '%2'", NULL, decl->name, cx_type_text(p, known), NULL);
    return 0;
}

/* ---------- Operators ---------- */

typedef struct op_rule {
    const char *name;
    size_t least;  /* operands, the object of a member function included */
    size_t most;
    int is_member; /* only a member function can be this operator */
} op_rule;

/* The operators that do not take exactly two operands; "()" takes any number. */
static const op_rule op_rules[] = {
    { "=", 2u, 2u, 1 }, { "[]", 2u, 2u, 1 }, { "->", 1u, 1u, 1 }, { "()", 0u, (size_t)-1, 1 },
    { "!", 1u, 1u, 0 }, { "~", 1u, 1u, 0 }, { "++", 1u, 2u, 0 }, { "--", 1u, 2u, 0 },
    { "+", 1u, 2u, 0 }, { "-", 1u, 2u, 0 }, { "*", 1u, 2u, 0 }, { "&", 1u, 2u, 0 }
};

static const op_rule *rule_of(const char *op)
{
    static const op_rule two = { "", 2u, 2u, 0 };
    size_t i;
    for (i = 0u; i < sizeof(op_rules) / sizeof(op_rules[0]); ++i) {
        if (strcmp(op_rules[i].name, op) == 0) return &op_rules[i];
    }
    return &two;
}

/* The operator that name stands for, or NULL for other names, "operator new" and literal operators. */
static const char *operator_in(const char *name)
{
    static const char marks[] = "+-*/%^&|~!=<>[(,";
    if (name == NULL || strncmp(name, "operator", 8u) != 0 || name[8] == '\0') return NULL;
    return strchr(marks, name[8]) != NULL ? name + 8 : NULL;
}

static const char *count_text(size_t least, size_t most)
{
    static const char *const exact[] = { "no parameters", "one parameter", "two parameters" };
    if (least == most) return exact[most];
    return least == 0u ? "at most one parameter" : "one or two parameters";
}

/* Reports an operator with a wrong number of parameters, or outside a class where that is not allowed; 0 after an error. */
int cx_check_operator_count(cx_parser *p, const char *name, size_t count, int is_member, wasmcc_span sp)
{
    const char *op = operator_in(name);
    const size_t own = is_member ? 1u : 0u;
    const op_rule *r;
    if (op == NULL) return 1;
    r = rule_of(op);
    if (r->is_member && !is_member) {
        cx_error_with(p, sp, "'%1' must be a member function", NULL, name, NULL, NULL);
        return 0;
    }
    if (count + own >= r->least && count + own <= r->most) return 1;
    cx_error_with(p, sp, "'%1' must have %2 here, not %3", NULL, name,
                  count_text(r->least > own ? r->least - own : 0u, r->most - own), cx_number_text(p, (uint32_t)count));
    return 0;
}

static int is_class_or_enum(const wasmcc_cx_type *t)
{
    t = wasmcc_cx_type_strip_ref(t);
    return cx_type_is_record(t) || t->kind == WASMCC_CX_ENUM || cx_type_is_dependent(t);
}

/* Reports an operator new or delete whose types do not fit. */
static void check_alloc(cx_parser *p, const cx_declarator *decl)
{
    const int is_new = strncmp(decl->name, "operator new", 12u) == 0;
    const wasmcc_cx_type *fty = decl->type, *first = fty->param_count > 0u ? fty->params[0] : NULL;
    const wasmcc_cx_type *void_ty = wasmcc_cx_type_prim(WASMCC_CX_VOID);
    const wasmcc_cx_type *ret = is_new ? wasmcc_cx_type_ptr(p->arena, void_ty) : void_ty;
    const wasmcc_cx_type *want = is_new ? wasmcc_cx_type_prim(WASMCC_CX_ULONG) : wasmcc_cx_type_ptr(p->arena, void_ty);
    if (cx_type_is_dependent(fty)) return;
    if (!wasmcc_cx_type_equal_unqual(fty->ret, ret)) {
        cx_error_with(p, decl->span, "'%1' must return '%2'", NULL, decl->name, cx_type_text(p, ret), NULL);
    } else if (is_new && (first == NULL || !wasmcc_cx_type_equal_unqual(first, want))) {
        cx_error_with(p, decl->span, "the first parameter of '%1' must be 'size_t'", NULL, decl->name, NULL, NULL);
    } else if (!is_new && first == NULL) {
        cx_error_with(p, decl->span, "the first parameter of '%1' must be a pointer", NULL, decl->name, NULL, NULL);
    }
}

/* Reports an operator that decl cannot declare; is_member says it is a member function with an object. */
void cx_check_operator(cx_parser *p, const cx_decl_specs *ds, const cx_declarator *decl, int is_member)
{
    const wasmcc_cx_type *fty = decl->type;
    const char *op = operator_in(decl->name);
    const size_t n = fty->param_count;
    size_t i;
    if (decl->name == NULL) return;
    if (cx_is_alloc_name(decl->name)) {
        check_alloc(p, decl);
        return;
    }
    if (op == NULL || decl->ppack_name != NULL) return;
    if (is_member && ds->is_static) {
        cx_error_with(p, decl->span, "'%1' cannot be static", "remove 'static'", decl->name, NULL, NULL);
        return;
    }
    if (fty->is_variadic && strcmp(op, "()") != 0) {
        cx_error_with(p, decl->span, "'%1' cannot have '...'", NULL, decl->name, NULL, NULL);
        return;
    }
    if (!cx_check_operator_count(p, decl->name, n, is_member, decl->span) || strcmp(op, "()") == 0) return;
    for (i = 0u; decl->default_args != NULL && i < decl->param_count; ++i) {
        if (decl->default_args[i] == NULL) continue;
        cx_error_with(p, decl->param_spans[i], "a parameter of '%1' cannot have a default value", "remove it", decl->name, NULL, NULL);
        return;
    }
    if (!is_member) {
        for (i = 0u; i < n && !is_class_or_enum(fty->params[i]); ++i) {}
        if (i == n) {
            cx_error_with(p, decl->span, "'%1' needs a class or enum among its parameters", NULL, decl->name, NULL, NULL);
            return;
        }
    }
    if ((strcmp(op, "++") == 0 || strcmp(op, "--") == 0) && n + (is_member ? 1u : 0u) == 2u &&
        fty->params[n - 1u]->kind != WASMCC_CX_INT && !cx_type_is_dependent(fty->params[n - 1u])) {
        cx_error_with(p, decl->param_spans[n - 1u], "the extra parameter of '%1' must be 'int'", NULL, decl->name, NULL, NULL);
    }
}

/* ---------- Template parameters ---------- */

/* Reports parameters of one list that repeat a name, and packs with a default. */
void cx_check_tparam_list(cx_parser *p, const cx_tparam *params, size_t count)
{
    size_t i, k;
    for (i = 0u; i < count; ++i) {
        for (k = 0u; k < i && params[i].name != NULL; ++k) {
            if (params[k].name == NULL || strcmp(params[k].name, params[i].name) != 0) continue;
            cx_error_with(p, params[i].span, "'%1' is already a template parameter", NULL, params[i].name, NULL, NULL);
            break;
        }
        if (params[i].is_pack && params[i].has_default) {
            cx_error_always(p, params[i].span, "a pack of template parameters cannot have a default", "remove it");
        }
    }
}

/* Reports parameters that a class, alias or variable template cannot have in this order. */
void cx_check_tparam_order(cx_parser *p, const cx_tparam *params, size_t count)
{
    size_t i;
    int has_default = 0;
    for (i = 0u; i < count; ++i) {
        if (params[i].is_pack) {
            if (i + 1u < count) cx_error_always(p, params[i].span, "a pack of template parameters must come last", NULL);
            return;
        }
        if (has_default && !params[i].has_default) {
            cx_error_always(p, params[i].span, "this template parameter needs a default, because one before it has one", NULL);
            return;
        }
        has_default = params[i].has_default;
    }
}

/* Says whether t is a keyword that can only be followed by a name when that name is declared. */
static int is_type_word(const wasmcc_tok *t)
{
    static const wasmcc_cpp_kw_id words[] = {
        WASMCC_CPPKW_INT, WASMCC_CPPKW_CHAR, WASMCC_CPPKW_BOOL, WASMCC_CPPKW_DOUBLE, WASMCC_CPPKW_FLOAT,
        WASMCC_CPPKW_LONG, WASMCC_CPPKW_SHORT, WASMCC_CPPKW_UNSIGNED, WASMCC_CPPKW_SIGNED, WASMCC_CPPKW_VOID,
        WASMCC_CPPKW_AUTO, WASMCC_CPPKW_WCHAR_T, WASMCC_CPPKW_CHAR16_T, WASMCC_CPPKW_CHAR32_T
    };
    size_t i;
    for (i = 0u; i < sizeof(words) / sizeof(words[0]); ++i) if (is_kw(t, words[i])) return 1;
    return 0;
}

/* Says whether the name at k is declared there, as far as the tokens around it can tell. */
static int is_declared_at(const cx_parser *p, size_t k)
{
    const wasmcc_tok *prev = &p->toks[k - 1u];
    size_t b = k - 1u;
    if (cx_punct_at(p, k + 1u, WASMCC_CPPPUNCT_COLONCOLON)) return 0;
    if (prev->kind == WASMCC_TOK_IDENT) return strcmp(prev->text, "final") != 0 && strcmp(prev->text, "override") != 0;
    if (is_kw(prev, WASMCC_CPPKW_USING)) return cx_punct_at(p, k + 1u, WASMCC_CPPPUNCT_ASSIGN);
    if (cx_punct_at(p, b, WASMCC_CPPPUNCT_ELLIPSIS)) {
        return is_kw(&p->toks[b - 1u], WASMCC_CPPKW_CLASS) || is_kw(&p->toks[b - 1u], WASMCC_CPPKW_TYPENAME);
    }
    if (is_kw(prev, WASMCC_CPPKW_CLASS) || is_kw(prev, WASMCC_CPPKW_TYPENAME)) {
        if (cx_punct_at(p, k + 1u, WASMCC_CPPPUNCT_COMMA) || cx_punct_at(p, k + 1u, WASMCC_CPPPUNCT_GT) ||
            cx_punct_at(p, k + 1u, WASMCC_CPPPUNCT_ASSIGN)) {
            return 1;
        }
    }
    if (is_kw(prev, WASMCC_CPPKW_CLASS) || is_kw(prev, WASMCC_CPPKW_STRUCT) || is_kw(prev, WASMCC_CPPKW_UNION) ||
        is_kw(prev, WASMCC_CPPKW_ENUM)) {
        return cx_punct_at(p, k + 1u, WASMCC_CPPPUNCT_LBRACE) || cx_punct_at(p, k + 1u, WASMCC_CPPPUNCT_COLON);
    }
    while (cx_punct_at(p, b, WASMCC_CPPPUNCT_STAR) || cx_punct_at(p, b, WASMCC_CPPPUNCT_AMP) || cx_punct_at(p, b, WASMCC_CPPPUNCT_ANDAND)) --b;
    return is_type_word(&p->toks[b]);
}

/* Reads the names in the parameter list whose '<' is at pos without parsing it; returns the place of its '>'. */
static size_t read_tparam_names(cx_parser *p, size_t pos, cx_tparam **out, size_t *out_cnt)
{
    size_t end = pos, k;
    if (!cx_skip_tmpl_angle_pos(p, pos, &end)) return pos;
    *out = (cx_tparam *)wasmcc_arena_calloc(p->arena, end - pos, sizeof(cx_tparam));
    for (k = pos + 1u; k < end; ++k) {
        if (p->toks[k].kind == WASMCC_TOK_IDENT && is_declared_at(p, k)) (*out)[(*out_cnt)++].name = p->toks[k].text;
    }
    return end - 1u;
}

/* Reports declarations in the template that goes on at start that take the name of one of its parameters. */
void cx_check_tparam_names(cx_parser *p, const cx_tparam *params, size_t count, size_t start)
{
    size_t k, i, depth = 0u;
    if (count == 0u) return;
    if (cx_in_library(p, p->toks[start].span)) return; /* a library's */
    for (k = start; k < p->count; ++k) {
        if (cx_punct_at(p, k, WASMCC_CPPPUNCT_LBRACE) || cx_punct_at(p, k, WASMCC_CPPPUNCT_LPAREN)) depth++;
        if (cx_punct_at(p, k, WASMCC_CPPPUNCT_SEMI) && depth == 0u) return;
        if (cx_punct_at(p, k, WASMCC_CPPPUNCT_RBRACE) || cx_punct_at(p, k, WASMCC_CPPPUNCT_RPAREN)) {
            if (depth == 0u) return;
            if (--depth == 0u && cx_punct_at(p, k, WASMCC_CPPPUNCT_RBRACE) && !cx_punct_at(p, k + 1u, WASMCC_CPPPUNCT_COMMA) &&
                !cx_punct_at(p, k + 1u, WASMCC_CPPPUNCT_LBRACE) && !cx_punct_at(p, k + 1u, WASMCC_CPPPUNCT_SEMI)) {
                return;
            }
        }
        if (is_kw(&p->toks[k], WASMCC_CPPKW_TEMPLATE) && cx_punct_at(p, k + 1u, WASMCC_CPPPUNCT_LT)) {
            cx_tparam *inner = NULL;
            size_t inner_cnt = 0u;
            const size_t inner_end = read_tparam_names(p, k + 1u, &inner, &inner_cnt);
            cx_check_tparam_names(p, inner, inner_cnt, inner_end + 1u);
        }
        if (p->toks[k].kind != WASMCC_TOK_IDENT || !is_declared_at(p, k)) continue;
        for (i = 0u; i < count; ++i) {
            if (params[i].name == NULL || strcmp(params[i].name, p->toks[k].text) != 0) continue;
            cx_error_with(p, p->toks[k].span, "'%1' is already a template parameter", NULL, params[i].name, NULL, NULL);
            return;
        }
    }
}

/* Reports an operator template at name with a wrong number of parameters; lparen starts them. */
void cx_check_operator_template(cx_parser *p, const char *name, size_t name_at, size_t lparen, int is_member)
{
    size_t k = lparen + 1u, count = 1u, depth = 0u, after;
    if (!cx_punct_at(p, lparen, WASMCC_CPPPUNCT_LPAREN)) return;
    if (is_kw(&p->toks[k], WASMCC_CPPKW_VOID) && cx_punct_at(p, k + 1u, WASMCC_CPPPUNCT_RPAREN)) k++;
    if (cx_punct_at(p, k, WASMCC_CPPPUNCT_RPAREN)) count = 0u;
    for (; !cx_punct_at(p, k, WASMCC_CPPPUNCT_RPAREN) || depth > 0u; ++k) {
        if (k >= p->count || cx_punct_at(p, k, WASMCC_CPPPUNCT_ELLIPSIS)) return;
        if (p->toks[k].kind == WASMCC_TOK_IDENT && cx_punct_at(p, k + 1u, WASMCC_CPPPUNCT_LT) &&
            cx_skip_tmpl_angle_pos(p, k + 1u, &after)) {
            k = after - 1u;
        } else if (cx_punct_at(p, k, WASMCC_CPPPUNCT_LPAREN) || cx_punct_at(p, k, WASMCC_CPPPUNCT_LBRACE)) {
            depth++;
        } else if (cx_punct_at(p, k, WASMCC_CPPPUNCT_RPAREN) || cx_punct_at(p, k, WASMCC_CPPPUNCT_RBRACE)) {
            if (depth > 0u) depth--;
        } else if (depth == 0u && cx_punct_at(p, k, WASMCC_CPPPUNCT_COMMA)) {
            count++;
        }
    }
    (void)cx_check_operator_count(p, name, count, is_member, p->toks[name_at].span);
}

/* ---------- Templates declared again ---------- */

static size_t param_index(const cx_template_def *td, const char *name)
{
    size_t i = 0u;
    while (i < td->param_count && (td->params[i].name == NULL || strcmp(td->params[i].name, name) != 0)) i++;
    return i;
}

static int is_type_param_word(const wasmcc_tok *t)
{
    return is_kw(t, WASMCC_CPPKW_CLASS) || is_kw(t, WASMCC_CPPKW_TYPENAME);
}

/* Says whether tokens a to a_end of template x say the same as those from b to b_end of template y. */
static int same_tokens(
    const cx_parser *p, const cx_template_def *x, size_t a, size_t a_end, const cx_template_def *y, size_t b, size_t b_end)
{
    if (a_end - a != b_end - b) return 0;
    for (; a < a_end; ++a, ++b) {
        const wasmcc_tok *s = &p->toks[a], *t = &p->toks[b];
        if (is_type_param_word(s) && is_type_param_word(t)) continue;
        if (s->kind != t->kind || s->subkind != t->subkind) return 0;
        if (s->kind == WASMCC_TOK_PUNCT || s->kind == WASMCC_TOK_KEYWORD) continue;
        if (s->kind == WASMCC_TOK_IDENT) {
            const size_t i = param_index(x, s->text), k = param_index(y, t->text);
            if (i != k) return 0;
            if (i < x->param_count) continue;
        }
        if (s->text == NULL || t->text == NULL || strcmp(s->text, t->text) != 0) return 0;
    }
    return 1;
}

int cx_is_extern_template(const cx_parser *p, const cx_template_def *td)
{
    size_t k;
    for (k = td->decl_start; k < td->decl_end; ++k) if (is_kw(&p->toks[k], WASMCC_CPPKW_EXTERN)) return 1;
    return 0;
}

static int report_again(cx_parser *p, const cx_template_def *td, const char *msg)
{
    cx_error_with(p, td->name_span, msg, NULL, td->name, NULL, NULL);
    return 0;
}

/* Compares the parameters of class template td with those of its earlier declaration old; 0 after an error. */
static int check_same_params(cx_parser *p, const cx_template_def *old, const cx_template_def *td)
{
    size_t i;
    if (old->param_count != td->param_count) {
        cx_error_with(p, td->name_span, "'%1' is already declared with %2 template parameters, not %3", NULL, td->name,
                      cx_number_text(p, (uint32_t)old->param_count), cx_number_text(p, (uint32_t)td->param_count));
        return 0;
    }
    for (i = 0u; i < td->param_count; ++i) {
        const cx_tparam *a = &old->params[i], *b = &td->params[i];
        if (a->kind != b->kind || a->is_pack != b->is_pack ||
            (a->kind == CXTP_NONTYPE && !a->ty_dependent && !b->ty_dependent && !a->is_auto && !b->is_auto &&
             !wasmcc_cx_type_equal_unqual(a->nontype_ty, b->nontype_ty))) {
            cx_error_with(p, b->span, "this parameter of '%1' was another kind in the earlier declaration", NULL, td->name, NULL, NULL);
            return 0;
        }
        if (a->has_default && b->has_default) {
            cx_error_always(p, b->span, "this template parameter already has a default", "remove this one");
            return 0;
        }
    }
    return 1;
}

/* Reports a template that an earlier declaration in scope s does not allow; 0 when it must not be added. */
int cx_check_template_again(cx_parser *p, const cx_scope *s, const cx_template_def *td)
{
    size_t i;
    if (td->name == NULL || td->has_body == -1) return 1;
    for (i = 0u; i < s->sym_count; ++i) {
        const wasmcc_cx_sym *o = s->syms[i];
        if (o->name == NULL || strcmp(o->name, td->name) != 0 || cx_type_is_dependent(o->type)) continue;
        if (td->kind == CXTMPL_FUNC && (o->kind == WASMCC_CXSYM_FUNC || o->kind == WASMCC_CXSYM_TYPEDEF)) continue;
        return report_again(p, td, "'%1' is already declared here");
    }
    for (i = s->template_count; i > 0u; --i) {
        const cx_template_def *old = s->templates[i - 1u];
        if (old->name == NULL || strcmp(old->name, td->name) != 0) continue;
        if (cx_tmpl_canon((cx_template_def *)old) == cx_tmpl_canon((cx_template_def *)td) || old->has_body == -1) return 1;
        if (old->kind != td->kind) return report_again(p, td, "'%1' is already declared here");
        if (td->kind == CXTMPL_CLASS) {
            if (!check_same_params(p, old, td)) return 0;
            return old->has_body && td->has_body ? report_again(p, td, "'%1' is already defined") : 1;
        }
        if (td->kind == CXTMPL_ALIAS) {
            if (same_tokens(p, old, old->spec_start, old->spec_end, td, td->spec_start, td->spec_end)) return 0;
            return report_again(p, td, "'%1' is already declared here");
        }
        if (td->kind == CXTMPL_VAR) {
            return cx_is_extern_template(p, old) || cx_is_extern_template(p, td) ? 1 : report_again(p, td, "'%1' is already defined");
        }
        for (; td->has_body && old != NULL; old = old->next_overload) {
            if (old->has_body && old->param_count == td->param_count &&
                same_tokens(p, old, old->head_start, old->body_at, td, td->head_start, td->body_at)) {
                return report_again(p, td, "'%1' is already defined with these parameters");
            }
        }
        return 1;
    }
    return 1;
}

/* ---------- Unused variables ---------- */

/* Says whether making and destroying a variable of type ty runs none of the program's code. */
static int runs_no_code(const wasmcc_cx_type *ty)
{
    while (ty != NULL && (wasmcc_cx_type_is_ref(ty) || ty->kind == WASMCC_CX_ARRAY)) {
        ty = ty->kind == WASMCC_CX_ARRAY ? ty->elem : ty->pointee;
    }
    if (ty == NULL || ty->cls == NULL) return ty != NULL;
    return !ty->cls->has_user_ctor && cx_is_trivially_destructible_ty(ty) && cx_default_is_trivial(ty);
}

static int says_unused(const wasmcc_tok *t)
{
    return t->kind == WASMCC_TOK_IDENT &&
           (strcmp(t->text, "maybe_unused") == 0 || strcmp(t->text, "unused") == 0 || strcmp(t->text, "__unused__") == 0);
}

/* Says whether "[[" and the name of an attribute stand at k. */
static int at_attribute(const cx_parser *p, size_t k)
{
    static const char *const known[] = { "maybe_unused", "nodiscard", "deprecated", "noreturn", "fallthrough", "carries_dependency" };
    size_t i;
    if (!cx_punct_at(p, k, WASMCC_CPPPUNCT_LBRACKET) || !cx_punct_at(p, k + 1u, WASMCC_CPPPUNCT_LBRACKET) ||
        k + 2u >= p->count || p->toks[k + 2u].kind != WASMCC_TOK_IDENT) return 0;
    for (i = 0u; i < sizeof(known) / sizeof(known[0]); ++i) if (strcmp(p->toks[k + 2u].text, known[i]) == 0) return 1;
    return cx_punct_at(p, k + 3u, WASMCC_CPPPUNCT_COLONCOLON) &&
           (strcmp(p->toks[k + 2u].text, "gnu") == 0 || strcmp(p->toks[k + 2u].text, "clang") == 0);
}

/* Leaves out the attributes that follow a declared name, as in "int x [[maybe_unused]]". */
void cx_settle_name_attributes(cx_parser *p)
{
    size_t i, kept = 0u;
    for (i = 0u; i < p->count; ++i) {
        while (kept > 0u && p->toks[kept - 1u].kind == WASMCC_TOK_IDENT && at_attribute(p, i)) {
            size_t k = i;
            int depth = 0;
            do {
                if (cx_punct_at(p, k, WASMCC_CPPPUNCT_LBRACKET)) depth++;
                else if (cx_punct_at(p, k, WASMCC_CPPPUNCT_RBRACKET)) depth--;
                else if (says_unused(&p->toks[k])) {
                    cx_unused_mark *mark = (cx_unused_mark *)wasmcc_arena_alloc(p->arena, sizeof(*mark));
                    mark->span = p->toks[kept - 1u].span;
                    mark->next = p->unused_marks;
                    p->unused_marks = mark;
                }
                ++k;
            } while (depth > 0 && k < p->count && p->toks[k].kind != WASMCC_TOK_EOF);
            i = k;
        }
        if (i < p->count) p->toks[kept++] = p->toks[i];
    }
    p->count = kept;
    p->total = kept;
}

/* Keeps sym, a variable just declared, when its name does not stand anywhere in the rest of its block. */
void cx_note_unused(cx_parser *p, wasmcc_cx_sym *sym)
{
    size_t at = p->pos, k;
    int depth = 0, is_in_decl = 1;
    const cx_unused_mark *mark;
    if (sym == NULL || sym->name == NULL || sym->type == NULL || sym->type->kind == WASMCC_CX_FUNC || sym->is_extern ||
        p->soft_mode != CXSOFT_NONE || p->is_quiet ||
        p->in_unevaluated > 0 || cx_in_library(p, sym->span) || !runs_no_code(sym->type)) {
        return;
    }
    while (at > 0u && (p->toks[at].span.file_id != sym->span.file_id || p->toks[at].span.offset != sym->span.offset ||
                       p->toks[at].kind != WASMCC_TOK_IDENT || strcmp(p->toks[at].text, sym->name) != 0)) {
        at--;
    }
    if (at == 0u) return;
    for (mark = p->unused_marks; mark != NULL; mark = mark->next) {
        if (mark->span.file_id == sym->span.file_id && mark->span.offset == sym->span.offset) return;
    }
    for (k = at; k-- > 0u && !cx_punct_at(p, k, WASMCC_CPPPUNCT_SEMI) && !cx_punct_at(p, k, WASMCC_CPPPUNCT_LBRACE) &&
                 !cx_punct_at(p, k, WASMCC_CPPPUNCT_RBRACE);) {
        if (says_unused(&p->toks[k])) return;
    }
    for (k = at + 1u; k < p->count && depth >= 0; ++k) {
        const wasmcc_tok *t = &p->toks[k];
        if (cx_punct_at(p, k, WASMCC_CPPPUNCT_LBRACE)) depth++;
        else if (cx_punct_at(p, k, WASMCC_CPPPUNCT_RBRACE)) depth--;
        else if (cx_punct_at(p, k, WASMCC_CPPPUNCT_SEMI) && depth == 0) is_in_decl = 0;
        else if (is_in_decl && says_unused(t)) return;
        else if (t->kind == WASMCC_TOK_IDENT && strcmp(t->text, sym->name) == 0 &&
                 !cx_punct_at(p, k - 1u, WASMCC_CPPPUNCT_DOT) && !cx_punct_at(p, k - 1u, WASMCC_CPPPUNCT_ARROW)) return;
    }
    if (p->unused_var_count == p->unused_var_cap) {
        const size_t cap = p->unused_var_cap * 2u + 8u;
        wasmcc_cx_sym **grown = (wasmcc_cx_sym **)wasmcc_arena_alloc(p->arena, cap * sizeof(*grown));
        if (p->unused_var_count > 0u) memcpy(grown, p->unused_vars, p->unused_var_count * sizeof(*grown));
        p->unused_vars = grown;
        p->unused_var_cap = cap;
    }
    p->unused_vars[p->unused_var_count++] = sym;
}

/* Warns about the variables that nothing uses, unless the program has errors that may be the reason. */
void cx_warn_unused(cx_parser *p)
{
    size_t i;
    if (p->diags == NULL || wasmcc_diag_error_count(p->diags) > 0u) return;
    p->is_quiet = 0;
    for (i = 0u; i < p->unused_var_count; ++i) {
        const wasmcc_cx_sym *sym = p->unused_vars[i];
        const char *msg = cx_fill_in(p, "variable '%1' is not used", sym->name, NULL, NULL);
        cx_warn(p, sym->span, msg, "remove it, or write '[[maybe_unused]]' in front", NULL, NULL);
    }
}
