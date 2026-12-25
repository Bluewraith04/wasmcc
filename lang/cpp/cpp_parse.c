#include "cpp_parse.h"
#include "cpp_lex_tables.h"
#include "cpp_mangle.h"

#include <string.h>

typedef struct cx_tag_entry {
    const char *name;
    wasmicc_cx_type *type;
} cx_tag_entry;

typedef struct cx_namespace cx_namespace;
typedef struct cx_template_def cx_template_def;

typedef enum cx_tparam_kind {
    CXTP_TYPE = 0,
    CXTP_NONTYPE = 1,
    CXTP_TMPL = 2
} cx_tparam_kind;

typedef struct cx_tparam {
    cx_tparam_kind kind;
    const char *name;
    const wasmicc_cx_type *nontype_ty;
    size_t def_start;
    size_t def_end;
    int has_default;
    int is_pack;
    size_t tmpl_param_count;
} cx_tparam;

typedef struct cx_tmpl_spec {
    cx_tparam *params;
    size_t param_count;
    size_t pat_start;
    size_t pat_end;
    size_t decl_start;
    size_t decl_end;
    int is_explicit_full;
} cx_tmpl_spec;

typedef struct cx_tmpl_oom {
    cx_tparam *params;
    size_t param_count;
    size_t pat_start;
    size_t pat_end;
    int is_static_var;
    size_t decl_start;
    size_t decl_end;
    wasmicc_span span;
} cx_tmpl_oom;

typedef struct cx_tmpl_inst {
    wasmicc_cx_targ_desc *args;
    size_t arg_count;
    wasmicc_cx_type *cls_type;
    wasmicc_cx_sym *func_sym;
} cx_tmpl_inst;

typedef enum cx_tmpl_kind {
    CXTMPL_CLASS = 0,
    CXTMPL_FUNC = 1,
    CXTMPL_ALIAS = 2,
    CXTMPL_VAR = 3
} cx_tmpl_kind;

typedef struct cx_scope cx_scope;

struct cx_template_def {
    cx_tmpl_kind kind;
    const char *name;
    cx_tparam *params;
    size_t param_count;
    int is_struct;
    int is_union;
    const char *ns_parts[16];
    size_t ns_count;
    cx_namespace *def_ns;
    cx_scope *def_scope;
    const wasmicc_cx_type *enclosing_class;
    size_t spec_start;
    size_t spec_end;
    size_t decl_start;
    size_t decl_end;
    int has_body;
    wasmicc_span span;
    cx_tmpl_spec *specs;
    size_t spec_count;
    size_t spec_cap;
    cx_tmpl_oom *ooms;
    size_t oom_count;
    size_t oom_cap;
    cx_tmpl_inst *insts;
    size_t inst_count;
    size_t inst_cap;
    cx_template_def *next_overload;
    int is_generic_lambda;
    int lambda_is_const;
};

typedef struct cx_inst_frame {
    const char *desc;
    wasmicc_span span;
} cx_inst_frame;

typedef struct cx_ns_alias {
    const char *name;
    cx_namespace *target;
} cx_ns_alias;

typedef enum cx_scope_kind {
    CXSCOPE_BLOCK = 0,
    CXSCOPE_LOOP,
    CXSCOPE_SWITCH,
    CXSCOPE_FUNC
} cx_scope_kind;

typedef struct cx_dtor_var {
    wasmicc_cx_sym *sym;
    const wasmicc_cx_type *ty;
} cx_dtor_var;

typedef struct cx_temp_item {
    wasmicc_cx_sym *sym;
    wasmicc_cx_sym *active_sym;
    const wasmicc_cx_type *ty;
} cx_temp_item;

typedef struct cx_tpack_binding {
    const char *name;
    const wasmicc_cx_targ_desc *elems;
    size_t count;
} cx_tpack_binding;

typedef struct cx_ppack_binding {
    const char *name;
    wasmicc_cx_sym **syms;
    size_t count;
} cx_ppack_binding;

typedef struct cx_scope {
    cx_scope_kind kind;
    const wasmicc_cx_type *class_scope;
    wasmicc_cx_sym **syms;
    size_t sym_count;
    size_t sym_cap;
    cx_tag_entry *tags;
    size_t tag_count;
    size_t tag_cap;
    cx_template_def **templates;
    size_t template_count;
    size_t template_cap;
    cx_namespace **using_ns;
    size_t using_ns_count;
    size_t using_ns_cap;
    cx_ns_alias *aliases;
    size_t alias_count;
    size_t alias_cap;
    cx_dtor_var *dtor_vars;
    size_t dtor_count;
    size_t dtor_cap;
    const char **labels;
    size_t label_count;
    size_t label_cap;
    cx_tpack_binding *tpacks;
    size_t tpack_count;
    size_t tpack_cap;
    cx_ppack_binding *ppacks;
    size_t ppack_count;
    size_t ppack_cap;
    struct cx_scope *parent;
} cx_scope;

struct cx_namespace {
    const char *name;
    cx_namespace *parent;
    int is_inline;
    int is_anon;
    cx_scope *scope;
    cx_namespace **children;
    size_t child_count;
    size_t child_cap;
};

typedef struct cx_parser {
    wasmicc_arena *arena;
    wasmicc_diag_list *diags;
    const wasmicc_tok *toks;
    size_t count;
    size_t pos;
    cx_scope *scope;
    cx_scope *global_scope;
    cx_namespace *global_ns;
    cx_namespace *cur_ns;
    int in_extern_c;
    const wasmicc_cx_type *cur_ret_type;
    const wasmicc_cx_type *cur_class;
    wasmicc_cx_sym *cur_this_sym;
    const char *cur_func_name;
    wasmicc_cx_tu *cur_tu;
    size_t *cur_tu_cap;
    wasmicc_cx_stmt **init_stmts;
    size_t init_stmt_count;
    size_t init_stmt_cap;
    wasmicc_cx_sym *sym_znwm;
    wasmicc_cx_sym *sym_znam;
    wasmicc_cx_sym *sym_zdl;
    wasmicc_cx_sym *sym_zda;
    wasmicc_cx_sym *sym_atexit;
    cx_temp_item *full_temps;
    size_t full_temp_count;
    size_t full_temp_cap;
    uint32_t temp_counter;
    int pending_gt;
    wasmicc_span pending_gt_span;
    int in_tmpl_args;
    int in_unevaluated;
    int deduce_ret_auto;
    const wasmicc_cx_type *deduced_ret_type;
    const wasmicc_cx_type **auto_param_types;
    size_t auto_param_count;
    size_t auto_param_cursor;
    cx_inst_frame inst_stack[32];
    size_t inst_depth;
    int sfinae_depth;
    int sfinae_failed;
    int pack_elem_cursor;
    int panic;
    int error_count;
} cx_parser;

/* ---------- Token & Diagnostic Helpers ---------- */

static const wasmicc_tok *peek_n(const cx_parser *p, size_t off)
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

static const wasmicc_tok *peek(const cx_parser *p) { return peek_n(p, 0u); }

static const wasmicc_tok *advance(cx_parser *p)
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
    t = peek(p);
    if (p->pos + 1u < p->count) p->pos++;
    return t;
}

static int at_eof(const cx_parser *p) { return !p->pending_gt && peek(p)->kind == WASMICC_TOK_EOF; }

static int at_kw(const cx_parser *p, wasmicc_cpp_kw_id kw)
{
    const wasmicc_tok *t;
    if (p->pending_gt) return 0;
    t = peek(p);
    return t->kind == WASMICC_TOK_KEYWORD && t->subkind == (uint16_t)kw;
}

static int match_kw(cx_parser *p, wasmicc_cpp_kw_id kw)
{
    if (at_kw(p, kw)) {
        advance(p);
        return 1;
    }
    return 0;
}

static int at_punct(const cx_parser *p, wasmicc_cpp_punct_id pu)
{
    const wasmicc_tok *t;
    if (p->pending_gt) return pu == WASMICC_CPPPUNCT_GT;
    t = peek(p);
    return t->kind == WASMICC_TOK_PUNCT && t->subkind == (uint16_t)pu;
}

static int match_punct(cx_parser *p, wasmicc_cpp_punct_id pu)
{
    if (at_punct(p, pu)) {
        advance(p);
        return 1;
    }
    return 0;
}

static int at_tmpl_gt(const cx_parser *p)
{
    const wasmicc_tok *t;
    if (p->pending_gt) return 1;
    t = peek(p);
    return t->kind == WASMICC_TOK_PUNCT &&
           (t->subkind == (uint16_t)WASMICC_CPPPUNCT_GT ||
            t->subkind == (uint16_t)WASMICC_CPPPUNCT_RSHIFT);
}

static int match_tmpl_gt(cx_parser *p)
{
    const wasmicc_tok *t;
    if (p->pending_gt) {
        p->pending_gt = 0;
        return 1;
    }
    t = peek(p);
    if (t->kind == WASMICC_TOK_PUNCT && t->subkind == (uint16_t)WASMICC_CPPPUNCT_GT) {
        advance(p);
        return 1;
    }
    if (t->kind == WASMICC_TOK_PUNCT && t->subkind == (uint16_t)WASMICC_CPPPUNCT_RSHIFT) {
        wasmicc_span sp = t->span;
        advance(p);
        p->pending_gt = 1;
        p->pending_gt_span = sp;
        return 1;
    }
    return 0;
}

static void expect_tmpl_gt(cx_parser *p, const char *msg, const char *fix);

static int tok_is_ident_str(const wasmicc_tok *t, const char *s)
{
    size_t n = strlen(s);
    return t->kind == WASMICC_TOK_IDENT && t->text_len == (uint32_t)n && memcmp(t->text, s, n) == 0;
}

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

static void error_at(cx_parser *p, wasmicc_span sp, const char *msg, const char *fix)
{
    if (p->panic) return;
    if (p->error_count >= 32) return;
    p->error_count++;
    p->panic = 1;
    if (p->diags != NULL) {
        wasmicc_diag_add(p->diags, WASMICC_DIAG_ERROR, sp, msg, fix);
        emit_inst_notes(p);
    }
}

static void error_always(cx_parser *p, wasmicc_span sp, const char *msg, const char *fix)
{
    if (p->error_count >= 32) return;
    p->error_count++;
    if (p->diags != NULL) {
        wasmicc_diag_add(p->diags, WASMICC_DIAG_ERROR, sp, msg, fix);
        emit_inst_notes(p);
    }
}

static void expect_punct(cx_parser *p, wasmicc_cpp_punct_id pu, const char *msg, const char *fix)
{
    if (match_punct(p, pu)) return;
    error_at(p, peek(p)->span, msg, fix);
}

static void expect_tmpl_gt(cx_parser *p, const char *msg, const char *fix)
{
    if (match_tmpl_gt(p)) return;
    error_at(p, peek(p)->span, msg, fix);
}

static void sync_stmt(cx_parser *p)
{
    p->panic = 0;
    while (!at_eof(p)) {
        if (at_punct(p, WASMICC_CPPPUNCT_SEMI)) {
            advance(p);
            return;
        }
        if (at_punct(p, WASMICC_CPPPUNCT_RBRACE)) {
            return;
        }
        advance(p);
    }
}

/* ---------- Scope & Symbol Table ---------- */

static void push_scope_kind(cx_parser *p, cx_scope_kind kind)
{
    cx_scope *s = (cx_scope *)wasmicc_arena_calloc(p->arena, 1u, sizeof(cx_scope));
    if (s != NULL) {
        s->kind = kind;
        s->parent = p->scope;
        p->scope = s;
    }
}

static void push_scope(cx_parser *p)
{
    push_scope_kind(p, CXSCOPE_BLOCK);
}

static void pop_scope(cx_parser *p)
{
    if (p->scope != NULL && p->scope->parent != NULL) {
        p->scope = p->scope->parent;
    }
}

static wasmicc_cx_sym *lookup_sym_in(const cx_scope *s, const char *name)
{
    size_t i;
    if (s == NULL || name == NULL) return NULL;
    for (i = s->sym_count; i > 0u; --i) {
        if (s->syms[i - 1u]->name != NULL && strcmp(s->syms[i - 1u]->name, name) == 0) {
            return s->syms[i - 1u];
        }
    }
    return NULL;
}

static wasmicc_cx_sym *lookup_sym_in_scope_rec(const cx_scope *s, const char *name, int depth)
{
    size_t i;
    wasmicc_cx_sym *found;
    if (s == NULL || name == NULL || depth > 16) return NULL;
    found = lookup_sym_in(s, name);
    if (found != NULL) return found;
    for (i = 0u; i < s->using_ns_count; ++i) {
        if (s->using_ns[i] != NULL && s->using_ns[i]->scope != NULL) {
            found = lookup_sym_in_scope_rec(s->using_ns[i]->scope, name, depth + 1);
            if (found != NULL) return found;
        }
    }
    return NULL;
}

static void scope_bind_tpack(
    cx_parser *p, cx_scope *s, const char *name, const wasmicc_cx_targ_desc *elems, size_t count)
{
    size_t i;
    if (s == NULL || name == NULL) return;
    for (i = 0u; i < s->tpack_count; ++i) {
        if (strcmp(s->tpacks[i].name, name) == 0) {
            s->tpacks[i].elems = elems;
            s->tpacks[i].count = count;
            return;
        }
    }
    if (s->tpack_count == s->tpack_cap) {
        size_t nc = s->tpack_cap == 0u ? 4u : s->tpack_cap * 2u;
        cx_tpack_binding *na = (cx_tpack_binding *)wasmicc_arena_alloc(p->arena, nc * sizeof(cx_tpack_binding));
        if (s->tpack_count > 0u) memcpy(na, s->tpacks, s->tpack_count * sizeof(cx_tpack_binding));
        s->tpacks = na; s->tpack_cap = nc;
    }
    s->tpacks[s->tpack_count].name = name;
    s->tpacks[s->tpack_count].elems = elems;
    s->tpacks[s->tpack_count].count = count;
    s->tpack_count++;
}

static void scope_bind_ppack(
    cx_parser *p, cx_scope *s, const char *name, wasmicc_cx_sym **syms, size_t count)
{
    size_t i;
    if (s == NULL || name == NULL) return;
    for (i = 0u; i < s->ppack_count; ++i) {
        if (strcmp(s->ppacks[i].name, name) == 0) {
            s->ppacks[i].syms = syms;
            s->ppacks[i].count = count;
            return;
        }
    }
    if (s->ppack_count == s->ppack_cap) {
        size_t nc = s->ppack_cap == 0u ? 4u : s->ppack_cap * 2u;
        cx_ppack_binding *na = (cx_ppack_binding *)wasmicc_arena_alloc(p->arena, nc * sizeof(cx_ppack_binding));
        if (s->ppack_count > 0u) memcpy(na, s->ppacks, s->ppack_count * sizeof(cx_ppack_binding));
        s->ppacks = na; s->ppack_cap = nc;
    }
    s->ppacks[s->ppack_count].name = name;
    s->ppacks[s->ppack_count].syms = syms;
    s->ppacks[s->ppack_count].count = count;
    s->ppack_count++;
}

static const cx_tpack_binding *lookup_tpack(const cx_parser *p, const char *name)
{
    const cx_scope *s;
    size_t i;
    if (p == NULL || name == NULL) return NULL;
    for (s = p->scope; s != NULL; s = s->parent) {
        for (i = 0u; i < s->tpack_count; ++i) {
            if (strcmp(s->tpacks[i].name, name) == 0) return &s->tpacks[i];
        }
    }
    return NULL;
}

static const cx_ppack_binding *lookup_ppack(const cx_parser *p, const char *name)
{
    const cx_scope *s;
    size_t i;
    if (p == NULL || name == NULL) return NULL;
    for (s = p->scope; s != NULL; s = s->parent) {
        for (i = 0u; i < s->ppack_count; ++i) {
            if (strcmp(s->ppacks[i].name, name) == 0) return &s->ppacks[i];
        }
    }
    return NULL;
}

static int find_pack_len(const cx_parser *p, const char *name, size_t *out_len)
{
    const cx_ppack_binding *pp = lookup_ppack(p, name);
    const cx_tpack_binding *tp;
    if (pp != NULL) { *out_len = pp->count; return 1; }
    tp = lookup_tpack(p, name);
    if (tp != NULL) { *out_len = tp->count; return 1; }
    return 0;
}

static int find_pack_len_in_range(const cx_parser *p, size_t start, size_t end, size_t *out_len)
{
    size_t k;
    for (k = start; k < end && k < p->count; ++k) {
        if (p->toks[k].kind == WASMICC_TOK_IDENT) {
            if (find_pack_len(p, p->toks[k].text, out_len)) return 1;
        }
    }
    return 0;
}

static wasmicc_cx_sym *lookup_sym(const cx_parser *p, const char *name)
{
    const cx_scope *s;
    if (p->pack_elem_cursor >= 0 && name != NULL) {
        const cx_ppack_binding *pp = lookup_ppack(p, name);
        const cx_tpack_binding *tp;
        if (pp != NULL && (size_t)p->pack_elem_cursor < pp->count) {
            return pp->syms[p->pack_elem_cursor];
        }
        tp = lookup_tpack(p, name);
        if (tp != NULL && (size_t)p->pack_elem_cursor < tp->count) {
            const wasmicc_cx_targ_desc *el = &tp->elems[p->pack_elem_cursor];
            wasmicc_cx_sym *tmp = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
            if (tmp != NULL) {
                tmp->name = name;
                if (el->kind == 0) {
                    tmp->kind = WASMICC_CXSYM_TYPEDEF;
                    tmp->type = el->type != NULL ? el->type : wasmicc_cx_type_prim(WASMICC_CX_INT);
                } else {
                    tmp->kind = WASMICC_CXSYM_ENUM_CONST;
                    tmp->type = el->val_ty != NULL ? el->val_ty : wasmicc_cx_type_prim(WASMICC_CX_INT);
                    tmp->has_const_int = 1;
                    tmp->const_int_val = el->val;
                    tmp->enum_val = el->val;
                    tmp->is_constexpr = 1;
                }
                return tmp;
            }
        }
    }
    for (s = p->scope; s != NULL; s = s->parent) {
        wasmicc_cx_sym *found = lookup_sym_in_scope_rec(s, name, 0);
        if (found != NULL) return found;
    }
    return NULL;
}

static void scope_add_using_ns(cx_parser *p, cx_scope *s, cx_namespace *ns)
{
    size_t i;
    if (s == NULL || ns == NULL) return;
    for (i = 0u; i < s->using_ns_count; ++i) {
        if (s->using_ns[i] == ns) return;
    }
    if (s->using_ns_count == s->using_ns_cap) {
        size_t nc = s->using_ns_cap == 0u ? 4u : s->using_ns_cap * 2u;
        cx_namespace **na = (cx_namespace **)wasmicc_arena_alloc(p->arena, nc * sizeof(cx_namespace *));
        if (na == NULL) return;
        if (s->using_ns_count > 0u) memcpy(na, s->using_ns, s->using_ns_count * sizeof(cx_namespace *));
        s->using_ns = na; s->using_ns_cap = nc;
    }
    s->using_ns[s->using_ns_count++] = ns;
}

static void scope_add_alias(cx_parser *p, cx_scope *s, const char *name, cx_namespace *target)
{
    size_t i;
    if (s == NULL || name == NULL || target == NULL) return;
    for (i = 0u; i < s->alias_count; ++i) {
        if (strcmp(s->aliases[i].name, name) == 0) { s->aliases[i].target = target; return; }
    }
    if (s->alias_count == s->alias_cap) {
        size_t nc = s->alias_cap == 0u ? 4u : s->alias_cap * 2u;
        cx_ns_alias *na = (cx_ns_alias *)wasmicc_arena_alloc(p->arena, nc * sizeof(cx_ns_alias));
        if (na == NULL) return;
        if (s->alias_count > 0u) memcpy(na, s->aliases, s->alias_count * sizeof(cx_ns_alias));
        s->aliases = na; s->alias_cap = nc;
    }
    s->aliases[s->alias_count].name = name;
    s->aliases[s->alias_count].target = target;
    s->alias_count++;
}

static cx_namespace *find_child_ns(const cx_namespace *ns, const char *name, int check_inline, int depth)
{
    size_t i;
    if (ns == NULL || name == NULL || depth > 16) return NULL;
    for (i = 0u; i < ns->child_count; ++i) {
        if (ns->children[i]->name != NULL && strcmp(ns->children[i]->name, name) == 0) {
            return ns->children[i];
        }
    }
    if (ns->scope != NULL) {
        for (i = 0u; i < ns->scope->alias_count; ++i) {
            if (strcmp(ns->scope->aliases[i].name, name) == 0) {
                return ns->scope->aliases[i].target;
            }
        }
    }
    if (check_inline) {
        for (i = 0u; i < ns->child_count; ++i) {
            if (ns->children[i]->is_inline) {
                cx_namespace *sub = find_child_ns(ns->children[i], name, 1, depth + 1);
                if (sub != NULL) return sub;
            }
        }
    }
    return NULL;
}

static cx_namespace *lookup_ns_unqual(const cx_parser *p, const char *name)
{
    const cx_scope *s;
    const cx_namespace *ns;
    size_t i;
    for (s = p->scope; s != NULL; s = s->parent) {
        for (i = 0u; i < s->alias_count; ++i) {
            if (strcmp(s->aliases[i].name, name) == 0) return s->aliases[i].target;
        }
    }
    for (ns = p->cur_ns; ns != NULL; ns = ns->parent) {
        cx_namespace *found = find_child_ns(ns, name, 1, 0);
        if (found != NULL) return found;
    }
    return NULL;
}

static cx_namespace *get_or_create_ns(cx_parser *p, cx_namespace *parent, const char *name, int is_inline, int is_anon)
{
    cx_namespace *ns;
    cx_scope *sc;
    if (!is_anon && name != NULL) {
        size_t i;
        for (i = 0u; i < parent->child_count; ++i) {
            if (!parent->children[i]->is_anon && parent->children[i]->name != NULL &&
                strcmp(parent->children[i]->name, name) == 0) {
                if (is_inline) {
                    parent->children[i]->is_inline = 1;
                    scope_add_using_ns(p, parent->scope, parent->children[i]);
                }
                return parent->children[i];
            }
        }
    }
    ns = (cx_namespace *)wasmicc_arena_calloc(p->arena, 1u, sizeof(cx_namespace));
    sc = (cx_scope *)wasmicc_arena_calloc(p->arena, 1u, sizeof(cx_scope));
    sc->parent = parent->scope;
    ns->name = name;
    ns->parent = parent;
    ns->is_inline = is_inline;
    ns->is_anon = is_anon;
    ns->scope = sc;
    if (parent->child_count == parent->child_cap) {
        size_t nc = parent->child_cap == 0u ? 8u : parent->child_cap * 2u;
        cx_namespace **na = (cx_namespace **)wasmicc_arena_alloc(p->arena, nc * sizeof(cx_namespace *));
        if (parent->child_count > 0u) memcpy(na, parent->children, parent->child_count * sizeof(cx_namespace *));
        parent->children = na; parent->child_cap = nc;
    }
    parent->children[parent->child_count++] = ns;
    if (is_inline || is_anon) {
        scope_add_using_ns(p, parent->scope, ns);
    }
    return ns;
}

static int ns_has_anon_ancestor(const cx_namespace *ns)
{
    while (ns != NULL) {
        if (ns->is_anon) return 1;
        ns = ns->parent;
    }
    return 0;
}

static void collect_ns_parts(const cx_namespace *ns, const char **parts, size_t *out_cnt)
{
    const cx_namespace *chain[16];
    size_t n = 0u, i;
    *out_cnt = 0u;
    while (ns != NULL && ns->parent != NULL && n < 16u) {
        if (ns->is_anon || ns->name != NULL) chain[n++] = ns;
        ns = ns->parent;
    }
    for (i = n; i > 0u; --i) {
        parts[(*out_cnt)++] = chain[i - 1u]->is_anon ? "_GLOBAL__N_1" : chain[i - 1u]->name;
    }
}

static int resolve_qualified_at(
    const cx_parser *p, size_t start_pos, size_t *out_end_pos,
    wasmicc_cx_sym **out_sym, const wasmicc_cx_type **out_enum_ty,
    int64_t *out_enum_val, int *out_is_enum_val)
{
    size_t pos = start_pos;
    cx_namespace *cur = NULL;
    const wasmicc_tok *t;
    *out_sym = NULL;
    *out_enum_ty = NULL;
    *out_enum_val = 0;
    *out_is_enum_val = 0;

    if (pos < p->count && p->toks[pos].kind == WASMICC_TOK_PUNCT &&
        p->toks[pos].subkind == WASMICC_CPPPUNCT_COLONCOLON) {
        cur = p->global_ns;
        pos++;
    }
    for (;;) {
        if (pos + 1u >= p->count || p->toks[pos].kind != WASMICC_TOK_IDENT ||
            p->toks[pos + 1u].kind != WASMICC_TOK_PUNCT ||
            p->toks[pos + 1u].subkind != WASMICC_CPPPUNCT_COLONCOLON) {
            break;
        }
        {
            const char *seg = p->toks[pos].text;
            cx_namespace *next_ns = cur == NULL ? lookup_ns_unqual(p, seg) : find_child_ns(cur, seg, 1, 0);
            if (next_ns != NULL) {
                cur = next_ns;
                pos += 2u;
                continue;
            }
            {
                wasmicc_cx_sym *es = cur == NULL ? lookup_sym(p, seg) : lookup_sym_in_scope_rec(cur->scope, seg, 0);
                if (es != NULL && es->kind == WASMICC_CXSYM_TYPEDEF && es->type != NULL &&
                    es->type->kind == WASMICC_CX_ENUM && pos + 2u < p->count &&
                    p->toks[pos + 2u].kind == WASMICC_TOK_IDENT) {
                    const char *ename = p->toks[pos + 2u].text;
                    size_t k;
                    for (k = 0u; k < es->type->enum_count; ++k) {
                        if (strcmp(es->type->enum_names[k], ename) == 0) {
                            *out_is_enum_val = 1;
                            *out_enum_ty = es->type;
                            *out_enum_val = es->type->enum_vals[k];
                            *out_end_pos = pos + 3u;
                            return 1;
                        }
                    }
                }
                if (es != NULL && es->kind == WASMICC_CXSYM_TYPEDEF && es->type != NULL &&
                    (es->type->kind == WASMICC_CX_STRUCT || es->type->kind == WASMICC_CX_UNION) &&
                    es->type->cls != NULL && pos + 2u < p->count &&
                    p->toks[pos + 2u].kind == WASMICC_TOK_IDENT) {
                    const char *mname = p->toks[pos + 2u].text;
                    const wasmicc_cx_class_info *ci = es->type->cls;
                    size_t k;
                    for (k = 0u; k < ci->member_count; ++k) {
                        const wasmicc_cx_member *m = &ci->members[k];
                        if (m->name != NULL && strcmp(m->name, mname) == 0 && m->sym != NULL &&
                            (m->kind == WASMICC_CXMEM_STATIC_VAR ||
                             (m->kind == WASMICC_CXMEM_METHOD && m->is_static) ||
                             m->kind == WASMICC_CXMEM_TYPEDEF)) {
                            *out_sym = m->sym;
                            *out_end_pos = pos + 3u;
                            return 1;
                        }
                    }
                }
            }
            return 0;
        }
    }
    if (cur == NULL) return 0;
    if (pos >= p->count) return 0;
    t = &p->toks[pos];
    if (t->kind != WASMICC_TOK_IDENT) return 0;
    *out_sym = lookup_sym_in_scope_rec(cur->scope, t->text, 0);
    *out_end_pos = pos + 1u;
    return *out_sym != NULL;
}

static wasmicc_cx_sym *insert_sym_in(
    cx_parser *p, cx_scope *s, const char *name, const wasmicc_cx_type *ty,
    wasmicc_cx_sym_kind kind, wasmicc_span sp)
{
    wasmicc_cx_sym *sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    if (sym == NULL || s == NULL) return NULL;
    sym->name = name;
    sym->mangled_name = name;
    sym->type = ty;
    sym->kind = kind;
    sym->span = sp;
    if (s->sym_count == s->sym_cap) {
        size_t nc = s->sym_cap == 0u ? 16u : s->sym_cap * 2u;
        wasmicc_cx_sym **ns = (wasmicc_cx_sym **)wasmicc_arena_alloc(
            p->arena, nc * sizeof(wasmicc_cx_sym *));
        if (ns == NULL) return NULL;
        if (s->sym_count > 0u) memcpy(ns, s->syms, s->sym_count * sizeof(wasmicc_cx_sym *));
        s->syms = ns;
        s->sym_cap = nc;
    }
    s->syms[s->sym_count++] = sym;
    return sym;
}

static wasmicc_cx_sym *insert_sym(
    cx_parser *p, const char *name, const wasmicc_cx_type *ty,
    wasmicc_cx_sym_kind kind, wasmicc_span sp)
{
    return insert_sym_in(p, p->scope, name, ty, kind, sp);
}

static void insert_existing_sym(cx_parser *p, cx_scope *s, wasmicc_cx_sym *sym)
{
    if (s == NULL || sym == NULL) return;
    if (s->sym_count == s->sym_cap) {
        size_t nc = s->sym_cap == 0u ? 16u : s->sym_cap * 2u;
        wasmicc_cx_sym **ns = (wasmicc_cx_sym **)wasmicc_arena_alloc(
            p->arena, nc * sizeof(wasmicc_cx_sym *));
        if (ns == NULL) return;
        if (s->sym_count > 0u) memcpy(ns, s->syms, s->sym_count * sizeof(wasmicc_cx_sym *));
        s->syms = ns;
        s->sym_cap = nc;
    }
    s->syms[s->sym_count++] = sym;
}

static wasmicc_cx_type *lookup_tag(const cx_parser *p, const char *name)
{
    const cx_scope *s;
    size_t i;
    if (name == NULL) return NULL;
    for (s = p->scope; s != NULL; s = s->parent) {
        for (i = s->tag_count; i > 0u; --i) {
            if (s->tags[i - 1u].name != NULL && strcmp(s->tags[i - 1u].name, name) == 0) {
                return s->tags[i - 1u].type;
            }
        }
    }
    return NULL;
}

static void insert_tag(cx_parser *p, const char *name, wasmicc_cx_type *ty, wasmicc_span sp)
{
    cx_scope *s = p->scope;
    if (s == NULL || name == NULL) return;
    if (s->tag_count == s->tag_cap) {
        size_t nc = s->tag_cap == 0u ? 8u : s->tag_cap * 2u;
        cx_tag_entry *nt = (cx_tag_entry *)wasmicc_arena_alloc(p->arena, nc * sizeof(cx_tag_entry));
        if (nt == NULL) return;
        if (s->tag_count > 0u) memcpy(nt, s->tags, s->tag_count * sizeof(cx_tag_entry));
        s->tags = nt;
        s->tag_cap = nc;
    }
    s->tags[s->tag_count].name = name;
    s->tags[s->tag_count].type = ty;
    s->tag_count++;
    /* In C++, struct/union/enum tags are directly usable as type names if not shadowed. */
    if (lookup_sym_in(s, name) == NULL) {
        insert_sym(p, name, ty, WASMICC_CXSYM_TYPEDEF, sp);
    }
}

static void insert_template_in(cx_parser *p, cx_scope *s, cx_template_def *td)
{
    size_t i;
    if (s == NULL || td == NULL || td->name == NULL) return;
    for (i = s->template_count; i > 0u; --i) {
        cx_template_def *cur = s->templates[i - 1u];
        if (cur->name != NULL && strcmp(cur->name, td->name) == 0) {
            if (td->kind == CXTMPL_FUNC && cur->kind == CXTMPL_FUNC) {
                td->next_overload = cur;
                s->templates[i - 1u] = td;
                return;
            }
            if (td->kind == CXTMPL_CLASS && cur->kind == CXTMPL_CLASS && !cur->has_body && td->has_body) {
                cur->params = td->params;
                cur->param_count = td->param_count;
                cur->is_struct = td->is_struct;
                cur->is_union = td->is_union;
                cur->spec_start = td->spec_start;
                cur->spec_end = td->spec_end;
                cur->decl_start = td->decl_start;
                cur->decl_end = td->decl_end;
                cur->has_body = 1;
                return;
            }
        }
    }
    if (s->template_count == s->template_cap) {
        size_t nc = s->template_cap == 0u ? 8u : s->template_cap * 2u;
        cx_template_def **nt = (cx_template_def **)wasmicc_arena_alloc(
            p->arena, nc * sizeof(cx_template_def *));
        if (nt == NULL) return;
        if (s->template_count > 0u) {
            memcpy(nt, s->templates, s->template_count * sizeof(cx_template_def *));
        }
        s->templates = nt;
        s->template_cap = nc;
    }
    s->templates[s->template_count++] = td;
}

static void insert_template(cx_parser *p, cx_template_def *td)
{
    insert_template_in(p, p->scope, td);
}

static cx_template_def *lookup_template_in(const cx_scope *s, const char *name)
{
    size_t i;
    if (s == NULL || name == NULL) return NULL;
    for (i = s->template_count; i > 0u; --i) {
        if (s->templates[i - 1u]->name != NULL && strcmp(s->templates[i - 1u]->name, name) == 0) {
            return s->templates[i - 1u];
        }
    }
    return NULL;
}

static cx_template_def *lookup_template_in_scope_rec(const cx_scope *s, const char *name, int depth)
{
    size_t i;
    cx_template_def *found;
    if (s == NULL || name == NULL || depth > 16) return NULL;
    found = lookup_template_in(s, name);
    if (found != NULL) return found;
    for (i = 0u; i < s->using_ns_count; ++i) {
        if (s->using_ns[i] != NULL && s->using_ns[i]->scope != NULL) {
            found = lookup_template_in_scope_rec(s->using_ns[i]->scope, name, depth + 1);
            if (found != NULL) return found;
        }
    }
    return NULL;
}

static cx_template_def *lookup_template(const cx_parser *p, const char *name)
{
    const cx_scope *s;
    for (s = p->scope; s != NULL; s = s->parent) {
        cx_template_def *found = lookup_template_in_scope_rec(s, name, 0);
        if (found != NULL) return found;
    }
    return NULL;
}

static cx_template_def *find_class_member_template(const wasmicc_cx_type *rec, const char *name)
{
    const wasmicc_cx_type *cur = rec;
    int guard = 0;
    while (cur != NULL && cur->cls != NULL && guard++ < 16) {
        size_t i;
        if (cur->unqual_self != NULL) cur = cur->unqual_self;
        for (i = 0u; i < cur->cls->member_count; ++i) {
            const wasmicc_cx_member *m = &cur->cls->members[i];
            if (m->kind == WASMICC_CXMEM_TEMPLATE && m->name != NULL &&
                strcmp(m->name, name) == 0 && m->tmpl_def != NULL) {
                return (cx_template_def *)m->tmpl_def;
            }
        }
        cur = cur->cls->base_class;
    }
    return NULL;
}

static int skip_tmpl_angle_pos(const cx_parser *p, size_t start_lt, size_t *out_after)
{
    size_t pos = start_lt;
    int adepth = 0;
    int pdepth = 0;
    if (pos >= p->count || p->toks[pos].kind != WASMICC_TOK_PUNCT ||
        p->toks[pos].subkind != WASMICC_CPPPUNCT_LT) {
        return 0;
    }
    while (pos < p->count && p->toks[pos].kind != WASMICC_TOK_EOF) {
        const wasmicc_tok *t = &p->toks[pos];
        if (t->kind == WASMICC_TOK_PUNCT) {
            if (t->subkind == WASMICC_CPPPUNCT_LPAREN ||
                t->subkind == WASMICC_CPPPUNCT_LBRACKET ||
                t->subkind == WASMICC_CPPPUNCT_LBRACE) {
                pdepth++;
            } else if (t->subkind == WASMICC_CPPPUNCT_RPAREN ||
                       t->subkind == WASMICC_CPPPUNCT_RBRACKET ||
                       t->subkind == WASMICC_CPPPUNCT_RBRACE) {
                if (pdepth > 0) pdepth--;
            } else if (pdepth == 0) {
                if (t->subkind == WASMICC_CPPPUNCT_LT) {
                    adepth++;
                } else if (t->subkind == WASMICC_CPPPUNCT_GT) {
                    adepth--;
                    if (adepth <= 0) {
                        *out_after = pos + 1u;
                        return 1;
                    }
                } else if (t->subkind == WASMICC_CPPPUNCT_RSHIFT) {
                    adepth -= 2;
                    if (adepth <= 0) {
                        *out_after = pos + 1u;
                        return 1;
                    }
                }
            }
        }
        pos++;
    }
    return 0;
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

static const char *find_similar_sym(const cx_parser *p, const char *name)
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

/* ---------- AST Allocation ---------- */

static wasmicc_cx_expr *alloc_expr(cx_parser *p, wasmicc_cx_expr_kind kind, wasmicc_span sp)
{
    wasmicc_cx_expr *e = (wasmicc_cx_expr *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_expr));
    if (e != NULL) {
        e->kind = kind;
        e->span = sp;
        e->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
    }
    return e;
}

static wasmicc_cx_stmt *alloc_stmt(cx_parser *p, wasmicc_cx_stmt_kind kind, wasmicc_span sp)
{
    wasmicc_cx_stmt *s = (wasmicc_cx_stmt *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_stmt));
    if (s != NULL) {
        s->kind = kind;
        s->span = sp;
    }
    return s;
}

static void skip_balanced_parens(cx_parser *p)
{
    int depth = 1;
    advance(p); /* '(' */
    while (!at_eof(p) && depth > 0) {
        if (at_punct(p, WASMICC_CPPPUNCT_LPAREN)) depth++;
        else if (at_punct(p, WASMICC_CPPPUNCT_RPAREN)) depth--;
        advance(p);
    }
}

static void skip_attributes(cx_parser *p)
{
    for (;;) {
        if (tok_is_ident_str(peek(p), "__attribute__") || tok_is_ident_str(peek(p), "__attribute")) {
            advance(p);
            if (at_punct(p, WASMICC_CPPPUNCT_LPAREN)) skip_balanced_parens(p);
        } else if (!p->pending_gt &&
                   peek(p)->kind == WASMICC_TOK_PUNCT && peek(p)->subkind == WASMICC_CPPPUNCT_LBRACKET &&
                   peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT && peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LBRACKET) {
            int bdepth = 0;
            advance(p); /* '[' */
            advance(p); /* '[' */
            bdepth = 2;
            while (!at_eof(p) && bdepth > 0) {
                if (at_punct(p, WASMICC_CPPPUNCT_LBRACKET)) bdepth++;
                else if (at_punct(p, WASMICC_CPPPUNCT_RBRACKET)) bdepth--;
                advance(p);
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
    wasmicc_cx_expr *e = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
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
    wasmicc_cx_expr *e = alloc_expr(p, WASMICC_CXEXPR_FLOAT_LIT, t->span);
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
    wasmicc_cx_expr *e = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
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
    const wasmicc_tok *first = peek(p);
    wasmicc_cx_expr *e = alloc_expr(p, WASMICC_CXEXPR_STR_LIT, first->span);
    size_t cap = 64u, total = 0u;
    char *buf = (char *)wasmicc_arena_alloc(p->arena, cap);
    const wasmicc_cx_type *c_char;

    while (peek(p)->kind == WASMICC_TOK_STR_LIT) {
        const wasmicc_tok *st = advance(p);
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

/* ---------- Constant Evaluator ---------- */

typedef struct cx_ce_obj {
    int64_t fields[16];
    size_t field_count;
    const wasmicc_c_type *c_type;
} cx_ce_obj;

typedef struct cx_ce_val {
    int kind; /* 0 = scalar int64, 1 = struct obj, 2 = ptr to struct obj */
    int64_t iv;
    int obj_idx;
} cx_ce_val;

typedef struct cx_ce_slot {
    const wasmicc_cx_sym *sym;
    cx_ce_val val;
} cx_ce_slot;

typedef struct cx_ce_ctx {
    cx_ce_obj objs[32];
    size_t obj_count;
    cx_ce_slot slots[128];
    size_t slot_count;
    int depth;
    int steps;
    int flow; /* 0 = normal, 1 = return, 2 = break, 3 = continue */
    cx_ce_val ret_val;
} cx_ce_ctx;

static int ce_field_index(const wasmicc_c_type *ct, const wasmicc_c_field *fld, const char *fname)
{
    size_t k;
    if (ct == NULL) return -1;
    for (k = 0u; k < ct->field_count && k < 16u; ++k) {
        if (fld != NULL && &ct->fields[k] == fld) return (int)k;
        if (fname != NULL && ct->fields[k].name != NULL && strcmp(ct->fields[k].name, fname) == 0) {
            return (int)k;
        }
    }
    return -1;
}

static cx_ce_slot *ce_find_slot(cx_ce_ctx *ctx, size_t fb, const wasmicc_cx_sym *sym)
{
    size_t i;
    if (sym == NULL) return NULL;
    for (i = ctx->slot_count; i > fb; --i) {
        if (ctx->slots[i - 1u].sym == sym) return &ctx->slots[i - 1u];
    }
    return NULL;
}

static int ce_bind_slot(cx_ce_ctx *ctx, const wasmicc_cx_sym *sym, cx_ce_val val)
{
    if (ctx->slot_count >= 128u) return 0;
    ctx->slots[ctx->slot_count].sym = sym;
    ctx->slots[ctx->slot_count].val = val;
    ctx->slot_count++;
    return 1;
}

static int ce_eval_expr(cx_ce_ctx *ctx, size_t fb, const wasmicc_cx_expr *e, cx_ce_val *out);
static int ce_eval_stmt(cx_ce_ctx *ctx, size_t fb, const wasmicc_cx_stmt *s);

static int64_t *ce_lvalue_int(cx_ce_ctx *ctx, size_t fb, const wasmicc_cx_expr *e)
{
    if (e == NULL) return NULL;
    if (e->kind == WASMICC_CXEXPR_IDENT && e->as.ident.sym != NULL) {
        cx_ce_slot *sl = ce_find_slot(ctx, fb, e->as.ident.sym);
        if (sl != NULL && sl->val.kind == 0) return &sl->val.iv;
        return NULL;
    }
    if (e->kind == WASMICC_CXEXPR_MEMBER) {
        cx_ce_val bv;
        int fi;
        if (!ce_eval_expr(ctx, fb, e->as.member.base, &bv)) return NULL;
        if ((e->as.member.is_arrow && bv.kind != 2) || (!e->as.member.is_arrow && bv.kind != 1)) return NULL;
        if (bv.obj_idx < 0 || (size_t)bv.obj_idx >= ctx->obj_count) return NULL;
        fi = ce_field_index(ctx->objs[bv.obj_idx].c_type, e->as.member.field, e->as.member.field_name);
        if (fi < 0 || (size_t)fi >= 16u) return NULL;
        return &ctx->objs[bv.obj_idx].fields[fi];
    }
    return NULL;
}

static int ce_eval_expr(cx_ce_ctx *ctx, size_t fb, const wasmicc_cx_expr *e, cx_ce_val *out)
{
    cx_ce_val lv, rv;
    memset(out, 0, sizeof(*out));
    if (e == NULL || ++ctx->steps > 100000) return 0;
    switch (e->kind) {
    case WASMICC_CXEXPR_INT_LIT:
        out->kind = 0; out->iv = e->as.int_lit.val; return 1;
    case WASMICC_CXEXPR_IDENT: {
        const wasmicc_cx_sym *sym = e->as.ident.sym;
        cx_ce_slot *sl;
        if (sym == NULL) return 0;
        if (sym->kind == WASMICC_CXSYM_ENUM_CONST) { out->kind = 0; out->iv = sym->enum_val; return 1; }
        sl = ce_find_slot(ctx, fb, sym);
        if (sl != NULL) { *out = sl->val; return 1; }
        if (sym->has_const_int) { out->kind = 0; out->iv = sym->const_int_val; return 1; }
        if (sym->has_const_struct && ctx->obj_count < 32u) {
            size_t oi = ctx->obj_count++, k;
            cx_ce_obj *ob = &ctx->objs[oi];
            memset(ob, 0, sizeof(*ob));
            ob->c_type = (sym->type != NULL) ? sym->type->c_type : NULL;
            ob->field_count = sym->const_struct_field_count < 16u ? sym->const_struct_field_count : 16u;
            for (k = 0u; k < ob->field_count; ++k) ob->fields[k] = sym->const_struct_fields[k];
            out->kind = 1; out->obj_idx = (int)oi;
            return 1;
        }
        return 0;
    }
    case WASMICC_CXEXPR_SIZEOF_TYPE:
        out->kind = 0;
        out->iv = (e->as.sizeof_op.target_type != NULL && e->as.sizeof_op.target_type->c_type != NULL)
            ? (int64_t)e->as.sizeof_op.target_type->c_type->size : 0;
        return 1;
    case WASMICC_CXEXPR_SIZEOF_EXPR:
        out->kind = 0;
        out->iv = (e->as.sizeof_op.expr != NULL && e->as.sizeof_op.expr->type != NULL &&
                   e->as.sizeof_op.expr->type->c_type != NULL)
            ? (int64_t)e->as.sizeof_op.expr->type->c_type->size : 0;
        return 1;
    case WASMICC_CXEXPR_CAST:
        return ce_eval_expr(ctx, fb, e->as.cast.expr, out);
    case WASMICC_CXEXPR_UNARY:
        if (e->as.unary.op == WASMICC_CUNOP_ADDR) {
            const wasmicc_cx_expr *opnd = e->as.unary.operand;
            if (opnd != NULL && opnd->kind == WASMICC_CXEXPR_IDENT && opnd->as.ident.sym != NULL) {
                cx_ce_slot *sl = ce_find_slot(ctx, fb, opnd->as.ident.sym);
                if (sl != NULL && sl->val.kind == 1) {
                    out->kind = 2; out->obj_idx = sl->val.obj_idx; return 1;
                }
            }
            if (!ce_eval_expr(ctx, fb, opnd, &lv)) return 0;
            if (lv.kind == 1) { out->kind = 2; out->obj_idx = lv.obj_idx; return 1; }
            return 0;
        }
        if (e->as.unary.op == WASMICC_CUNOP_DEREF) {
            if (!ce_eval_expr(ctx, fb, e->as.unary.operand, &lv)) return 0;
            if (lv.kind == 2) { out->kind = 1; out->obj_idx = lv.obj_idx; return 1; }
            return 0;
        }
        if (e->as.unary.op == WASMICC_CUNOP_PRE_INC || e->as.unary.op == WASMICC_CUNOP_PRE_DEC ||
            e->as.unary.op == WASMICC_CUNOP_POST_INC || e->as.unary.op == WASMICC_CUNOP_POST_DEC) {
            int64_t *lp = ce_lvalue_int(ctx, fb, e->as.unary.operand);
            int64_t oldv;
            if (lp == NULL) return 0;
            oldv = *lp;
            if (e->as.unary.op == WASMICC_CUNOP_PRE_INC || e->as.unary.op == WASMICC_CUNOP_POST_INC) (*lp)++;
            else (*lp)--;
            out->kind = 0;
            out->iv = (e->as.unary.op == WASMICC_CUNOP_POST_INC || e->as.unary.op == WASMICC_CUNOP_POST_DEC)
                ? oldv : *lp;
            return 1;
        }
        if (!ce_eval_expr(ctx, fb, e->as.unary.operand, &lv) || lv.kind != 0) return 0;
        out->kind = 0;
        if (e->as.unary.op == WASMICC_CUNOP_POS) { out->iv = lv.iv; return 1; }
        if (e->as.unary.op == WASMICC_CUNOP_NEG) { out->iv = -lv.iv; return 1; }
        if (e->as.unary.op == WASMICC_CUNOP_NOT) { out->iv = !lv.iv; return 1; }
        if (e->as.unary.op == WASMICC_CUNOP_BITNOT) { out->iv = ~lv.iv; return 1; }
        return 0;
    case WASMICC_CXEXPR_TERNARY: {
        cx_ce_val cv;
        if (!ce_eval_expr(ctx, fb, e->as.ternary.cond, &cv) || cv.kind != 0) return 0;
        return ce_eval_expr(ctx, fb, cv.iv ? e->as.ternary.then_expr : e->as.ternary.else_expr, out);
    }
    case WASMICC_CXEXPR_BINARY:
        if (e->as.binary.op == WASMICC_CBIN_LOGAND) {
            if (!ce_eval_expr(ctx, fb, e->as.binary.lhs, &lv) || lv.kind != 0) return 0;
            if (!lv.iv) { out->kind = 0; out->iv = 0; return 1; }
            if (!ce_eval_expr(ctx, fb, e->as.binary.rhs, &rv) || rv.kind != 0) return 0;
            out->kind = 0; out->iv = (rv.iv != 0); return 1;
        }
        if (e->as.binary.op == WASMICC_CBIN_LOGOR) {
            if (!ce_eval_expr(ctx, fb, e->as.binary.lhs, &lv) || lv.kind != 0) return 0;
            if (lv.iv) { out->kind = 0; out->iv = 1; return 1; }
            if (!ce_eval_expr(ctx, fb, e->as.binary.rhs, &rv) || rv.kind != 0) return 0;
            out->kind = 0; out->iv = (rv.iv != 0); return 1;
        }
        if (e->as.binary.op == WASMICC_CBIN_COMMA) {
            if (!ce_eval_expr(ctx, fb, e->as.binary.lhs, &lv)) return 0;
            return ce_eval_expr(ctx, fb, e->as.binary.rhs, out);
        }
        if (e->as.binary.op == WASMICC_CBIN_ASSIGN ||
            e->as.binary.op == WASMICC_CBIN_ADD_ASSIGN || e->as.binary.op == WASMICC_CBIN_SUB_ASSIGN ||
            e->as.binary.op == WASMICC_CBIN_MUL_ASSIGN || e->as.binary.op == WASMICC_CBIN_DIV_ASSIGN ||
            e->as.binary.op == WASMICC_CBIN_MOD_ASSIGN || e->as.binary.op == WASMICC_CBIN_AND_ASSIGN ||
            e->as.binary.op == WASMICC_CBIN_OR_ASSIGN || e->as.binary.op == WASMICC_CBIN_XOR_ASSIGN ||
            e->as.binary.op == WASMICC_CBIN_SHL_ASSIGN || e->as.binary.op == WASMICC_CBIN_SHR_ASSIGN) {
            int64_t *lp = ce_lvalue_int(ctx, fb, e->as.binary.lhs);
            if (lp == NULL || !ce_eval_expr(ctx, fb, e->as.binary.rhs, &rv) || rv.kind != 0) return 0;
            switch (e->as.binary.op) {
            case WASMICC_CBIN_ASSIGN: *lp = rv.iv; break;
            case WASMICC_CBIN_ADD_ASSIGN: *lp += rv.iv; break;
            case WASMICC_CBIN_SUB_ASSIGN: *lp -= rv.iv; break;
            case WASMICC_CBIN_MUL_ASSIGN: *lp *= rv.iv; break;
            case WASMICC_CBIN_DIV_ASSIGN: if (rv.iv == 0) return 0; *lp /= rv.iv; break;
            case WASMICC_CBIN_MOD_ASSIGN: if (rv.iv == 0) return 0; *lp %= rv.iv; break;
            case WASMICC_CBIN_AND_ASSIGN: *lp &= rv.iv; break;
            case WASMICC_CBIN_OR_ASSIGN: *lp |= rv.iv; break;
            case WASMICC_CBIN_XOR_ASSIGN: *lp ^= rv.iv; break;
            case WASMICC_CBIN_SHL_ASSIGN: *lp = (rv.iv >= 0 && rv.iv < 64) ? (int64_t)((uint64_t)(*lp) << rv.iv) : 0; break;
            case WASMICC_CBIN_SHR_ASSIGN: *lp = (rv.iv >= 0 && rv.iv < 64) ? ((*lp) >> rv.iv) : 0; break;
            default: return 0;
            }
            out->kind = 0; out->iv = *lp; return 1;
        }
        if (!ce_eval_expr(ctx, fb, e->as.binary.lhs, &lv) || lv.kind != 0) return 0;
        if (!ce_eval_expr(ctx, fb, e->as.binary.rhs, &rv) || rv.kind != 0) return 0;
        out->kind = 0;
        switch (e->as.binary.op) {
        case WASMICC_CBIN_ADD: out->iv = lv.iv + rv.iv; return 1;
        case WASMICC_CBIN_SUB: out->iv = lv.iv - rv.iv; return 1;
        case WASMICC_CBIN_MUL: out->iv = lv.iv * rv.iv; return 1;
        case WASMICC_CBIN_DIV: if (rv.iv == 0) return 0; out->iv = lv.iv / rv.iv; return 1;
        case WASMICC_CBIN_MOD: if (rv.iv == 0) return 0; out->iv = lv.iv % rv.iv; return 1;
        case WASMICC_CBIN_SHL: out->iv = (rv.iv >= 0 && rv.iv < 64) ? (int64_t)((uint64_t)lv.iv << rv.iv) : 0; return 1;
        case WASMICC_CBIN_SHR: out->iv = (rv.iv >= 0 && rv.iv < 64) ? (lv.iv >> rv.iv) : 0; return 1;
        case WASMICC_CBIN_LT: out->iv = lv.iv < rv.iv; return 1;
        case WASMICC_CBIN_LE: out->iv = lv.iv <= rv.iv; return 1;
        case WASMICC_CBIN_GT: out->iv = lv.iv > rv.iv; return 1;
        case WASMICC_CBIN_GE: out->iv = lv.iv >= rv.iv; return 1;
        case WASMICC_CBIN_EQ: out->iv = lv.iv == rv.iv; return 1;
        case WASMICC_CBIN_NE: out->iv = lv.iv != rv.iv; return 1;
        case WASMICC_CBIN_BITAND: out->iv = lv.iv & rv.iv; return 1;
        case WASMICC_CBIN_BITXOR: out->iv = lv.iv ^ rv.iv; return 1;
        case WASMICC_CBIN_BITOR: out->iv = lv.iv | rv.iv; return 1;
        default: return 0;
        }
    case WASMICC_CXEXPR_MEMBER: {
        int fi;
        if (!ce_eval_expr(ctx, fb, e->as.member.base, &lv)) return 0;
        if ((e->as.member.is_arrow && lv.kind != 2) || (!e->as.member.is_arrow && lv.kind != 1)) return 0;
        if (lv.obj_idx < 0 || (size_t)lv.obj_idx >= ctx->obj_count) return 0;
        fi = ce_field_index(ctx->objs[lv.obj_idx].c_type, e->as.member.field, e->as.member.field_name);
        if (fi < 0 || (size_t)fi >= 16u) return 0;
        out->kind = 0; out->iv = ctx->objs[lv.obj_idx].fields[fi];
        return 1;
    }
    case WASMICC_CXEXPR_CALL: {
        const wasmicc_cx_expr *cal = e->as.call.callee;
        const wasmicc_cx_sym *fsym = (cal != NULL && cal->kind == WASMICC_CXEXPR_IDENT) ? cal->as.ident.sym : NULL;
        const wasmicc_cx_decl *fd = (fsym != NULL) ? fsym->constexpr_decl : NULL;
        cx_ce_val avals[16];
        size_t k, saved_sc, new_fb;
        int saved_flow, ok;
        cx_ce_val saved_ret;
        if (fd == NULL || fd->body == NULL || ctx->depth >= 64 || e->as.call.arg_count > 16u) return 0;
        for (k = 0u; k < e->as.call.arg_count; ++k) {
            if (!ce_eval_expr(ctx, fb, e->as.call.args[k], &avals[k])) return 0;
        }
        saved_sc = ctx->slot_count;
        saved_flow = ctx->flow;
        saved_ret = ctx->ret_val;
        new_fb = ctx->slot_count;
        for (k = 0u; k < fd->param_count && k < e->as.call.arg_count; ++k) {
            if (!ce_bind_slot(ctx, fd->params[k], avals[k])) {
                ctx->slot_count = saved_sc;
                return 0;
            }
        }
        ctx->depth++;
        ctx->flow = 0;
        memset(&ctx->ret_val, 0, sizeof(ctx->ret_val));
        ok = ce_eval_stmt(ctx, new_fb, fd->body);
        *out = ctx->ret_val;
        ctx->depth--;
        ctx->slot_count = saved_sc;
        ctx->flow = saved_flow;
        ctx->ret_val = saved_ret;
        return ok;
    }
    case WASMICC_CXEXPR_STMT_EXPR: {
        size_t k, saved_sc = ctx->slot_count;
        int ok = 1;
        for (k = 0u; k < e->as.stmt_expr.count && ok && ctx->flow == 0; ++k) {
            ok = ce_eval_stmt(ctx, fb, e->as.stmt_expr.stmts[k]);
        }
        if (ok && e->as.stmt_expr.value != NULL) {
            ok = ce_eval_expr(ctx, fb, e->as.stmt_expr.value, out);
        }
        ctx->slot_count = saved_sc;
        return ok;
    }
    default:
        return 0;
    }
}

static int ce_eval_stmt(cx_ce_ctx *ctx, size_t fb, const wasmicc_cx_stmt *s)
{
    cx_ce_val v;
    if (s == NULL || ctx->flow != 0) return 1;
    if (++ctx->steps > 100000) return 0;
    switch (s->kind) {
    case WASMICC_CXSTMT_EMPTY:
        return 1;
    case WASMICC_CXSTMT_EXPR:
        if (s->as.expr_stmt.expr != NULL) return ce_eval_expr(ctx, fb, s->as.expr_stmt.expr, &v);
        return 1;
    case WASMICC_CXSTMT_BLOCK: {
        size_t i, saved_sc = ctx->slot_count;
        for (i = 0u; i < s->as.block.count && ctx->flow == 0; ++i) {
            if (!ce_eval_stmt(ctx, fb, s->as.block.stmts[i])) {
                ctx->slot_count = saved_sc;
                return 0;
            }
        }
        ctx->slot_count = saved_sc;
        return 1;
    }
    case WASMICC_CXSTMT_VAR_DECL: {
        const wasmicc_cx_sym *sym = s->as.var_decl.sym;
        memset(&v, 0, sizeof(v));
        if (sym != NULL && sym->type != NULL &&
            (sym->type->kind == WASMICC_CX_STRUCT || sym->type->kind == WASMICC_CX_UNION)) {
            if (ctx->obj_count >= 32u) return 0;
            size_t oi = ctx->obj_count++;
            memset(&ctx->objs[oi], 0, sizeof(ctx->objs[oi]));
            ctx->objs[oi].c_type = sym->type->c_type;
            ctx->objs[oi].field_count = (sym->type->c_type != NULL && sym->type->c_type->field_count < 16u)
                ? sym->type->c_type->field_count : 16u;
            v.kind = 1; v.obj_idx = (int)oi;
            if (s->as.var_decl.init != NULL && s->as.var_decl.init->kind == WASMICC_CXEXPR_INIT_LIST) {
                size_t k;
                for (k = 0u; k < s->as.var_decl.init->as.init_list.item_count; ++k) {
                    const wasmicc_cx_init_item *it = &s->as.var_decl.init->as.init_list.items[k];
                    cx_ce_val iv;
                    int fi = ce_field_index(ctx->objs[oi].c_type, it->field, it->field != NULL ? it->field->name : NULL);
                    if (fi >= 0 && it->value != NULL && ce_eval_expr(ctx, fb, it->value, &iv) && iv.kind == 0) {
                        ctx->objs[oi].fields[fi] = iv.iv;
                    }
                }
            }
        } else if (s->as.var_decl.init != NULL) {
            if (!ce_eval_expr(ctx, fb, s->as.var_decl.init, &v)) return 0;
        }
        return ce_bind_slot(ctx, sym, v);
    }
    case WASMICC_CXSTMT_IF: {
        size_t saved_sc = ctx->slot_count;
        int ok = 1;
        if (s->as.if_stmt.cond_decl != NULL) ok = ce_eval_stmt(ctx, fb, s->as.if_stmt.cond_decl);
        if (ok && ce_eval_expr(ctx, fb, s->as.if_stmt.cond, &v) && v.kind == 0) {
            if (v.iv) ok = ce_eval_stmt(ctx, fb, s->as.if_stmt.then_branch);
            else if (s->as.if_stmt.else_branch != NULL) ok = ce_eval_stmt(ctx, fb, s->as.if_stmt.else_branch);
        } else {
            ok = 0;
        }
        ctx->slot_count = saved_sc;
        return ok;
    }
    case WASMICC_CXSTMT_WHILE:
        for (;;) {
            if (++ctx->steps > 100000) return 0;
            if (!ce_eval_expr(ctx, fb, s->as.while_stmt.cond, &v) || v.kind != 0) return 0;
            if (!v.iv) break;
            if (!ce_eval_stmt(ctx, fb, s->as.while_stmt.body)) return 0;
            if (ctx->flow == 2) { ctx->flow = 0; break; }
            if (ctx->flow == 3) { ctx->flow = 0; continue; }
            if (ctx->flow == 1) break;
        }
        return 1;
    case WASMICC_CXSTMT_DO_WHILE:
        for (;;) {
            if (++ctx->steps > 100000) return 0;
            if (!ce_eval_stmt(ctx, fb, s->as.while_stmt.body)) return 0;
            if (ctx->flow == 2) { ctx->flow = 0; break; }
            if (ctx->flow == 3) { ctx->flow = 0; }
            if (ctx->flow == 1) break;
            if (!ce_eval_expr(ctx, fb, s->as.while_stmt.cond, &v) || v.kind != 0) return 0;
            if (!v.iv) break;
        }
        return 1;
    case WASMICC_CXSTMT_FOR: {
        size_t saved_sc = ctx->slot_count;
        int ok = 1;
        if (s->as.for_stmt.init != NULL) ok = ce_eval_stmt(ctx, fb, s->as.for_stmt.init);
        while (ok) {
            if (++ctx->steps > 100000) { ok = 0; break; }
            if (s->as.for_stmt.cond != NULL) {
                if (!ce_eval_expr(ctx, fb, s->as.for_stmt.cond, &v) || v.kind != 0) { ok = 0; break; }
                if (!v.iv) break;
            }
            if (!ce_eval_stmt(ctx, fb, s->as.for_stmt.body)) { ok = 0; break; }
            if (ctx->flow == 2) { ctx->flow = 0; break; }
            if (ctx->flow == 3) { ctx->flow = 0; }
            if (ctx->flow == 1) break;
            if (s->as.for_stmt.step != NULL) {
                if (!ce_eval_expr(ctx, fb, s->as.for_stmt.step, &v)) { ok = 0; break; }
            }
        }
        ctx->slot_count = saved_sc;
        return ok;
    }
    case WASMICC_CXSTMT_RETURN:
        if (s->as.ret_stmt.expr != NULL) {
            if (!ce_eval_expr(ctx, fb, s->as.ret_stmt.expr, &ctx->ret_val)) return 0;
        }
        ctx->flow = 1;
        return 1;
    case WASMICC_CXSTMT_BREAK:
        ctx->flow = 2;
        return 1;
    case WASMICC_CXSTMT_CONTINUE:
        ctx->flow = 3;
        return 1;
    default:
        return 0;
    }
}

static void ce_eval_const_struct(
    wasmicc_arena *arena, wasmicc_cx_sym *sym, const wasmicc_cx_type *ty,
    const wasmicc_cx_stmt *ctor_stmt, const wasmicc_cx_expr *init_expr)
{
    cx_ce_ctx ctx;
    cx_ce_val sv;
    size_t fc, k;
    int ok = 0;
    if (sym == NULL || ty == NULL || ty->c_type == NULL) return;
    fc = ty->c_type->field_count;
    if (fc == 0u || fc > 16u) return;
    memset(&ctx, 0, sizeof(ctx));
    ctx.obj_count = 1u;
    ctx.objs[0].c_type = ty->c_type;
    ctx.objs[0].field_count = fc;
    sv.kind = 1; sv.iv = 0; sv.obj_idx = 0;
    (void)ce_bind_slot(&ctx, sym, sv);
    if (ctor_stmt != NULL) {
        ok = ce_eval_stmt(&ctx, 0u, ctor_stmt);
    } else if (init_expr != NULL && init_expr->kind == WASMICC_CXEXPR_INIT_LIST) {
        ok = 1;
        for (k = 0u; k < init_expr->as.init_list.item_count; ++k) {
            const wasmicc_cx_init_item *it = &init_expr->as.init_list.items[k];
            cx_ce_val iv;
            int fi = ce_field_index(ty->c_type, it->field, it->field != NULL ? it->field->name : NULL);
            if (fi >= 0 && it->value != NULL) {
                if (!ce_eval_expr(&ctx, 0u, it->value, &iv) || iv.kind != 0) { ok = 0; break; }
                ctx.objs[0].fields[fi] = iv.iv;
            }
        }
    }
    if (ok) {
        int64_t *vals = (int64_t *)wasmicc_arena_alloc(arena, fc * sizeof(int64_t));
        for (k = 0u; k < fc; ++k) vals[k] = ctx.objs[0].fields[k];
        sym->const_struct_fields = vals;
        sym->const_struct_field_count = fc;
        sym->has_const_struct = 1;
    }
}

static int cx_eval_int(const wasmicc_cx_expr *e, int64_t *out)
{
    int64_t l, r;
    if (e == NULL) return 0;
    switch (e->kind) {
    case WASMICC_CXEXPR_INT_LIT:
        *out = e->as.int_lit.val;
        return 1;
    case WASMICC_CXEXPR_IDENT:
        if (e->as.ident.sym != NULL && e->as.ident.sym->kind == WASMICC_CXSYM_ENUM_CONST) {
            *out = e->as.ident.sym->enum_val;
            return 1;
        }
        if (e->as.ident.sym != NULL && e->as.ident.sym->has_const_int) {
            *out = e->as.ident.sym->const_int_val;
            return 1;
        }
        return 0;
    case WASMICC_CXEXPR_SIZEOF_TYPE:
        *out = (e->as.sizeof_op.target_type != NULL && e->as.sizeof_op.target_type->c_type != NULL)
            ? (int64_t)e->as.sizeof_op.target_type->c_type->size : 0;
        return 1;
    case WASMICC_CXEXPR_SIZEOF_EXPR:
        *out = (e->as.sizeof_op.expr != NULL && e->as.sizeof_op.expr->type != NULL &&
                e->as.sizeof_op.expr->type->c_type != NULL)
            ? (int64_t)e->as.sizeof_op.expr->type->c_type->size : 0;
        return 1;
    case WASMICC_CXEXPR_UNARY:
        if (!cx_eval_int(e->as.unary.operand, &l)) return 0;
        if (e->as.unary.op == WASMICC_CUNOP_POS) { *out = l; return 1; }
        if (e->as.unary.op == WASMICC_CUNOP_NEG) { *out = -l; return 1; }
        if (e->as.unary.op == WASMICC_CUNOP_NOT) { *out = !l; return 1; }
        if (e->as.unary.op == WASMICC_CUNOP_BITNOT) { *out = ~l; return 1; }
        return 0;
    case WASMICC_CXEXPR_CAST:
        return cx_eval_int(e->as.cast.expr, out);
    case WASMICC_CXEXPR_TERNARY: {
        int64_t c = 0;
        if (!cx_eval_int(e->as.ternary.cond, &c)) return 0;
        return cx_eval_int(c ? e->as.ternary.then_expr : e->as.ternary.else_expr, out);
    }
    case WASMICC_CXEXPR_BINARY:
        if (!cx_eval_int(e->as.binary.lhs, &l) || !cx_eval_int(e->as.binary.rhs, &r)) return 0;
        switch (e->as.binary.op) {
        case WASMICC_CBIN_ADD: *out = l + r; return 1;
        case WASMICC_CBIN_SUB: *out = l - r; return 1;
        case WASMICC_CBIN_MUL: *out = l * r; return 1;
        case WASMICC_CBIN_DIV: if (r == 0) return 0; *out = l / r; return 1;
        case WASMICC_CBIN_MOD: if (r == 0) return 0; *out = l % r; return 1;
        case WASMICC_CBIN_SHL: *out = (r >= 0 && r < 64) ? (int64_t)((uint64_t)l << r) : 0; return 1;
        case WASMICC_CBIN_SHR: *out = (r >= 0 && r < 64) ? (l >> r) : 0; return 1;
        case WASMICC_CBIN_LT:  *out = l < r; return 1;
        case WASMICC_CBIN_LE:  *out = l <= r; return 1;
        case WASMICC_CBIN_GT:  *out = l > r; return 1;
        case WASMICC_CBIN_GE:  *out = l >= r; return 1;
        case WASMICC_CBIN_EQ:  *out = l == r; return 1;
        case WASMICC_CBIN_NE:  *out = l != r; return 1;
        case WASMICC_CBIN_BITAND: *out = l & r; return 1;
        case WASMICC_CBIN_BITXOR: *out = l ^ r; return 1;
        case WASMICC_CBIN_BITOR:  *out = l | r; return 1;
        case WASMICC_CBIN_LOGAND: *out = (l && r); return 1;
        case WASMICC_CBIN_LOGOR:  *out = (l || r); return 1;
        default: return 0;
        }
    case WASMICC_CXEXPR_CALL:
    case WASMICC_CXEXPR_MEMBER:
    case WASMICC_CXEXPR_STMT_EXPR: {
        cx_ce_ctx ctx;
        cx_ce_val v;
        memset(&ctx, 0, sizeof(ctx));
        if (ce_eval_expr(&ctx, 0u, e, &v) && v.kind == 0) {
            *out = v.iv;
            return 1;
        }
        return 0;
    }
    default:
        return 0;
    }
}

/* ---------- Forward Declarations ---------- */

static wasmicc_cx_sym *instantiate_var_template(
    cx_parser *p, cx_template_def *td, const wasmicc_cx_targ_desc *args, size_t acnt, wasmicc_span sp);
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
static int cx_is_convertible_ty(cx_parser *p, const wasmicc_cx_type *from, const wasmicc_cx_type *to);
static wasmicc_cx_type *parse_and_instantiate_tmpl_type(
    cx_parser *p, cx_template_def *td, wasmicc_span sp);
static void parse_top_decl(cx_parser *p, wasmicc_cx_tu *tu, size_t *tu_cap);
static wasmicc_cx_member *find_member_in_hierarchy(
    const wasmicc_cx_type *rec, const char *name, int kind_filter,
    const wasmicc_cx_type **out_owner, wasmicc_cx_access *out_comb_acc);
static const wasmicc_cx_type *parse_typename(cx_parser *p);
static wasmicc_cx_expr *materialize_braced_arg(
    cx_parser *p, const wasmicc_cx_expr *b, const wasmicc_cx_type *target_ty);
static wasmicc_cx_expr *parse_expr(cx_parser *p);
static wasmicc_cx_expr *parse_assign(cx_parser *p);
static wasmicc_cx_expr *parse_cond(cx_parser *p);
static wasmicc_cx_stmt *parse_stmt(cx_parser *p);
static wasmicc_cx_stmt *parse_block(cx_parser *p);
static void parse_decl_into(cx_parser *p, wasmicc_cx_stmt ***stmts, size_t *cnt, size_t *cap);

static int is_type_start_at(const cx_parser *p, size_t off)
{
    const wasmicc_tok *t = peek_n(p, off);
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
            if (resolve_qualified_at(p, p->pos + off, &qend, &qsym, &qet, &qev, &qiev)) {
                return qsym != NULL && qsym->kind == WASMICC_CXSYM_TYPEDEF;
            }
        }
        if (t->kind == WASMICC_TOK_IDENT) {
            wasmicc_cx_sym *sym = lookup_sym(p, t->text);
            if (sym != NULL && sym->kind == WASMICC_CXSYM_TYPEDEF) return 1;
            if (lookup_tpack(p, t->text) != NULL) return 1;
            {
                cx_template_def *td = lookup_template(p, t->text);
                size_t after_gt = 0u;
                if (td != NULL && (td->kind == CXTMPL_CLASS || td->kind == CXTMPL_ALIAS) &&
                    skip_tmpl_angle_pos(p, p->pos + off + 1u, &after_gt)) {
                    if (after_gt < p->count && p->toks[after_gt].kind == WASMICC_TOK_PUNCT &&
                        p->toks[after_gt].subkind == WASMICC_CPPPUNCT_COLONCOLON) {
                        cx_parser *mp = (cx_parser *)p;
                        size_t saved_pos = mp->pos;
                        int saved_pg = mp->pending_gt;
                        wasmicc_cx_type *ity;
                        mp->pos = p->pos + off + 1u;
                        mp->pending_gt = 0;
                        ity = parse_and_instantiate_tmpl_type(mp, td, t->span);
                        mp->pos = saved_pos;
                        mp->pending_gt = saved_pg;
                        if (ity != NULL && ity->cls != NULL && after_gt + 1u < p->count &&
                            p->toks[after_gt + 1u].kind == WASMICC_TOK_IDENT) {
                            const char *mn = p->toks[after_gt + 1u].text;
                            const wasmicc_cx_type *owner = NULL;
                            const wasmicc_cx_member *cm = find_member_in_hierarchy(ity, mn, -1, &owner, NULL);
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
                    peek_n(p, off + 1u)->kind == WASMICC_TOK_IDENT) {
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
                cx_namespace *nx = cur == NULL ? lookup_ns_unqual(p, p->toks[qpos].text)
                                               : find_child_ns(cur, p->toks[qpos].text, 1, 0);
                if (nx == NULL) break;
                cur = nx;
                qpos += 2u;
            }
            if (cur != NULL && qpos + 1u < p->count && p->toks[qpos].kind == WASMICC_TOK_IDENT &&
                p->toks[qpos + 1u].kind == WASMICC_TOK_PUNCT &&
                p->toks[qpos + 1u].subkind == WASMICC_CPPPUNCT_LT) {
                cx_template_def *td = lookup_template_in_scope_rec(cur->scope, p->toks[qpos].text, 0);
                size_t after_gt = 0u;
                if (td != NULL && (td->kind == CXTMPL_CLASS || td->kind == CXTMPL_ALIAS) &&
                    skip_tmpl_angle_pos(p, qpos + 1u, &after_gt)) {
                    if (after_gt < p->count && p->toks[after_gt].kind == WASMICC_TOK_PUNCT &&
                        p->toks[after_gt].subkind == WASMICC_CPPPUNCT_LPAREN) {
                        return 0;
                    }
                    return 1;
                }
            }
            if (cur != NULL && qpos + 1u < p->count && p->toks[qpos].kind == WASMICC_TOK_IDENT &&
                p->toks[qpos + 1u].kind == WASMICC_TOK_IDENT) {
                cx_template_def *td = lookup_template_in_scope_rec(cur->scope, p->toks[qpos].text, 0);
                if (td != NULL && td->kind == CXTMPL_CLASS) return 1;
            }
        }
    }
    return 0;
}

static int is_type_start(const cx_parser *p) { return is_type_start_at(p, 0u); }

/* ---------- Type & Declarator Parsing ---------- */

static const char *parse_operator_name(cx_parser *p);

typedef struct cx_decl_specs {
    const wasmicc_cx_type *type;
    cx_template_def *ctad_td;
    int is_static;
    int is_extern;
    int is_inline;
    int is_typedef;
    int is_constexpr;
    int is_explicit;
    int is_virtual;
    int is_auto;
    int is_decltype_auto;
    int auto_const;
    int auto_vol;
    uint32_t explicit_align;
} cx_decl_specs;

typedef struct cx_declarator {
    const char *name;
    wasmicc_span span;
    const wasmicc_cx_type *type;
    const char **param_names;
    wasmicc_span *param_spans;
    wasmicc_cx_expr **default_args;
    size_t param_count;
    int has_trailing_ret;
    int pack_param_idx;
    const char *pack_param_name;
    const char *ppack_name;
    size_t ppack_start;
    size_t ppack_count;
} cx_declarator;

static wasmicc_cx_type *parse_and_instantiate_tmpl_type(
    cx_parser *p, cx_template_def *td, wasmicc_span sp);
static int parse_tmpl_arg_list(
    cx_parser *p, const cx_template_def *td,
    wasmicc_cx_targ_desc **out_args, size_t *out_cnt, wasmicc_span sp);
static wasmicc_cx_type *instantiate_class_template(
    cx_parser *p, cx_template_def *td, const wasmicc_cx_targ_desc *args, size_t acnt, wasmicc_span sp);
static wasmicc_cx_sym *instantiate_func_template(
    cx_parser *p, cx_template_def *td, const wasmicc_cx_targ_desc *args, size_t acnt,
    const wasmicc_cx_type *enclosing_cls, wasmicc_span sp);
static void parse_template_decl(cx_parser *p, wasmicc_cx_tu *tu, size_t *tu_cap);
static void parse_template_in_class(cx_parser *p, wasmicc_cx_type *rec, wasmicc_cx_access access);
static int resolve_qualified_mut(
    cx_parser *p, size_t start_pos, size_t *out_end_pos, int *out_end_gt,
    wasmicc_cx_sym **out_sym, const wasmicc_cx_type **out_enum_ty,
    int64_t *out_enum_val, int *out_is_enum_val);
static const wasmicc_cx_type *parse_record_spec_into(
    cx_parser *p, int is_union, int is_class, wasmicc_cx_type *pre_rec);
static void parse_decl_specs(cx_parser *p, cx_decl_specs *ds);
static const wasmicc_cx_type *parse_declarator(
    cx_parser *p, const wasmicc_cx_type *base, int allow_abstract, cx_declarator *out);
static const wasmicc_cx_type *parse_record_spec(cx_parser *p, int is_union, int is_class);
static void append_tu_decl(cx_parser *p, wasmicc_cx_tu *tu, wasmicc_cx_decl *d, size_t *cap);
static wasmicc_cx_expr *parse_unary(cx_parser *p);
static wasmicc_cx_expr *parse_cast(cx_parser *p);
static wasmicc_cx_expr *make_cast(
    cx_parser *p, const wasmicc_cx_type *ty, wasmicc_cx_expr *e, wasmicc_span sp);
static wasmicc_cx_expr *cx_decay(cx_parser *p, wasmicc_cx_expr *e);
static int is_lvalue_expr(const wasmicc_cx_expr *e);
static wasmicc_cx_expr *bind_ref_arg(
    cx_parser *p, const wasmicc_cx_type *ref_ty, wasmicc_cx_expr *rhs, wasmicc_span sp);
static void append_stmt(cx_parser *p, wasmicc_cx_stmt ***arr, size_t *cnt, size_t *cap, wasmicc_cx_stmt *s);
static wasmicc_cx_expr *parse_initializer(cx_parser *p, const wasmicc_cx_type **io_type);

/* ---------- Stage 4 Class, Runtime & Scope-Exit Helpers ---------- */

static const char *fmt_temp_name(cx_parser *p, const char *prefix, uint32_t id)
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
    sym = lookup_sym_in(p->global_scope, name);
    if (sym != NULL && sym->kind == WASMICC_CXSYM_FUNC) {
        *slot = sym;
        return sym;
    }
    fty = wasmicc_cx_type_func(p->arena, ret, params, pcnt, 0);
    sym = insert_sym_in(p, p->global_scope, name, fty, WASMICC_CXSYM_FUNC, sp);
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
        append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
    }
    *slot = sym;
    return sym;
}

static wasmicc_cx_sym *get_rt_alloc(cx_parser *p, int is_arr)
{
    const wasmicc_cx_type *pt = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
    const wasmicc_cx_type *vp = wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID));
    return ensure_rt_func(p, is_arr ? &p->sym_znam : &p->sym_znwm, is_arr ? "_Znam" : "_Znwm", vp, &pt, 1u);
}

static wasmicc_cx_sym *get_rt_free(cx_parser *p, int is_arr)
{
    const wasmicc_cx_type *vp = wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID));
    return ensure_rt_func(p, is_arr ? &p->sym_zda : &p->sym_zdl, is_arr ? "_ZdaPv" : "_ZdlPv",
                          wasmicc_cx_type_prim(WASMICC_CX_VOID), &vp, 1u);
}

static wasmicc_cx_sym *get_rt_atexit(cx_parser *p)
{
    const wasmicc_cx_type *cb = wasmicc_cx_type_ptr(
        p->arena, wasmicc_cx_type_func(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), NULL, 0u, 0));
    return ensure_rt_func(p, &p->sym_atexit, "atexit", wasmicc_cx_type_prim(WASMICC_CX_INT), &cb, 1u);
}

static void add_init_stmt(cx_parser *p, wasmicc_cx_stmt *s)
{
    if (s == NULL) return;
    append_stmt(p, &p->init_stmts, &p->init_stmt_count, &p->init_stmt_cap, s);
}

static wasmicc_cx_member *add_class_member(cx_parser *p, wasmicc_cx_class_info *ci)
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

static wasmicc_cx_member *find_class_member(const wasmicc_cx_type *rec, const char *name, int kind_filter)
{
    size_t i;
    if (rec == NULL || rec->cls == NULL || name == NULL) return NULL;
    for (i = 0u; i < rec->cls->member_count; ++i) {
        wasmicc_cx_member *m = &rec->cls->members[i];
        if (kind_filter >= 0 && (int)m->kind != kind_filter) continue;
        if (kind_filter < 0 && (m->kind == WASMICC_CXMEM_CTOR || m->kind == WASMICC_CXMEM_DTOR)) continue;
        if (m->name != NULL && strcmp(m->name, name) == 0) return m;
    }
    return NULL;
}

static wasmicc_cx_type *parse_and_instantiate_tmpl_type(
    cx_parser *p, cx_template_def *td, wasmicc_span sp);
static void parse_top_decl(cx_parser *p, wasmicc_cx_tu *tu, size_t *tu_cap);
static wasmicc_cx_member *find_member_in_hierarchy(
    const wasmicc_cx_type *rec, const char *name, int kind_filter,
    const wasmicc_cx_type **out_owner, wasmicc_cx_access *out_comb_acc)
{
    const wasmicc_cx_type *cur = rec;
    wasmicc_cx_access inherit_acc = WASMICC_CXACC_PUBLIC;
    while (cur != NULL) {
        const wasmicc_cx_type *ucur = cur->unqual_self != NULL ? cur->unqual_self : cur;
        wasmicc_cx_member *m = find_class_member(ucur, name, kind_filter);
        if (m != NULL) {
            if (out_owner != NULL) {
                *out_owner = m->owner_class != NULL ? m->owner_class : ucur;
            }
            if (out_comb_acc != NULL) {
                *out_comb_acc = wasmicc_cx_combine_access(inherit_acc, m->access);
            }
            return m;
        }
        if (ucur->cls == NULL || ucur->cls->base_class == NULL) break;
        inherit_acc = wasmicc_cx_combine_access(ucur->cls->base_access, inherit_acc);
        cur = ucur->cls->base_class;
    }
    return NULL;
}

static void check_member_access(
    cx_parser *p, const wasmicc_cx_type *rec, const wasmicc_cx_member *m, wasmicc_span sp)
{
    size_t i;
    if (rec == NULL || m == NULL || m->access == WASMICC_CXACC_PUBLIC) return;
    if (p->cur_class != NULL && rec->c_type != NULL && p->cur_class->c_type == rec->c_type) return;
    if (p->cur_class != NULL && m->access == WASMICC_CXACC_PROTECTED &&
        wasmicc_cx_is_derived_from(p->cur_class, rec, NULL, NULL)) {
        return;
    }
    if (rec->cls != NULL) {
        if (p->cur_class != NULL) {
            for (i = 0u; i < rec->cls->friend_class_count; ++i) {
                const wasmicc_cx_type *fc = rec->cls->friend_classes[i];
                if (fc != NULL &&
                    (fc == p->cur_class ||
                     (fc->c_type != NULL && fc->c_type == p->cur_class->c_type) ||
                     (fc->tag != NULL && p->cur_class->tag != NULL &&
                      strcmp(fc->tag, p->cur_class->tag) == 0))) {
                    return;
                }
            }
        }
        if (p->cur_func_name != NULL) {
            for (i = 0u; i < rec->cls->friend_func_count; ++i) {
                if (rec->cls->friend_funcs[i] != NULL &&
                    strcmp(rec->cls->friend_funcs[i], p->cur_func_name) == 0) {
                    return;
                }
            }
        }
    }
    error_always(p, sp, "cannot access private or protected member", NULL);
}

static void check_member_access_combined(
    cx_parser *p, const wasmicc_cx_type *owner, const wasmicc_cx_member *m,
    wasmicc_cx_access comb_acc, wasmicc_span sp)
{
    if (m == NULL) return;
    if (p->cur_class != NULL) {
        if (owner != NULL && p->cur_class->c_type != NULL && owner->c_type == p->cur_class->c_type) return;
        if (m->access == WASMICC_CXACC_PROTECTED && owner != NULL &&
            wasmicc_cx_is_derived_from(p->cur_class, owner, NULL, NULL)) {
            return;
        }
    }
    if (comb_acc == WASMICC_CXACC_PUBLIC) return;
    check_member_access(p, owner, m, sp);
}

static wasmicc_cx_expr *make_call_expr(
    cx_parser *p, wasmicc_cx_sym *fn, wasmicc_cx_expr **args, size_t acnt, wasmicc_span sp)
{
    wasmicc_cx_expr *callee = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    wasmicc_cx_expr *call = alloc_expr(p, WASMICC_CXEXPR_CALL, sp);
    callee->as.ident.sym = fn;
    callee->type = fn != NULL ? fn->type : wasmicc_cx_type_prim(WASMICC_CX_VOID);
    call->as.call.callee = callee;
    call->as.call.args = args;
    call->as.call.arg_count = acnt;
    call->type = (fn != NULL && fn->type != NULL && fn->type->ret != NULL)
        ? fn->type->ret : wasmicc_cx_type_prim(WASMICC_CX_VOID);
    return call;
}

static wasmicc_cx_expr *make_addr_of(cx_parser *p, wasmicc_cx_expr *lv, wasmicc_span sp)
{
    wasmicc_cx_expr *a = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
    a->as.unary.op = WASMICC_CUNOP_ADDR;
    a->as.unary.operand = lv;
    a->type = wasmicc_cx_type_ptr(p->arena, lv->type);
    return a;
}

static wasmicc_cx_expr *adjust_ptr_offset(
    cx_parser *p, wasmicc_cx_expr *ptr, const wasmicc_cx_type *target_ptr_ty, int32_t delta, wasmicc_span sp)
{
    if (delta == 0) return make_cast(p, target_ptr_ty, ptr, sp);
    {
        const wasmicc_cx_type *char_pt = wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_CHAR));
        wasmicc_cx_expr *base_c = make_cast(p, char_pt, ptr, sp);
        wasmicc_cx_expr *off_e = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        wasmicc_cx_expr *add_e = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
        off_e->as.int_lit.val = (int64_t)delta;
        off_e->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
        add_e->as.binary.op = WASMICC_CBIN_ADD;
        add_e->as.binary.lhs = base_c;
        add_e->as.binary.rhs = off_e;
        add_e->type = char_pt;
        return make_cast(p, target_ptr_ty, add_e, sp);
    }
}

static wasmicc_cx_expr *step_to_owner_expr(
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
        wasmicc_cx_expr *m = alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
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

static wasmicc_cx_expr *emit_vptr_store_expr(
    cx_parser *p, wasmicc_cx_expr *this_ptr, const wasmicc_cx_type *rec, wasmicc_span sp)
{
    const wasmicc_cx_type *vp = wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID));
    const wasmicc_cx_type *vpp = wasmicc_cx_type_ptr(p->arena, vp);
    const wasmicc_cx_type *vppp = wasmicc_cx_type_ptr(p->arena, vpp);
    wasmicc_cx_expr *lhs = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
    wasmicc_cx_expr *vt_id = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    wasmicc_cx_expr *asn = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
    if (rec == NULL || rec->cls == NULL || rec->cls->vtable_sym == NULL) return NULL;
    lhs->as.unary.op = WASMICC_CUNOP_DEREF;
    lhs->as.unary.operand = make_cast(p, vppp, this_ptr, sp);
    lhs->type = vpp;
    vt_id->as.ident.sym = rec->cls->vtable_sym;
    vt_id->type = rec->cls->vtable_sym->type;
    asn->as.binary.op = WASMICC_CBIN_ASSIGN;
    asn->as.binary.lhs = lhs;
    asn->as.binary.rhs = make_cast(p, vpp, vt_id, sp);
    asn->type = vpp;
    return asn;
}

static wasmicc_cx_expr *emit_virtual_call_expr(
    cx_parser *p, int vslot, const wasmicc_cx_type *fty, wasmicc_cx_expr **args, size_t acnt, wasmicc_span sp)
{
    const wasmicc_cx_type *vp = wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID));
    const wasmicc_cx_type *vpp = wasmicc_cx_type_ptr(p->arena, vp);
    const wasmicc_cx_type *vppp = wasmicc_cx_type_ptr(p->arena, vpp);
    wasmicc_cx_sym *th_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    wasmicc_cx_stmt *vd = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
    wasmicc_cx_expr *th_id = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    wasmicc_cx_expr *vptr_d = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
    wasmicc_cx_expr *slot_i = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
    wasmicc_cx_expr *fn_raw = alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
    wasmicc_cx_expr *fn_cast;
    wasmicc_cx_expr *call = alloc_expr(p, WASMICC_CXEXPR_CALL, sp);
    wasmicc_cx_expr **cargs;
    wasmicc_cx_stmt **bstmts = (wasmicc_cx_stmt **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_stmt *));
    wasmicc_cx_expr *se = alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);

    th_sym->name = fmt_temp_name(p, "_vthis", p->temp_counter++);
    th_sym->mangled_name = th_sym->name;
    th_sym->type = (acnt > 0u && args[0]->type != NULL) ? args[0]->type : vp;
    th_sym->kind = WASMICC_CXSYM_LOCAL;
    vd->as.var_decl.sym = th_sym;
    vd->as.var_decl.init = acnt > 0u ? args[0] : alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
    bstmts[0] = vd;

    th_id->as.ident.sym = th_sym;
    th_id->type = th_sym->type;
    vptr_d->as.unary.op = WASMICC_CUNOP_DEREF;
    vptr_d->as.unary.operand = make_cast(p, vppp, th_id, sp);
    vptr_d->type = vpp;
    slot_i->as.int_lit.val = (int64_t)vslot;
    slot_i->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
    fn_raw->as.index_op.base = vptr_d;
    fn_raw->as.index_op.index = slot_i;
    fn_raw->type = vp;
    fn_cast = make_cast(p, wasmicc_cx_type_ptr(p->arena, fty), fn_raw, sp);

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

static wasmicc_cx_stmt *emit_dtor_call_stmt(
    cx_parser *p, wasmicc_cx_expr *addr_expr, const wasmicc_cx_type *ty, wasmicc_span sp)
{
    if (ty == NULL || !wasmicc_cx_type_has_dtor(ty)) return NULL;
    if ((ty->kind == WASMICC_CX_STRUCT || ty->kind == WASMICC_CX_UNION) &&
        ty->cls != NULL && ty->cls->dtor_sym != NULL) {
        wasmicc_cx_expr **args = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_expr *));
        wasmicc_cx_stmt *es = alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
        args[0] = addr_expr;
        es->as.expr_stmt.expr = make_call_expr(p, ty->cls->dtor_sym, args, 1u, sp);
        return es;
    }
    if (ty->kind == WASMICC_CX_ARRAY && ty->array_len > 0u) {
        const wasmicc_cx_type *el = ty->elem;
        const wasmicc_cx_type *long_ty = wasmicc_cx_type_prim(WASMICC_CX_LONG);
        const wasmicc_cx_type *ep_ty = wasmicc_cx_type_ptr(p->arena, el);
        wasmicc_cx_sym *idx = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        wasmicc_cx_stmt *blk = alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
        wasmicc_cx_stmt *for_s = alloc_stmt(p, WASMICC_CXSTMT_FOR, sp);
        wasmicc_cx_stmt *init_vd = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
        wasmicc_cx_expr *init_val = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        wasmicc_cx_expr *cond, *zero, *step, *id_e, *base_c, *elem_ptr, *elem_addr;
        idx->name = fmt_temp_name(p, "_di", p->temp_counter++);
        idx->mangled_name = idx->name;
        idx->type = long_ty;
        idx->kind = WASMICC_CXSYM_LOCAL;
        init_val->as.int_lit.val = (int64_t)ty->array_len - 1;
        init_val->type = long_ty;
        init_vd->as.var_decl.sym = idx;
        init_vd->as.var_decl.init = init_val;
        id_e = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        id_e->as.ident.sym = idx;
        id_e->type = long_ty;
        zero = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        zero->as.int_lit.val = 0;
        zero->type = long_ty;
        cond = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
        cond->as.binary.op = WASMICC_CBIN_GE;
        cond->as.binary.lhs = id_e;
        cond->as.binary.rhs = zero;
        cond->type = wasmicc_cx_type_prim(WASMICC_CX_BOOL);
        step = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
        step->as.unary.op = WASMICC_CUNOP_POST_DEC;
        step->as.unary.operand = id_e;
        step->type = long_ty;
        base_c = make_cast(p, ep_ty, addr_expr, sp);
        elem_ptr = alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
        elem_ptr->as.index_op.base = base_c;
        elem_ptr->as.index_op.index = id_e;
        elem_ptr->type = el;
        elem_addr = make_addr_of(p, elem_ptr, sp);
        for_s->as.for_stmt.init = init_vd;
        for_s->as.for_stmt.cond = cond;
        for_s->as.for_stmt.step = step;
        for_s->as.for_stmt.body = emit_dtor_call_stmt(p, elem_addr, el, sp);
        blk->as.block.stmts = (wasmicc_cx_stmt **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_stmt *));
        blk->as.block.stmts[0] = for_s;
        blk->as.block.count = 1u;
        return blk;
    }
    return NULL;
}

static void register_scope_dtor(cx_parser *p, wasmicc_cx_sym *sym, const wasmicc_cx_type *ty)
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
        id = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        id->as.ident.sym = dv->sym;
        id->type = dv->ty;
        ds = emit_dtor_call_stmt(p, make_addr_of(p, id, sp), dv->ty, sp);
        if (ds != NULL) append_stmt(p, stmts, cnt, cap, ds);
    }
}

static void emit_dtor_var_list(
    cx_parser *p, const cx_scope *s, wasmicc_cx_stmt ***stmts, size_t *cnt, size_t *cap, wasmicc_span sp)
{
    emit_dtor_var_list_skip(p, s, NULL, stmts, cnt, cap, sp);
}

static int has_active_dtors_to_func(const cx_parser *p)
{
    const cx_scope *s;
    for (s = p->scope; s != NULL; s = s->parent) {
        if (s->dtor_count > 0u) return 1;
        if (s->kind == CXSCOPE_FUNC) break;
    }
    return 0;
}

static void emit_unwind_dtors_skip(
    cx_parser *p, int target_mask, const wasmicc_cx_sym *skip_sym,
    wasmicc_cx_stmt ***stmts, size_t *cnt, size_t *cap, wasmicc_span sp)
{
    const cx_scope *s;
    for (s = p->scope; s != NULL; s = s->parent) {
        emit_dtor_var_list_skip(p, s, skip_sym, stmts, cnt, cap, sp);
        if (((int)s->kind & target_mask) != 0 || s->kind == CXSCOPE_FUNC) break;
    }
}

static void emit_unwind_dtors(
    cx_parser *p, int target_mask, wasmicc_cx_stmt ***stmts, size_t *cnt, size_t *cap, wasmicc_span sp)
{
    emit_unwind_dtors_skip(p, target_mask, NULL, stmts, cnt, cap, sp);
}

typedef enum cx_ics_rank_fwd {
    CX_ICS_EXACT = 0,
    CX_ICS_PROMO = 1,
    CX_ICS_CONV  = 2,
    CX_ICS_USER  = 3,
    CX_ICS_ELLIP = 4,
    CX_ICS_BAD   = 5
} cx_ics_rank_fwd;

typedef struct cx_ics {
    cx_ics_rank_fwd rank;
    int sub;
    wasmicc_cx_sym *user_fn;
    int user_is_ctor;
} cx_ics;

#define ICS_EXACT CX_ICS_EXACT
#define ICS_PROMO CX_ICS_PROMO
#define ICS_CONV  CX_ICS_CONV
#define ICS_USER  CX_ICS_USER
#define ICS_ELLIP CX_ICS_ELLIP
#define ICS_BAD   CX_ICS_BAD

static void eval_expr_ics(cx_parser *p, const wasmicc_cx_expr *arg, const wasmicc_cx_type *dst, cx_ics *out);

static wasmicc_cx_member *select_class_ctor_ex(
    cx_parser *p, const wasmicc_cx_type *rec, wasmicc_cx_expr ***io_args, size_t *io_acnt,
    int allow_explicit, wasmicc_span sp)
{
    const wasmicc_cx_class_info *ci;
    size_t i, k;
    int best_idx = -1;
    cx_ics best_ics[32];
    wasmicc_cx_member *best = NULL;
    size_t acnt = *io_acnt;
    if (rec == NULL || rec->cls == NULL) return NULL;
    ci = rec->cls;
    for (i = 0u; i < ci->member_count; ++i) {
        wasmicc_cx_member *m = &ci->members[i];
        const wasmicc_cx_type *fty;
        size_t req = 0u, maxp;
        cx_ics cur_ics[32];
        int ok = 1;
        if (m->kind != WASMICC_CXMEM_CTOR || m->type == NULL) continue;
        if (!allow_explicit && m->is_explicit) continue;
        fty = m->type;
        maxp = fty->param_count;
        if (m->sym != NULL && m->sym->default_args != NULL) {
            for (k = 0u; k < maxp && k < m->sym->default_arg_count; ++k) {
                if (m->sym->default_args[k] == NULL) req = k + 1u;
            }
        } else {
            req = maxp;
        }
        if (acnt < req || (!fty->is_variadic && acnt > maxp)) continue;
        for (k = 0u; k < acnt && k < 32u; ++k) {
            if (k < maxp) {
                eval_expr_ics(p, (*io_args)[k], fty->params[k], &cur_ics[k]);
            } else {
                cur_ics[k].rank = ICS_ELLIP;
                cur_ics[k].sub = 0;
                cur_ics[k].user_fn = NULL;
                cur_ics[k].user_is_ctor = 0;
            }
            if (cur_ics[k].rank == ICS_BAD) { ok = 0; break; }
        }
        if (!ok) continue;
        if (best_idx < 0) {
            best_idx = (int)i;
            best = m;
            for (k = 0u; k < acnt && k < 32u; ++k) best_ics[k] = cur_ics[k];
        } else {
            int cur_better = 0, best_better = 0;
            if (acnt == maxp && best->type != NULL && acnt < best->type->param_count) cur_better = 1;
            for (k = 0u; k < acnt && k < 32u; ++k) {
                if (cur_ics[k].rank < best_ics[k].rank ||
                    (cur_ics[k].rank == best_ics[k].rank && cur_ics[k].sub < best_ics[k].sub)) {
                    cur_better = 1;
                } else if (best_ics[k].rank < cur_ics[k].rank ||
                           (best_ics[k].rank == cur_ics[k].rank && best_ics[k].sub < cur_ics[k].sub)) {
                    best_better = 1;
                }
            }
            if (cur_better && !best_better) {
                best_idx = (int)i;
                best = m;
                for (k = 0u; k < acnt && k < 32u; ++k) best_ics[k] = cur_ics[k];
            }
        }
    }
    if (best != NULL) {
        check_member_access(p, rec, best, sp);
        if (best->is_deleted) error_always(p, sp, "call to deleted constructor", NULL);
        if (best->type != NULL && acnt < best->type->param_count && best->sym != NULL &&
            best->sym->default_args != NULL) {
            wasmicc_cx_expr **na = (wasmicc_cx_expr **)wasmicc_arena_alloc(
                p->arena, best->type->param_count * sizeof(wasmicc_cx_expr *));
            if (acnt > 0u) memcpy(na, *io_args, acnt * sizeof(wasmicc_cx_expr *));
            while (acnt < best->type->param_count) {
                if (acnt < best->sym->default_arg_count && best->sym->default_args[acnt] != NULL) {
                    na[acnt] = cx_decay(p, best->sym->default_args[acnt]);
                    acnt++;
                } else {
                    break;
                }
            }
            *io_args = na;
            *io_acnt = acnt;
        }
    }
    return best;
}

static wasmicc_cx_member *select_class_ctor(
    cx_parser *p, const wasmicc_cx_type *rec, wasmicc_cx_expr ***io_args, size_t *io_acnt, wasmicc_span sp)
{
    return select_class_ctor_ex(p, rec, io_args, io_acnt, 1, sp);
}

static wasmicc_cx_expr *make_ctor_call_with_this(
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
            call_args[k + 1u] = bind_ref_arg(p, ctor_ty->params[k], args[k], args[k]->span);
        } else {
            call_args[k + 1u] = cx_decay(p, args[k]);
        }
    }
    return make_call_expr(p, ctor_sym, call_args, acnt + 1u, sp);
}

static wasmicc_cx_sym *synth_global_dtor_fn(
    cx_parser *p, wasmicc_cx_sym *var_sym, const wasmicc_cx_type *ty, wasmicc_span sp)
{
    const char *dname = fmt_temp_name(p, "__wasmicc_gdtor_", p->temp_counter++);
    const wasmicc_cx_type *vty = wasmicc_cx_type_func(
        p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), NULL, 0u, 0);
    wasmicc_cx_sym *dsym = insert_sym_in(p, p->global_scope, dname, vty, WASMICC_CXSYM_FUNC, sp);
    wasmicc_cx_decl *d = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
    wasmicc_cx_stmt *blk = alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
    wasmicc_cx_expr *id = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    wasmicc_cx_stmt *call_s;
    dsym->is_static = 1;
    dsym->mangled_name = dname;
    id->as.ident.sym = var_sym;
    id->type = ty;
    call_s = emit_dtor_call_stmt(p, make_addr_of(p, id, sp), ty, sp);
    if (call_s != NULL) {
        blk->as.block.stmts = (wasmicc_cx_stmt **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_stmt *));
        blk->as.block.stmts[0] = call_s;
        blk->as.block.count = 1u;
    }
    d->kind = WASMICC_CXDECL_FUNC;
    d->sym = dsym;
    d->span = sp;
    d->body = blk;
    if (p->cur_tu != NULL && p->cur_tu_cap != NULL) append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
    return dsym;
}

static wasmicc_cx_expr *coerce_for_target(
    cx_parser *p, const wasmicc_cx_type *dst_ty, wasmicc_cx_expr *e, wasmicc_span sp);
static wasmicc_cx_stmt *emit_object_init_stmts(
    cx_parser *p, wasmicc_cx_expr *obj_addr, const wasmicc_cx_type *ty,
    wasmicc_cx_expr **args, size_t acnt, wasmicc_span sp);

static int cx_is_init_list_type(const wasmicc_cx_type *ty, const wasmicc_cx_type **out_elem)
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

static wasmicc_cx_expr *build_initializer_list_expr(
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
    wasmicc_cx_expr *ail = alloc_expr(p, WASMICC_CXEXPR_INIT_LIST, sp);
    wasmicc_cx_stmt *avd = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
    wasmicc_cx_stmt *ovd = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
    wasmicc_cx_expr *aid = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    wasmicc_cx_expr *oid = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    wasmicc_cx_expr *cnt_e = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
    wasmicc_cx_expr *ptr_e, *se;
    wasmicc_cx_stmt *cs;
    wasmicc_cx_stmt **stmts = NULL;
    size_t scnt = 0u, scap = 0u, k;
    uint32_t esz = (ce->c_type != NULL && ce->c_type->size > 0u) ? ce->c_type->size : 4u;

    asym->name = fmt_temp_name(p, "_il_a", p->temp_counter++);
    asym->mangled_name = asym->name; asym->type = arr_ty; asym->kind = WASMICC_CXSYM_LOCAL;
    osym->name = fmt_temp_name(p, "_il_o", p->temp_counter++);
    osym->mangled_name = osym->name; osym->type = ut_il; osym->kind = WASMICC_CXSYM_LOCAL;

    for (k = 0u; k < ecnt; ++k) {
        aitems[k].offset = (uint32_t)k * esz;
        aitems[k].target_type = ce;
        aitems[k].value = coerce_for_target(p, elem_ty, cx_decay(p, elems[k]), sp);
    }
    if (ecnt == 0u) {
        wasmicc_cx_expr *z = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        aitems[0].offset = 0u;
        aitems[0].target_type = ce;
        aitems[0].value = make_cast(p, ce, z, sp);
    }
    ail->as.init_list.items = aitems;
    ail->as.init_list.item_count = ecnt > 0u ? ecnt : 1u;
    ail->type = arr_ty;
    avd->as.var_decl.sym = asym;
    avd->as.var_decl.init = ail;
    append_stmt(p, &stmts, &scnt, &scap, avd);

    ovd->as.var_decl.sym = osym;
    append_stmt(p, &stmts, &scnt, &scap, ovd);

    aid->as.ident.sym = asym; aid->type = arr_ty;
    ptr_e = ecnt > 0u ? make_cast(p, wasmicc_cx_type_ptr(p->arena, ce), cx_decay(p, aid), sp)
                      : make_cast(p, wasmicc_cx_type_ptr(p->arena, ce), alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp), sp);
    cnt_e->as.int_lit.val = (int64_t)ecnt; cnt_e->type = ul_ty;
    oid->as.ident.sym = osym; oid->type = ut_il;
    {
        wasmicc_cx_expr *cargs[2] = { ptr_e, cnt_e };
        cs = emit_object_init_stmts(p, make_addr_of(p, oid, sp), ut_il, cargs, 2u, sp);
        if (cs != NULL) append_stmt(p, &stmts, &scnt, &scap, cs);
    }
    se = alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
    se->as.stmt_expr.stmts = stmts; se->as.stmt_expr.count = scnt;
    se->as.stmt_expr.value = oid; se->type = ut_il;
    return se;
}

static wasmicc_cx_stmt *emit_object_init_stmts_ex(
    cx_parser *p, wasmicc_cx_expr *obj_addr, const wasmicc_cx_type *ty,
    wasmicc_cx_expr **args, size_t acnt, int allow_explicit, wasmicc_span sp)
{
    if (ty == NULL || ty->cls == NULL) return NULL;
    if (ty->cls->has_user_ctor || acnt > 0u || ty->cls->def_ctor_sym != NULL ||
        ty->cls->copy_ctor_sym != NULL || ty->cls->move_ctor_sym != NULL) {
        wasmicc_cx_member *cm = select_class_ctor_ex(p, ty, &args, &acnt, allow_explicit, sp);
        if (cm == NULL && ty->cls->has_user_ctor) {
            size_t mi;
            for (mi = 0u; mi < ty->cls->member_count; ++mi) {
                wasmicc_cx_member *cand = &ty->cls->members[mi];
                const wasmicc_cx_type *il_elem = NULL;
                if (cand->kind == WASMICC_CXMEM_CTOR && cand->sym != NULL && cand->type != NULL &&
                    cand->type->param_count == 1u && cx_is_init_list_type(cand->type->params[0], &il_elem) &&
                    (!cand->is_explicit || allow_explicit)) {
                    wasmicc_cx_expr *il_arg = build_initializer_list_expr(
                        p, cand->type->params[0], il_elem, args, acnt, sp);
                    wasmicc_cx_stmt *es = alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
                    es->as.expr_stmt.expr = make_ctor_call_with_this(
                        p, cand->sym, cand->type, obj_addr, &il_arg, 1u, sp);
                    return es;
                }
            }
        }
        if (cm == NULL && acnt == 1u && args != NULL && args[0] != NULL && args[0]->type != NULL &&
            (wasmicc_cx_type_equal_unqual(args[0]->type, ty) ||
             wasmicc_cx_is_derived_from(args[0]->type, ty, NULL, NULL))) {
            wasmicc_cx_expr *lhs = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            wasmicc_cx_expr *asn = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            wasmicc_cx_stmt *es = alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
            lhs->as.unary.op = WASMICC_CUNOP_DEREF;
            lhs->as.unary.operand = make_cast(p, wasmicc_cx_type_ptr(p->arena, ty), obj_addr, sp);
            lhs->type = ty;
            asn->as.binary.op = WASMICC_CBIN_ASSIGN;
            asn->as.binary.lhs = lhs;
            asn->as.binary.rhs = coerce_for_target(p, ty, args[0], sp);
            asn->type = ty;
            es->as.expr_stmt.expr = asn;
            return es;
        }
        {
            wasmicc_cx_sym *csym = cm != NULL ? cm->sym : ty->cls->def_ctor_sym;
            const wasmicc_cx_type *cty = cm != NULL ? cm->type : NULL;
            if (csym != NULL) {
                wasmicc_cx_stmt *es = alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
                es->as.expr_stmt.expr = make_ctor_call_with_this(p, csym, cty, obj_addr, args, acnt, sp);
                return es;
            }
        }
    }
    return NULL;
}

static wasmicc_cx_stmt *emit_object_init_stmts(
    cx_parser *p, wasmicc_cx_expr *obj_addr, const wasmicc_cx_type *ty,
    wasmicc_cx_expr **args, size_t acnt, wasmicc_span sp)
{
    return emit_object_init_stmts_ex(p, obj_addr, ty, args, acnt, 1, sp);
}

static wasmicc_cx_expr *wrap_full_expr_temps(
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
        wasmicc_cx_stmt *vd_a = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
        wasmicc_cx_expr *z = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        wasmicc_cx_stmt *vd_t = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
        z->as.int_lit.val = 0;
        z->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
        vd_a->as.var_decl.sym = it->active_sym;
        vd_a->as.var_decl.init = z;
        vd_t->as.var_decl.sym = it->sym;
        vd_t->as.var_decl.init = NULL;
        append_stmt(p, &stmts, &cnt, &cap, vd_a);
        append_stmt(p, &stmts, &cnt, &cap, vd_t);
    }
    if (expr->type != NULL && expr->type->kind != WASMICC_CX_VOID) {
        wasmicc_cx_stmt *rv = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
        res_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        res_sym->name = fmt_temp_name(p, "_fres", p->temp_counter++);
        res_sym->mangled_name = res_sym->name;
        res_sym->type = expr->type;
        res_sym->kind = WASMICC_CXSYM_LOCAL;
        rv->as.var_decl.sym = res_sym;
        rv->as.var_decl.init = expr;
        append_stmt(p, &stmts, &cnt, &cap, rv);
    } else {
        wasmicc_cx_stmt *es = alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
        es->as.expr_stmt.expr = expr;
        append_stmt(p, &stmts, &cnt, &cap, es);
    }
    for (i = p->full_temp_count; i > mark; --i) {
        const cx_temp_item *it = &p->full_temps[i - 1u];
        wasmicc_cx_expr *a_id = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        wasmicc_cx_expr *t_id = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        wasmicc_cx_stmt *ds, *if_s;
        a_id->as.ident.sym = it->active_sym;
        a_id->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
        t_id->as.ident.sym = it->sym;
        t_id->type = it->ty;
        ds = emit_dtor_call_stmt(p, make_addr_of(p, t_id, sp), it->ty, sp);
        if (ds != NULL) {
            if_s = alloc_stmt(p, WASMICC_CXSTMT_IF, sp);
            if_s->as.if_stmt.cond = a_id;
            if_s->as.if_stmt.then_branch = ds;
            append_stmt(p, &stmts, &cnt, &cap, if_s);
        }
    }
    p->full_temp_count = mark;
    {
        wasmicc_cx_expr *se = alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
        se->as.stmt_expr.stmts = stmts;
        se->as.stmt_expr.count = cnt;
        if (res_sym != NULL) {
            wasmicc_cx_expr *rid = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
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
    wasmicc_span sp = peek(p)->span;
    wasmicc_cx_expr *e = parse_expr(p);
    return wrap_full_expr_temps(p, e, mark, sp);
}

static void skip_braced_range(cx_parser *p, size_t *out_start, size_t *out_end)
{
    int depth = 0;
    *out_start = p->pos;
    if (!at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        *out_end = p->pos;
        return;
    }
    while (!at_eof(p)) {
        if (at_punct(p, WASMICC_CPPPUNCT_LBRACE)) depth++;
        else if (at_punct(p, WASMICC_CPPPUNCT_RBRACE)) {
            depth--;
            if (depth == 0) {
                advance(p);
                *out_end = p->pos;
                return;
            }
        }
        advance(p);
    }
    *out_end = p->pos;
}

static void skip_balanced_any_parens(cx_parser *p, wasmicc_cpp_punct_id open_p, wasmicc_cpp_punct_id close_p)
{
    int depth = 0;
    if (!at_punct(p, open_p)) return;
    while (!at_eof(p)) {
        if (at_punct(p, open_p)) depth++;
        else if (at_punct(p, close_p)) {
            depth--;
            if (depth == 0) { advance(p); return; }
        }
        advance(p);
    }
}

static int cx_type_is_record(const wasmicc_cx_type *ty)
{
    return ty != NULL && (ty->kind == WASMICC_CX_STRUCT || ty->kind == WASMICC_CX_UNION);
}

static int cx_is_derived(const wasmicc_cx_type *derived, const wasmicc_cx_type *base)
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

static void build_class_vtable(cx_parser *p, wasmicc_cx_type *rec, int has_vt, wasmicc_span sp)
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
                error_always(p, m->sym != NULL ? m->sym->span : sp,
                             "virtual function overrides with an incompatible return type", NULL);
            }
            if (bm->is_final) {
                error_always(p, m->sym != NULL ? m->sym->span : sp,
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
                error_always(p, m->sym != NULL ? m->sym->span : sp,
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
        wasmicc_cx_expr *init_e = alloc_expr(p, WASMICC_CXEXPR_INIT_LIST, sp);
        wasmicc_cx_decl *d = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
        vsym->name = fmt_temp_name(p, "__wasmicc_vt_", p->temp_counter++);
        vsym->mangled_name = vsym->name;
        vsym->type = vt_ty;
        vsym->kind = WASMICC_CXSYM_GLOBAL;
        vsym->is_static = 1;
        for (k = 0u; k < sz; ++k) {
            wasmicc_cx_expr *slot_e;
            if (entries[k] != NULL) {
                wasmicc_cx_expr *fn = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                fn->as.ident.sym = entries[k];
                fn->type = entries[k]->type;
                slot_e = make_cast(p, vp, cx_decay(p, fn), sp);
            } else {
                wasmicc_cx_expr *z = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                z->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                slot_e = make_cast(p, vp, z, sp);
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
        append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
        ci->vtable_sym = vsym;
    }
}

static void ensure_implicit_dtor(cx_parser *p, wasmicc_cx_type *rec, wasmicc_span sp)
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
        cm = add_class_member(p, ci);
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

static uint32_t compute_base_offset(const wasmicc_cx_type *derived, const wasmicc_cx_type *base)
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

static uint32_t compute_member_offset_in_class(const wasmicc_cx_type *rec, const char *name)
{
    const wasmicc_cx_type *owner = NULL;
    wasmicc_cx_access comb = WASMICC_CXACC_PUBLIC;
    const wasmicc_cx_member *cm = find_member_in_hierarchy(rec, name, WASMICC_CXMEM_FIELD, &owner, &comb);
    uint32_t boff = 0u;
    const wasmicc_c_field *cf = NULL;
    (void)comb;
    if (cm == NULL || owner == NULL) return 0u;
    boff = compute_base_offset(rec, owner);
    if (owner->c_type != NULL) cf = wasmicc_c_type_find_field(owner->c_type, name);
    return boff + (cf != NULL ? cf->offset : 0u);
}

static void add_cand_sym(
    wasmicc_cx_sym ***cands, size_t *cnt, size_t *cap, wasmicc_arena *arena, wasmicc_cx_sym *sym);

static void collect_hierarchy_methods(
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
                add_cand_sym(cands, cnt, cap, arena, m->sym);
            }
        }
        if (*cnt > 0u) break;
        cur = cur->cls->base_class;
        depth++;
    }
}

static void populate_implicit_dtor_body(cx_parser *p, wasmicc_cx_type *rec, wasmicc_span sp)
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
        wasmicc_cx_expr *th = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        wasmicc_cx_stmt *vs = alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
        th->as.ident.sym = this_sym;
        th->type = this_pt;
        vs->as.expr_stmt.expr = emit_vptr_store_expr(p, th, rec, sp);
        if (vs->as.expr_stmt.expr != NULL) append_stmt(p, &stmts, &cnt, &cap, vs);
    }
    for (i = ci->member_count; i > 0u; --i) {
        const wasmicc_cx_member *fm = &ci->members[i - 1u];
        if (fm->kind == WASMICC_CXMEM_FIELD && wasmicc_cx_type_has_dtor(fm->type)) {
            wasmicc_cx_expr *th = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
            wasmicc_cx_expr *mem = alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
            wasmicc_cx_stmt *fd;
            th->as.ident.sym = this_sym;
            th->type = this_pt;
            mem->as.member.base = th;
            mem->as.member.field_name = fm->name;
            mem->as.member.field = wasmicc_c_type_find_field(rec->c_type, fm->name);
            mem->as.member.is_arrow = 1;
            mem->type = fm->type;
            fd = emit_dtor_call_stmt(p, make_addr_of(p, mem, sp), fm->type, sp);
            if (fd != NULL) append_stmt(p, &stmts, &cnt, &cap, fd);
        }
    }
    if (ci->base_class != NULL && ci->base_class->cls != NULL && ci->base_class->cls->dtor_sym != NULL) {
        wasmicc_cx_expr *th = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        wasmicc_cx_expr *bptr;
        wasmicc_cx_expr **args = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_expr *));
        wasmicc_cx_stmt *bd = alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
        th->as.ident.sym = this_sym;
        th->type = this_pt;
        bptr = adjust_ptr_offset(p, th, wasmicc_cx_type_ptr(p->arena, ci->base_class),
                                 (int32_t)ci->base_offset, sp);
        args[0] = bptr;
        bd->as.expr_stmt.expr = make_call_expr(p, ci->base_class->cls->dtor_sym, args, 1u, sp);
        append_stmt(p, &stmts, &cnt, &cap, bd);
    }
    blk = alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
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
    if (p->cur_tu != NULL && p->cur_tu_cap != NULL) append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
}

typedef struct cx_mem_init_entry {
    const char *name;
    wasmicc_cx_expr **args;
    size_t acnt;
    wasmicc_span span;
} cx_mem_init_entry;

static void emit_ctor_prologue(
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
        while (p->pos < init_end && !at_eof(p)) {
            if (peek(p)->kind != WASMICC_TOK_IDENT) break;
            {
                const char *mname = advance(p)->text;
                wasmicc_span msp = peek_n(p, -1)->span;
                wasmicc_cx_expr **margs = NULL;
                size_t macnt = 0u, macap = 0u;
                wasmicc_cpp_punct_id close_tok = WASMICC_CPPPUNCT_RPAREN;
                if (match_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
                    close_tok = WASMICC_CPPPUNCT_RPAREN;
                } else if (match_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                    close_tok = WASMICC_CPPPUNCT_RBRACE;
                } else {
                    break;
                }
                while (p->pos < init_end && !at_eof(p) && !at_punct(p, close_tok)) {
                    wasmicc_cx_expr *a = parse_assign(p);
                    if (macnt == macap) {
                        size_t nc = macap == 0u ? 4u : macap * 2u;
                        wasmicc_cx_expr **na = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_expr *));
                        if (macnt > 0u) memcpy(na, margs, macnt * sizeof(wasmicc_cx_expr *));
                        margs = na; macap = nc;
                    }
                    margs[macnt++] = a;
                    if (!match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
                }
                expect_punct(p, close_tok, "expected closing delimiter in member initializer", NULL);
                if (ecnt == 0u && rec->tag != NULL && strcmp(mname, rec->tag) == 0) {
                    wasmicc_cx_member *cm = select_class_ctor(p, rec, &margs, &macnt, msp);
                    if (cm != NULL && cm->sym != NULL) {
                        wasmicc_cx_expr *th = alloc_expr(p, WASMICC_CXEXPR_IDENT, msp);
                        wasmicc_cx_stmt *es = alloc_stmt(p, WASMICC_CXSTMT_EXPR, msp);
                        th->as.ident.sym = this_sym;
                        th->type = this_sym->type;
                        es->as.expr_stmt.expr = make_ctor_call_with_this(
                            p, cm->sym, cm->type, th, margs, macnt, msp);
                        append_stmt(p, stmts, cnt, cap, es);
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
                if (!match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
            }
        }
        p->pos = saved;
    }

    if (delegating) return;

    if (ci->base_class != NULL && ci->base_class->cls != NULL) {
        wasmicc_cx_expr **bargs = NULL;
        size_t bacnt = 0u;
        wasmicc_span bsp = sp;
        wasmicc_cx_expr *th_b = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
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
        bptr = adjust_ptr_offset(p, th_b, wasmicc_cx_type_ptr(p->arena, ci->base_class),
                                 (int32_t)ci->base_offset, bsp);
        bos = emit_object_init_stmts(p, bptr, ci->base_class, bargs, bacnt, bsp);
        if (bos != NULL) append_stmt(p, stmts, cnt, cap, bos);
    }

    if (ci->has_vtable && ci->vtable_sym != NULL) {
        wasmicc_cx_expr *th_v = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        wasmicc_cx_expr *vstore;
        th_v->as.ident.sym = this_sym;
        th_v->type = this_sym->type;
        vstore = emit_vptr_store_expr(p, th_v, rec, sp);
        if (vstore != NULL) {
            wasmicc_cx_stmt *vs = alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
            vs->as.expr_stmt.expr = vstore;
            append_stmt(p, stmts, cnt, cap, vs);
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
            wasmicc_cx_expr *th = alloc_expr(p, WASMICC_CXEXPR_IDENT, mi->span);
            wasmicc_cx_expr *mem = alloc_expr(p, WASMICC_CXEXPR_MEMBER, mi->span);
            wasmicc_cx_stmt *os;
            th->as.ident.sym = this_sym;
            th->type = this_sym->type;
            mem->as.member.base = th;
            mem->as.member.field_name = fm->name;
            mem->as.member.field = wasmicc_c_type_find_field(rec->c_type, fm->name);
            mem->as.member.is_arrow = 1;
            mem->type = fm->type;
            os = emit_object_init_stmts(p, make_addr_of(p, mem, mi->span), fm->type, mi->args, mi->acnt, mi->span);
            if (os != NULL) append_stmt(p, stmts, cnt, cap, os);
            continue;
        }
        if (mi != NULL && mi->acnt >= 1u) {
            val = wasmicc_cx_type_is_ref(fm->type)
                ? bind_ref_arg(p, fm->type, mi->args[0], mi->span) : cx_decay(p, mi->args[0]);
        } else if (fm->default_init != NULL) {
            if (fm->default_init->kind == WASMICC_CXEXPR_BRACED_INIT && fm->type != NULL &&
                (fm->type->kind == WASMICC_CX_STRUCT || fm->type->kind == WASMICC_CX_UNION) &&
                fm->type->cls != NULL && (fm->type->cls->has_user_ctor || fm->type->cls->def_ctor_sym != NULL)) {
                wasmicc_cx_expr *th = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                wasmicc_cx_expr *mem = alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
                wasmicc_cx_stmt *os;
                th->as.ident.sym = this_sym;
                th->type = this_sym->type;
                mem->as.member.base = th;
                mem->as.member.field_name = fm->name;
                mem->as.member.field = wasmicc_c_type_find_field(rec->c_type, fm->name);
                mem->as.member.is_arrow = 1;
                mem->type = fm->type;
                os = emit_object_init_stmts(
                    p, make_addr_of(p, mem, sp), fm->type,
                    fm->default_init->as.braced_init.elems, fm->default_init->as.braced_init.elem_count, sp);
                if (os != NULL) append_stmt(p, stmts, cnt, cap, os);
                continue;
            }
            val = fm->default_init->kind == WASMICC_CXEXPR_BRACED_INIT
                ? materialize_braced_arg(p, fm->default_init, fm->type) : fm->default_init;
        } else if (fm->type != NULL &&
                   (fm->type->kind == WASMICC_CX_STRUCT || fm->type->kind == WASMICC_CX_UNION) &&
                   fm->type->cls != NULL && (fm->type->cls->has_user_ctor || fm->type->cls->def_ctor_sym != NULL)) {
            wasmicc_cx_expr *th = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
            wasmicc_cx_expr *mem = alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
            wasmicc_cx_stmt *os;
            th->as.ident.sym = this_sym;
            th->type = this_sym->type;
            mem->as.member.base = th;
            mem->as.member.field_name = fm->name;
            mem->as.member.field = wasmicc_c_type_find_field(rec->c_type, fm->name);
            mem->as.member.is_arrow = 1;
            mem->type = fm->type;
            os = emit_object_init_stmts(p, make_addr_of(p, mem, sp), fm->type, NULL, 0u, sp);
            if (os != NULL) append_stmt(p, stmts, cnt, cap, os);
            continue;
        }
        if (val != NULL) {
            wasmicc_cx_expr *th = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
            wasmicc_cx_expr *mem = alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
            wasmicc_cx_expr *asn = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            wasmicc_cx_stmt *es = alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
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
            append_stmt(p, stmts, cnt, cap, es);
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
    push_scope_kind(p, CXSCOPE_FUNC);

    if (!m->is_static) {
        const wasmicc_cx_type *rt = m->is_const_method
            ? wasmicc_cx_type_qual(p->arena, rec, 1, 0) : rec;
        const wasmicc_cx_type *tpt = wasmicc_cx_type_ptr(p->arena, rt);
        wasmicc_cx_sym *ts = insert_sym(p, "this", tpt, WASMICC_CXSYM_PARAM, sym->span);
        params[0] = ts;
        p->cur_this_sym = ts;
        for (k = 0u; k < fty->param_count; ++k) {
            const char *pn = (m->param_names != NULL && k < m->param_count) ? m->param_names[k] : NULL;
            if (pn == NULL) pn = fmt_temp_name(p, "_arg", p->temp_counter++);
            params[k + 1u] = insert_sym(p, pn, fty->params[k], WASMICC_CXSYM_PARAM, sym->span);
        }
    } else {
        p->cur_this_sym = NULL;
        for (k = 0u; k < fty->param_count; ++k) {
            const char *pn = (m->param_names != NULL && k < m->param_count) ? m->param_names[k] : NULL;
            if (pn == NULL) pn = fmt_temp_name(p, "_arg", p->temp_counter++);
            params[k] = insert_sym(p, pn, fty->params[k], WASMICC_CXSYM_PARAM, sym->span);
        }
    }

    if (m->kind == WASMICC_CXMEM_CTOR && params != NULL) {
        emit_ctor_prologue(p, rec, params[0], m->init_start, m->init_end,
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
    body = parse_block(p);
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
            wasmicc_cx_expr *th = alloc_expr(p, WASMICC_CXEXPR_IDENT, sym->span);
            wasmicc_cx_expr *vstore;
            th->as.ident.sym = params[0];
            th->type = params[0]->type;
            vstore = emit_vptr_store_expr(p, th, rec, sym->span);
            if (vstore != NULL) {
                wasmicc_cx_stmt *vs = alloc_stmt(p, WASMICC_CXSTMT_EXPR, sym->span);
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
                wasmicc_cx_expr *th = alloc_expr(p, WASMICC_CXEXPR_IDENT, sym->span);
                wasmicc_cx_expr *mem = alloc_expr(p, WASMICC_CXEXPR_MEMBER, sym->span);
                wasmicc_cx_stmt *fd;
                th->as.ident.sym = params[0];
                th->type = params[0]->type;
                mem->as.member.base = th;
                mem->as.member.field_name = fm->name;
                mem->as.member.field = wasmicc_c_type_find_field(rec->c_type, fm->name);
                mem->as.member.is_arrow = 1;
                mem->type = fm->type;
                fd = emit_dtor_call_stmt(p, make_addr_of(p, mem, sym->span), fm->type, sym->span);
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
            wasmicc_cx_expr *th = alloc_expr(p, WASMICC_CXEXPR_IDENT, sym->span);
            wasmicc_cx_expr *bptr;
            wasmicc_cx_expr **bargs = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_expr *));
            wasmicc_cx_stmt *bd = alloc_stmt(p, WASMICC_CXSTMT_EXPR, sym->span);
            size_t nc = body->as.block.count + 1u;
            wasmicc_cx_stmt **ns = (wasmicc_cx_stmt **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_stmt *));
            th->as.ident.sym = params[0];
            th->type = params[0]->type;
            bptr = adjust_ptr_offset(p, th, wasmicc_cx_type_ptr(p->arena, rec->cls->base_class),
                                     (int32_t)rec->cls->base_offset, sym->span);
            bargs[0] = bptr;
            bd->as.expr_stmt.expr = make_call_expr(p, rec->cls->base_class->cls->dtor_sym, bargs, 1u, sym->span);
            if (body->as.block.count > 0u) {
                memcpy(ns, body->as.block.stmts, body->as.block.count * sizeof(wasmicc_cx_stmt *));
            }
            ns[body->as.block.count] = bd;
            body->as.block.stmts = ns;
            body->as.block.count = nc;
        }
    }

    pop_scope(p);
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
    if (p->cur_tu != NULL && p->cur_tu_cap != NULL) append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
}

static void ensure_implicit_ctor(cx_parser *p, wasmicc_cx_type *rec, wasmicc_span sp)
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
        emit_ctor_prologue(p, rec, this_sym, 0u, 0u, &stmts, &cnt, &cap, sp);
        blk = alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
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
        if (p->cur_tu != NULL && p->cur_tu_cap != NULL) append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
        if (def_user_ctor == NULL) {
            ci->def_ctor_sym = csym;
            cm = add_class_member(p, ci);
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

static wasmicc_cx_expr *try_overloaded_op(
    cx_parser *p, const char *opname, wasmicc_cx_expr **args, size_t acnt, wasmicc_span sp);

static wasmicc_cx_type *deduce_ctad_class(
    cx_parser *p, cx_template_def *td, wasmicc_cx_expr **cargs, size_t cacnt, wasmicc_span sp);
static wasmicc_cx_member *add_class_member(cx_parser *p, wasmicc_cx_class_info *ci);
static int cx_type_is_record(const wasmicc_cx_type *ty);
static wasmicc_cx_expr *make_addr_of(cx_parser *p, wasmicc_cx_expr *e, wasmicc_span sp);
static wasmicc_cx_expr *adjust_ptr_offset(
    cx_parser *p, wasmicc_cx_expr *ptr, const wasmicc_cx_type *target_ptr_ty,
    int32_t delta, wasmicc_span sp);
static wasmicc_cx_stmt *emit_object_init_stmts_ex(
    cx_parser *p, wasmicc_cx_expr *obj_addr, const wasmicc_cx_type *ty,
    wasmicc_cx_expr **args, size_t acnt, int allow_explicit, wasmicc_span sp);
static wasmicc_cx_expr *emit_vptr_store_expr(
    cx_parser *p, wasmicc_cx_expr *this_ptr, const wasmicc_cx_type *rec, wasmicc_span sp);
static void append_stmt(cx_parser *p, wasmicc_cx_stmt ***arr, size_t *cnt, size_t *cap, wasmicc_cx_stmt *s);
static void append_tu_decl(cx_parser *p, wasmicc_cx_tu *tu, wasmicc_cx_decl *d, size_t *cap);

static int type_needs_copy_move_ctor(const wasmicc_cx_type *ty, int is_move)
{
    size_t i;
    if (ty == NULL) return 0;
    if (ty->unqual_self != NULL) ty = ty->unqual_self;
    if (ty->kind == WASMICC_CX_ARRAY) return type_needs_copy_move_ctor(ty->elem, is_move);
    if ((ty->kind != WASMICC_CX_STRUCT && ty->kind != WASMICC_CX_UNION) || ty->cls == NULL) return 0;
    if (ty->cls->has_vtable) return 1;
    if (is_move) {
        if (ty->cls->has_user_move_ctor || ty->cls->move_ctor_sym != NULL ||
            ty->cls->has_user_copy_ctor || ty->cls->copy_ctor_sym != NULL) return 1;
    } else {
        if (ty->cls->has_user_copy_ctor || ty->cls->copy_ctor_sym != NULL) return 1;
    }
    if (ty->cls->base_class != NULL && type_needs_copy_move_ctor(ty->cls->base_class, is_move)) return 1;
    for (i = 0u; i < ty->cls->member_count; ++i) {
        const wasmicc_cx_member *m = &ty->cls->members[i];
        if (m->kind == WASMICC_CXMEM_FIELD && m->owner_class == NULL &&
            type_needs_copy_move_ctor(m->type, is_move)) {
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

static wasmicc_cx_expr *make_xvalue_wrap(cx_parser *p, wasmicc_cx_expr *lval, wasmicc_span sp)
{
    wasmicc_cx_expr *d = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
    d->as.unary.op = WASMICC_CUNOP_DEREF;
    d->as.unary.operand = make_addr_of(p, lval, sp);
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
        wasmicc_cx_expr *th_b = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        wasmicc_cx_expr *o_id = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        wasmicc_cx_expr *o_dr = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
        wasmicc_cx_expr *bm = alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
        wasmicc_cx_expr *bptr, *rhs_arg;
        wasmicc_cx_stmt *bos;
        th_b->as.ident.sym = this_sym; th_b->type = this_pt;
        o_id->as.ident.sym = o_sym; o_id->type = o_ref;
        o_dr->as.unary.op = WASMICC_CUNOP_DEREF; o_dr->as.unary.operand = o_id; o_dr->type = o_ref->pointee;
        bm->as.member.base = o_dr; bm->as.member.field_name = "__base";
        bm->as.member.field = wasmicc_c_type_find_field(rec->c_type, "__base");
        bm->type = ci->base_class;
        rhs_arg = is_move ? make_xvalue_wrap(p, bm, sp) : bm;
        bptr = adjust_ptr_offset(p, th_b, wasmicc_cx_type_ptr(p->arena, ci->base_class),
                                 (int32_t)ci->base_offset, sp);
        bos = emit_object_init_stmts_ex(p, bptr, ci->base_class, &rhs_arg, 1u, 1, sp);
        if (bos != NULL) append_stmt(p, &stmts, &cnt, &cap, bos);
    }
    if (ci->has_vtable && ci->vtable_sym != NULL) {
        wasmicc_cx_expr *th_v = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        wasmicc_cx_expr *vstore;
        th_v->as.ident.sym = this_sym; th_v->type = this_pt;
        vstore = emit_vptr_store_expr(p, th_v, rec, sp);
        if (vstore != NULL) {
            wasmicc_cx_stmt *vs = alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
            vs->as.expr_stmt.expr = vstore;
            append_stmt(p, &stmts, &cnt, &cap, vs);
        }
    }
    for (i = 0u; i < ci->member_count; ++i) {
        const wasmicc_cx_member *fm = &ci->members[i];
        const wasmicc_c_field *cf;
        wasmicc_cx_expr *th, *lhs_m, *o_id, *o_dr, *rhs_m;
        if (fm->kind != WASMICC_CXMEM_FIELD || fm->name == NULL || fm->owner_class != NULL) continue;
        cf = wasmicc_c_type_find_field(rec->c_type, fm->name);
        if (cf == NULL) continue;
        th = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        th->as.ident.sym = this_sym; th->type = this_pt;
        lhs_m = alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
        lhs_m->as.member.base = th; lhs_m->as.member.field_name = fm->name;
        lhs_m->as.member.field = cf; lhs_m->as.member.is_arrow = 1; lhs_m->type = fm->type;

        o_id = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        o_id->as.ident.sym = o_sym; o_id->type = o_ref;
        o_dr = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
        o_dr->as.unary.op = WASMICC_CUNOP_DEREF; o_dr->as.unary.operand = o_id; o_dr->type = o_ref->pointee;
        rhs_m = alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
        rhs_m->as.member.base = o_dr; rhs_m->as.member.field_name = fm->name;
        rhs_m->as.member.field = cf; rhs_m->type = fm->type;

        if (fm->type != NULL && cx_type_is_record(fm->type) && type_needs_copy_move_ctor(fm->type, is_move)) {
            wasmicc_cx_expr *arg = is_move ? make_xvalue_wrap(p, rhs_m, sp) : rhs_m;
            wasmicc_cx_stmt *os = emit_object_init_stmts_ex(
                p, make_addr_of(p, lhs_m, sp), fm->type, &arg, 1u, 1, sp);
            if (os != NULL) append_stmt(p, &stmts, &cnt, &cap, os);
        } else if (fm->type != NULL && fm->type->kind == WASMICC_CX_ARRAY &&
                   fm->type->elem != NULL && cx_type_is_record(fm->type->elem) &&
                   type_needs_copy_move_ctor(fm->type->elem, is_move)) {
            uint32_t k;
            for (k = 0u; k < fm->type->array_len; ++k) {
                wasmicc_cx_expr *idx = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                wasmicc_cx_expr *le = alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
                wasmicc_cx_expr *re = alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
                wasmicc_cx_expr *arg;
                wasmicc_cx_stmt *os;
                idx->as.int_lit.val = (int64_t)k; idx->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                le->as.index_op.base = lhs_m; le->as.index_op.index = idx; le->type = fm->type->elem;
                re->as.index_op.base = rhs_m; re->as.index_op.index = idx; re->type = fm->type->elem;
                arg = is_move ? make_xvalue_wrap(p, re, sp) : re;
                os = emit_object_init_stmts_ex(
                    p, make_addr_of(p, le, sp), fm->type->elem, &arg, 1u, 1, sp);
                if (os != NULL) append_stmt(p, &stmts, &cnt, &cap, os);
            }
        } else if (fm->type != NULL && fm->type->kind != WASMICC_CX_ARRAY) {
            wasmicc_cx_expr *asn = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            wasmicc_cx_stmt *es = alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
            asn->as.binary.op = WASMICC_CBIN_ASSIGN;
            asn->as.binary.lhs = lhs_m; asn->as.binary.rhs = rhs_m; asn->type = fm->type;
            es->as.expr_stmt.expr = asn;
            append_stmt(p, &stmts, &cnt, &cap, es);
        }
    }
    blk = alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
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
    if (p->cur_tu != NULL && p->cur_tu_cap != NULL) append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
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
        wasmicc_cx_expr *th_b = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        wasmicc_cx_expr *bptr, *lb, *o_id, *o_dr, *rb, *rhs_arg, *op_args[2], *res;
        wasmicc_cx_stmt *es = alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
        th_b->as.ident.sym = this_sym; th_b->type = this_pt;
        bptr = adjust_ptr_offset(p, th_b, wasmicc_cx_type_ptr(p->arena, ci->base_class),
                                 (int32_t)ci->base_offset, sp);
        lb = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
        lb->as.unary.op = WASMICC_CUNOP_DEREF; lb->as.unary.operand = bptr; lb->type = ci->base_class;
        o_id = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp); o_id->as.ident.sym = o_sym; o_id->type = o_ref;
        o_dr = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
        o_dr->as.unary.op = WASMICC_CUNOP_DEREF; o_dr->as.unary.operand = o_id; o_dr->type = o_ref->pointee;
        rb = alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
        rb->as.member.base = o_dr; rb->as.member.field_name = "__base";
        rb->as.member.field = wasmicc_c_type_find_field(rec->c_type, "__base");
        rb->type = ci->base_class;
        rhs_arg = is_move ? make_xvalue_wrap(p, rb, sp) : rb;
        op_args[0] = lb; op_args[1] = rhs_arg;
        res = try_overloaded_op(p, "operator=", op_args, 2u, sp);
        if (res == NULL) {
            res = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            res->as.binary.op = WASMICC_CBIN_ASSIGN; res->as.binary.lhs = lb; res->as.binary.rhs = rb;
            res->type = ci->base_class;
        }
        es->as.expr_stmt.expr = res;
        append_stmt(p, &stmts, &cnt, &cap, es);
    }

    for (i = 0u; i < ci->member_count; ++i) {
        const wasmicc_cx_member *fm = &ci->members[i];
        const wasmicc_c_field *cf;
        wasmicc_cx_expr *th, *lhs_m, *o_id, *o_dr, *rhs_m;
        if (fm->kind != WASMICC_CXMEM_FIELD || fm->name == NULL || fm->owner_class != NULL) continue;
        cf = wasmicc_c_type_find_field(rec->c_type, fm->name);
        if (cf == NULL || fm->type == NULL || wasmicc_cx_type_is_ref(fm->type)) continue;
        th = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp); th->as.ident.sym = this_sym; th->type = this_pt;
        lhs_m = alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
        lhs_m->as.member.base = th; lhs_m->as.member.field_name = fm->name;
        lhs_m->as.member.field = cf; lhs_m->as.member.is_arrow = 1; lhs_m->type = fm->type;

        o_id = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp); o_id->as.ident.sym = o_sym; o_id->type = o_ref;
        o_dr = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
        o_dr->as.unary.op = WASMICC_CUNOP_DEREF; o_dr->as.unary.operand = o_id; o_dr->type = o_ref->pointee;
        rhs_m = alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
        rhs_m->as.member.base = o_dr; rhs_m->as.member.field_name = fm->name;
        rhs_m->as.member.field = cf; rhs_m->type = fm->type;

        if (cx_type_is_record(fm->type)) {
            wasmicc_cx_expr *op_args[2], *res;
            wasmicc_cx_stmt *es = alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
            op_args[0] = lhs_m;
            op_args[1] = is_move ? make_xvalue_wrap(p, rhs_m, sp) : rhs_m;
            res = try_overloaded_op(p, "operator=", op_args, 2u, sp);
            if (res == NULL) {
                res = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
                res->as.binary.op = WASMICC_CBIN_ASSIGN; res->as.binary.lhs = lhs_m; res->as.binary.rhs = rhs_m;
                res->type = fm->type;
            }
            es->as.expr_stmt.expr = res;
            append_stmt(p, &stmts, &cnt, &cap, es);
        } else if (fm->type->kind == WASMICC_CX_ARRAY && fm->type->elem != NULL &&
                   fm->type->elem->kind != WASMICC_CX_ARRAY) {
            uint32_t k;
            for (k = 0u; k < fm->type->array_len; ++k) {
                wasmicc_cx_expr *idx = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                wasmicc_cx_expr *le = alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
                wasmicc_cx_expr *re = alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
                wasmicc_cx_expr *op_args[2], *res;
                wasmicc_cx_stmt *es = alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
                idx->as.int_lit.val = (int64_t)k; idx->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                le->as.index_op.base = lhs_m; le->as.index_op.index = idx; le->type = fm->type->elem;
                re->as.index_op.base = rhs_m; re->as.index_op.index = idx; re->type = fm->type->elem;
                if (cx_type_is_record(fm->type->elem)) {
                    op_args[0] = le; op_args[1] = is_move ? make_xvalue_wrap(p, re, sp) : re;
                    res = try_overloaded_op(p, "operator=", op_args, 2u, sp);
                } else {
                    res = NULL;
                }
                if (res == NULL) {
                    res = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
                    res->as.binary.op = WASMICC_CBIN_ASSIGN; res->as.binary.lhs = le; res->as.binary.rhs = re;
                    res->type = fm->type->elem;
                }
                es->as.expr_stmt.expr = res;
                append_stmt(p, &stmts, &cnt, &cap, es);
            }
        } else {
            wasmicc_cx_expr *asn = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            wasmicc_cx_stmt *es = alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
            asn->as.binary.op = WASMICC_CBIN_ASSIGN; asn->as.binary.lhs = lhs_m; asn->as.binary.rhs = rhs_m;
            asn->type = fm->type;
            es->as.expr_stmt.expr = asn;
            append_stmt(p, &stmts, &cnt, &cap, es);
        }
    }

    ret_th = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    ret_th->as.ident.sym = this_sym; ret_th->type = this_pt;
    ret_s = alloc_stmt(p, WASMICC_CXSTMT_RETURN, sp);
    ret_s->as.ret_stmt.expr = ret_th;
    append_stmt(p, &stmts, &cnt, &cap, ret_s);

    blk = alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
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
    if (p->cur_tu != NULL && p->cur_tu_cap != NULL) append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
}

static void ensure_implicit_special_members(cx_parser *p, wasmicc_cx_type *rec, wasmicc_span sp)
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
            wasmicc_cx_member *cm = add_class_member(p, ci);
            if (cm != NULL) {
                cm->kind = WASMICC_CXMEM_CTOR; cm->access = WASMICC_CXACC_PUBLIC;
                cm->name = cname; cm->type = u_fty; cm->is_deleted = 1;
            }
        } else if (type_needs_copy_move_ctor(rec, 0)) {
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
            cm = add_class_member(p, ci);
            if (cm != NULL) {
                cm->kind = WASMICC_CXMEM_CTOR; cm->access = WASMICC_CXACC_PUBLIC;
                cm->name = cname; cm->type = u_fty; cm->sym = csym; cm->is_defaulted = 1;
            }
        }
    }

    /* 3. Implicit move constructor */
    if (!ci->has_user_move_ctor && !ci->has_user_copy_ctor &&
        !ci->has_user_copy_assign && !ci->has_user_move_assign && !ci->has_user_dtor &&
        type_needs_copy_move_ctor(rec, 1)) {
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
        cm = add_class_member(p, ci);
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
            cm = add_class_member(p, ci);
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
            cm = add_class_member(p, ci);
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
        cm = add_class_member(p, ci);
        if (cm != NULL) {
            cm->kind = WASMICC_CXMEM_METHOD; cm->access = WASMICC_CXACC_PUBLIC;
            cm->name = "operator="; cm->type = u_fty; cm->sym = msym; cm->is_defaulted = 1;
        }
    }
}

static const wasmicc_cx_type *parse_record_spec_into(
    cx_parser *p, int is_union, int is_class, wasmicc_cx_type *pre_rec)
{
    wasmicc_span sp = peek(p)->span;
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
    } else if (peek(p)->kind == WASMICC_TOK_IDENT) {
        tag = advance(p)->text;
        short_tag = tag;
    }
    if (tok_is_ident_str(peek(p), "final") &&
        (peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
         (peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_COLON ||
          peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LBRACE))) {
        advance(p);
        cls_final = 1;
    }
    if (at_punct(p, WASMICC_CPPPUNCT_COLON)) {
        advance(p);
        if (match_kw(p, WASMICC_CPPKW_VIRTUAL)) {
            error_always(p, peek(p)->span, "virtual inheritance is not supported", NULL);
        } else {
            int base_cnt = 0;
            while (!at_eof(p) && !at_punct(p, WASMICC_CPPPUNCT_LBRACE) && !at_punct(p, WASMICC_CPPPUNCT_SEMI)) {
                if (match_kw(p, WASMICC_CPPKW_PUBLIC)) {
                    if (base_cnt == 0) base_acc = WASMICC_CXACC_PUBLIC;
                    continue;
                }
                if (match_kw(p, WASMICC_CPPKW_PROTECTED)) {
                    if (base_cnt == 0) base_acc = WASMICC_CXACC_PROTECTED;
                    continue;
                }
                if (match_kw(p, WASMICC_CPPKW_PRIVATE)) {
                    if (base_cnt == 0) base_acc = WASMICC_CXACC_PRIVATE;
                    continue;
                }
                if (match_kw(p, WASMICC_CPPKW_VIRTUAL)) {
                    error_always(p, peek(p)->span, "virtual inheritance is not supported", NULL);
                    break;
                }
                if (match_punct(p, WASMICC_CPPPUNCT_COMMA)) {
                    base_cnt++;
                    continue;
                }
                if (peek(p)->kind == WASMICC_TOK_IDENT || at_punct(p, WASMICC_CPPPUNCT_COLONCOLON)) {
                    wasmicc_cx_sym *qsym = NULL;
                    const wasmicc_cx_type *qet = NULL;
                    int64_t qev = 0;
                    int qiev = 0;
                    size_t qend = 0u;
                    int qgt = 0;
                    const wasmicc_cx_type *bt = NULL;
                    size_t b_start = p->pos;
                    if (resolve_qualified_mut(p, p->pos, &qend, &qgt, &qsym, &qet, &qev, &qiev) &&
                        qsym != NULL && qsym->kind == WASMICC_CXSYM_TYPEDEF) {
                        bt = qsym->type;
                        p->pos = qend;
                        p->pending_gt = qgt;
                    } else if (peek(p)->kind == WASMICC_TOK_IDENT) {
                        const cx_tpack_binding *btp = lookup_tpack(p, peek(p)->text);
                        cx_template_def *btd = lookup_template(p, peek(p)->text);
                        if (btp != NULL && peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                            peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_ELLIPSIS) {
                            advance(p);
                            advance(p);
                            if (btp->count > 1u) base_cnt = (int)btp->count;
                            else if (btp->count == 1u) {
                                bt = btp->elems[0].type;
                                if (bt != NULL && bt->unqual_self != NULL) bt = bt->unqual_self;
                                if (base_cnt == 0) { base_cnt = 1; base_ty = bt; }
                            }
                            continue;
                        }
                        if (btd != NULL && (btd->kind == CXTMPL_CLASS || btd->kind == CXTMPL_ALIAS) &&
                            peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                            peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LT) {
                            wasmicc_span bsp = advance(p)->span;
                            bt = parse_and_instantiate_tmpl_type(p, btd, bsp);
                        } else {
                            const char *bname = advance(p)->text;
                            bt = lookup_tag(p, bname);
                            if (bt == NULL) {
                                wasmicc_cx_sym *bsym = lookup_sym(p, bname);
                                if (bsym != NULL && bsym->kind == WASMICC_CXSYM_TYPEDEF) bt = bsym->type;
                            }
                        }
                    } else {
                        advance(p);
                    }
                    if (match_punct(p, WASMICC_CPPPUNCT_ELLIPSIS) && p->pack_elem_cursor < 0) {
                        size_t b_end = p->pos - 1u;
                        size_t n = 0u, ei;
                        int saved_cur = p->pack_elem_cursor;
                        if (find_pack_len_in_range(p, b_start, b_end, &n)) {
                            for (ei = 0u; ei < n; ++ei) {
                                const wasmicc_cx_type *ebt;
                                p->pos = b_start;
                                p->pack_elem_cursor = (int)ei;
                                ebt = parse_typename(p);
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
                            error_always(p, sp, "cannot derive from 'final' base class", NULL);
                        }
                    }
                } else {
                    advance(p);
                }
            }
            if (base_cnt > 1) {
                error_always(p, sp, "multiple inheritance is not supported", NULL);
            }
        }
    }

    if (ty == NULL && tag != NULL) {
        ty = lookup_tag(p, tag);
    }
    if (ty == NULL) {
        ty = wasmicc_cx_type_record(p->arena, tag, is_union);
        if (tag != NULL) insert_tag(p, tag, ty, sp);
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
            collect_ns_parts(p->cur_ns, outer, &ocnt);
        }
        if (p->cur_func_name != NULL && p->cur_class == NULL && ocnt < 15u) {
            outer[ocnt++] = fmt_temp_name(p, p->cur_func_name, p->temp_counter++);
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

    if (match_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        wasmicc_c_field *c_fields = NULL;
        const wasmicc_cx_type **f_cx = NULL;
        size_t fcnt = 0u, fcap = 0u;
        wasmicc_cx_access access = is_class ? WASMICC_CXACC_PRIVATE : WASMICC_CXACC_PUBLIC;
        const wasmicc_cx_type *saved_cls = p->cur_class;
        size_t i;

        p->cur_class = ty;
        push_scope(p);
        p->scope->class_scope = ty;
        if (short_tag != NULL && ty->tmpl_def != NULL) {
            insert_sym(p, short_tag, ty, WASMICC_CXSYM_TYPEDEF, sp);
        }

        while (!at_eof(p) && !at_punct(p, WASMICC_CPPPUNCT_RBRACE)) {
            size_t loop_start = p->pos;
            if (match_punct(p, WASMICC_CPPPUNCT_SEMI)) continue;
            if (match_kw(p, WASMICC_CPPKW_PUBLIC)) {
                expect_punct(p, WASMICC_CPPPUNCT_COLON, "expected ':'", "insert ':'");
                access = WASMICC_CXACC_PUBLIC;
                continue;
            }
            if (match_kw(p, WASMICC_CPPKW_PROTECTED)) {
                expect_punct(p, WASMICC_CPPPUNCT_COLON, "expected ':'", "insert ':'");
                access = WASMICC_CXACC_PROTECTED;
                continue;
            }
            if (match_kw(p, WASMICC_CPPKW_PRIVATE)) {
                expect_punct(p, WASMICC_CPPPUNCT_COLON, "expected ':'", "insert ':'");
                access = WASMICC_CXACC_PRIVATE;
                continue;
            }
            if (at_kw(p, WASMICC_CPPKW_TEMPLATE)) {
                parse_template_in_class(p, ty, access);
                continue;
            }
            if (match_kw(p, WASMICC_CPPKW_FRIEND)) {
                if (match_kw(p, WASMICC_CPPKW_CLASS) || match_kw(p, WASMICC_CPPKW_STRUCT)) {
                    int f_is_cls = (peek_n(p, -1)->subkind == WASMICC_CPPKW_CLASS);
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
                    expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                } else {
                    cx_decl_specs fds;
                    cx_declarator fdecl;
                    parse_decl_specs(p, &fds);
                    parse_declarator(p, fds.type, 0, &fdecl);
                    if (fdecl.name != NULL && ty->cls != NULL) {
                        size_t nc = ty->cls->friend_func_count + 1u;
                        const char **nf = (const char **)wasmicc_arena_alloc(p->arena, nc * sizeof(const char *));
                        if (ty->cls->friend_func_count > 0u) {
                            memcpy(nf, ty->cls->friend_funcs, ty->cls->friend_func_count * sizeof(const char *));
                        }
                        nf[ty->cls->friend_func_count++] = fdecl.name;
                        ty->cls->friend_funcs = nf;
                    }
                    if (at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                        size_t bs = 0u, be = 0u;
                        skip_braced_range(p, &bs, &be);
                    } else {
                        expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                    }
                }
                continue;
            }
            if (match_kw(p, WASMICC_CPPKW_USING)) {
                if (peek(p)->kind == WASMICC_TOK_IDENT && peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                    peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_ASSIGN) {
                    const char *aname = advance(p)->text;
                    wasmicc_span asp = peek_n(p, -1)->span;
                    const wasmicc_cx_type *aty;
                    wasmicc_cx_sym *asym;
                    wasmicc_cx_member *cm;
                    advance(p); /* '=' */
                    aty = parse_typename(p);
                    asym = insert_sym(p, aname, aty, WASMICC_CXSYM_TYPEDEF, asp);
                    cm = add_class_member(p, ty->cls);
                    if (cm != NULL) {
                        cm->kind = WASMICC_CXMEM_TYPEDEF;
                        cm->access = access;
                        cm->name = aname;
                        cm->type = aty;
                        cm->sym = asym;
                    }
                    expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                } else if (peek(p)->kind == WASMICC_TOK_IDENT && peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                           peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_COLONCOLON &&
                           peek_n(p, 2u)->kind == WASMICC_TOK_IDENT) {
                    const char *bname = advance(p)->text;
                    const char *mname;
                    const wasmicc_cx_type *bty = lookup_tag(p, bname);
                    advance(p); /* '::' */
                    mname = advance(p)->text;
                    expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                    if (bty != NULL && bty->cls != NULL && cx_is_derived(ty, bty)) {
                        size_t k;
                        for (k = 0u; k < bty->cls->member_count; ++k) {
                            const wasmicc_cx_member *bm = &bty->cls->members[k];
                            if (bm->name != NULL && strcmp(bm->name, mname) == 0 &&
                                bm->kind != WASMICC_CXMEM_CTOR && bm->kind != WASMICC_CXMEM_DTOR) {
                                wasmicc_cx_member *cm = add_class_member(p, ty->cls);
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
                    sync_stmt(p);
                }
                continue;
            }

            /* Destructor: ~Tag() */
            if (at_punct(p, WASMICC_CPPPUNCT_TILDE) ||
                (at_kw(p, WASMICC_CPPKW_VIRTUAL) && peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                 peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_TILDE)) {
                wasmicc_span dsp = peek(p)->span;
                wasmicc_cx_type *this_pt;
                const wasmicc_cx_type *c_fty, *u_fty;
                wasmicc_cx_sym *dsym;
                wasmicc_cx_member *cm;
                int dtor_virt = match_kw(p, WASMICC_CPPKW_VIRTUAL);
                int dtor_ov = 0, dtor_fin = 0;
                advance(p); /* '~' */
                if (peek(p)->kind == WASMICC_TOK_IDENT) advance(p);
                expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
                if (at_kw(p, WASMICC_CPPKW_VOID)) advance(p);
                expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
                if (match_kw(p, WASMICC_CPPKW_NOEXCEPT)) {
                    if (at_punct(p, WASMICC_CPPPUNCT_LPAREN)) skip_balanced_any_parens(p, WASMICC_CPPPUNCT_LPAREN, WASMICC_CPPPUNCT_RPAREN);
                }
                while (tok_is_ident_str(peek(p), "override") || tok_is_ident_str(peek(p), "final")) {
                    if (tok_is_ident_str(peek(p), "override")) dtor_ov = 1;
                    else dtor_fin = 1;
                    advance(p);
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
                cm = add_class_member(p, ty->cls);
                cm->kind = WASMICC_CXMEM_DTOR;
                cm->access = access;
                cm->name = dsym->name;
                cm->type = u_fty;
                cm->sym = dsym;
                cm->is_virtual = dtor_virt;
                cm->is_override = dtor_ov;
                cm->is_final = dtor_fin;
                if (match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
                    if (match_kw(p, WASMICC_CPPKW_DEFAULT)) cm->is_defaulted = 1;
                    else if (match_kw(p, WASMICC_CPPKW_DELETE)) { cm->is_deleted = 1; ty->cls->dtor_sym = NULL; }
                    else if (is_pure_zero_tok(peek(p))) { advance(p); cm->is_pure_virtual = 1; }
                    expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                } else if (at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                    skip_braced_range(p, &cm->body_start, &cm->body_end);
                } else {
                    expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                }
                continue;
            }

            /* Conversion operator: [explicit] operator Type() [const] [&|&&] */
            if (at_kw(p, WASMICC_CPPKW_OPERATOR) ||
                (at_kw(p, WASMICC_CPPKW_EXPLICIT) && peek_n(p, 1u)->kind == WASMICC_TOK_KEYWORD &&
                 peek_n(p, 1u)->subkind == WASMICC_CPPKW_OPERATOR)) {
                int saw_exp = match_kw(p, WASMICC_CPPKW_EXPLICIT);
                wasmicc_span osp = advance(p)->span; /* 'operator' */
                cx_decl_specs cds;
                const wasmicc_cx_type *target_ty;
                int is_const_m = 0, rq = 0;
                const wasmicc_cx_type *rt, *this_pt, *u_fty, *c_fty;
                wasmicc_cx_sym *msym;
                wasmicc_cx_member *cm;
                parse_decl_specs(p, &cds);
                target_ty = cds.type;
                while (at_punct(p, WASMICC_CPPPUNCT_STAR) || at_punct(p, WASMICC_CPPPUNCT_AMP) ||
                       at_punct(p, WASMICC_CPPPUNCT_ANDAND)) {
                    if (match_punct(p, WASMICC_CPPPUNCT_AMP)) {
                        target_ty = wasmicc_cx_type_lref(p->arena, target_ty);
                    } else if (match_punct(p, WASMICC_CPPPUNCT_ANDAND)) {
                        target_ty = wasmicc_cx_type_rref(p->arena, target_ty);
                    } else {
                        int pc = 0, pv = 0;
                        advance(p);
                        while (at_kw(p, WASMICC_CPPKW_CONST) || at_kw(p, WASMICC_CPPKW_VOLATILE)) {
                            if (match_kw(p, WASMICC_CPPKW_CONST)) pc = 1;
                            if (match_kw(p, WASMICC_CPPKW_VOLATILE)) pv = 1;
                        }
                        target_ty = wasmicc_cx_type_ptr(p->arena, target_ty);
                        if (pc || pv) target_ty = wasmicc_cx_type_qual(p->arena, target_ty, pc, pv);
                    }
                }
                expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
                if (at_kw(p, WASMICC_CPPKW_VOID)) advance(p);
                expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
                is_const_m = match_kw(p, WASMICC_CPPKW_CONST);
                if (match_punct(p, WASMICC_CPPPUNCT_AMP)) rq = 1;
                else if (match_punct(p, WASMICC_CPPPUNCT_ANDAND)) rq = 2;
                if (match_kw(p, WASMICC_CPPKW_NOEXCEPT)) {
                    if (at_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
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
                cm = add_class_member(p, ty->cls);
                cm->kind = WASMICC_CXMEM_METHOD;
                cm->access = access;
                cm->name = "operator$conv";
                cm->type = u_fty;
                cm->sym = msym;
                cm->is_const_method = is_const_m;
                cm->ref_qual = rq;
                cm->is_explicit = saw_exp;
                cm->is_conversion = 1;
                if (at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                    skip_braced_range(p, &cm->body_start, &cm->body_end);
                } else {
                    expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                }
                continue;
            }

            /* Constructor: [constexpr] [explicit] Tag(params...) */
            {
                size_t ctor_off = 0u;
                int saw_exp = 0, saw_ce = 0;
                int is_ctor = 0;
                while (ctor_off < 2u) {
                    const wasmicc_tok *ptk = peek_n(p, ctor_off);
                    if (ptk->kind == WASMICC_TOK_KEYWORD && ptk->subkind == WASMICC_CPPKW_EXPLICIT && !saw_exp) {
                        saw_exp = 1; ctor_off++;
                    } else if (ptk->kind == WASMICC_TOK_KEYWORD && ptk->subkind == WASMICC_CPPKW_CONSTEXPR && !saw_ce) {
                        saw_ce = 1; ctor_off++;
                    } else {
                        break;
                    }
                }
                is_ctor = (short_tag != NULL &&
                           peek_n(p, ctor_off)->kind == WASMICC_TOK_IDENT &&
                           strcmp(peek_n(p, ctor_off)->text, short_tag) == 0 &&
                           peek_n(p, ctor_off + 1u)->kind == WASMICC_TOK_PUNCT &&
                           peek_n(p, ctor_off + 1u)->subkind == WASMICC_CPPPUNCT_LPAREN);
                if (is_ctor) {
                    wasmicc_span csp = peek(p)->span;
                    cx_declarator cdecl;
                    const wasmicc_cx_type *this_pt = wasmicc_cx_type_ptr(p->arena, ty);
                    const wasmicc_cx_type **c_ptys;
                    const wasmicc_cx_type *u_fty, *c_fty;
                    wasmicc_cx_sym *csym;
                    wasmicc_cx_member *cm;
                    size_t k;
                    for (k = 0u; k < ctor_off; ++k) advance(p);
                    parse_declarator(p, wasmicc_cx_type_prim(WASMICC_CX_VOID), 0, &cdecl);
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
                    cm = add_class_member(p, ty->cls);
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
                    if (match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
                        if (match_kw(p, WASMICC_CPPKW_DEFAULT)) cm->is_defaulted = 1;
                        else if (match_kw(p, WASMICC_CPPKW_DELETE)) { cm->is_deleted = 1; csym->is_deleted = 1; }
                        expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                    } else {
                        if (match_punct(p, WASMICC_CPPPUNCT_COLON)) {
                            cm->init_start = p->pos;
                            while (!at_eof(p) && !at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                                if (peek(p)->kind == WASMICC_TOK_IDENT) advance(p);
                                if (at_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
                                    skip_balanced_any_parens(p, WASMICC_CPPPUNCT_LPAREN, WASMICC_CPPPUNCT_RPAREN);
                                } else if (at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                                    skip_balanced_any_parens(p, WASMICC_CPPPUNCT_LBRACE, WASMICC_CPPPUNCT_RBRACE);
                                } else if (!match_punct(p, WASMICC_CPPPUNCT_COMMA)) {
                                    advance(p);
                                }
                                if (match_punct(p, WASMICC_CPPPUNCT_COMMA)) continue;
                            }
                            cm->init_end = p->pos;
                        }
                        if (at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                            skip_braced_range(p, &cm->body_start, &cm->body_end);
                        } else {
                            expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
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
                parse_decl_specs(p, &fds);
                if (match_punct(p, WASMICC_CPPPUNCT_SEMI)) {
                    /* Nested struct/union/enum or anonymous struct/union field */
                    if (fds.type != NULL && (fds.type->kind == WASMICC_CX_STRUCT || fds.type->kind == WASMICC_CX_UNION)) {
                        if (fds.type->tag != NULL) {
                            wasmicc_cx_member *cm = add_class_member(p, ty->cls);
                            if (cm != NULL) {
                                cm->kind = WASMICC_CXMEM_TYPEDEF;
                                cm->access = access;
                                cm->name = fds.type->tag;
                                cm->type = fds.type;
                                cm->sym = lookup_sym_in(p->scope, fds.type->tag);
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
                    parse_declarator(p, fds.type, 0, &mdecl);
                    if (fds.is_typedef) {
                        wasmicc_cx_sym *tsym = insert_sym(p, mdecl.name, mdecl.type, WASMICC_CXSYM_TYPEDEF, mdecl.span);
                        wasmicc_cx_member *cm = add_class_member(p, ty->cls);
                        if (cm != NULL) {
                            cm->kind = WASMICC_CXMEM_TYPEDEF;
                            cm->access = access;
                            cm->name = mdecl.name;
                            cm->type = mdecl.type;
                            cm->sym = tsym;
                        }
                    } else if (mdecl.type != NULL && mdecl.type->kind == WASMICC_CX_FUNC) {
                        int is_const_m = (mdecl.type->is_const) || match_kw(p, WASMICC_CPPKW_CONST);
                        int rq = 0, is_ov = 0, is_fin = 0;
                        wasmicc_cx_sym *msym;
                        wasmicc_cx_member *cm;
                        const wasmicc_cx_type *c_fty;
                        if (match_punct(p, WASMICC_CPPPUNCT_AMP)) rq = 1;
                        else if (match_punct(p, WASMICC_CPPPUNCT_ANDAND)) rq = 2;
                        if (match_kw(p, WASMICC_CPPKW_NOEXCEPT)) {
                            if (at_punct(p, WASMICC_CPPPUNCT_LPAREN)) skip_balanced_any_parens(p, WASMICC_CPPPUNCT_LPAREN, WASMICC_CPPPUNCT_RPAREN);
                        }
                        while (tok_is_ident_str(peek(p), "override") || tok_is_ident_str(peek(p), "final")) {
                            if (tok_is_ident_str(peek(p), "override")) is_ov = 1;
                            else is_fin = 1;
                            advance(p);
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
                        cm = add_class_member(p, ty->cls);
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
                        if (match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
                            if (match_kw(p, WASMICC_CPPKW_DELETE)) { cm->is_deleted = 1; msym->is_deleted = 1; }
                            else if (match_kw(p, WASMICC_CPPKW_DEFAULT)) cm->is_defaulted = 1;
                            else if (is_pure_zero_tok(peek(p))) { advance(p); cm->is_pure_virtual = 1; }
                            expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                        } else if (at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                            skip_braced_range(p, &cm->body_start, &cm->body_end);
                        } else {
                            expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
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
                        if (match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
                            sinit = parse_initializer(p, &sty);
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
                                wasmicc_cx_expr *ci = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, mdecl.span);
                                ci->as.int_lit.val = ssym->const_int_val;
                                ci->type = sty;
                                d->init = ci;
                            } else {
                                d->init = sinit;
                            }
                            append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
                        }
                        cm = add_class_member(p, ty->cls);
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
                        if (match_punct(p, WASMICC_CPPPUNCT_COLON)) {
                            int64_t bval = 0;
                            wasmicc_cx_expr *be = parse_cond(p);
                            (void)cx_eval_int(be, &bval);
                            is_bf = 1;
                            bw = (uint8_t)bval;
                        } else if (match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
                            dinit = parse_assign(p);
                        } else if (match_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                            wasmicc_span bsp = peek_n(p, -1)->span;
                            wasmicc_cx_expr **elems = NULL;
                            size_t ecnt = 0u, ecap = 0u;
                            while (!at_eof(p) && !at_punct(p, WASMICC_CPPPUNCT_RBRACE)) {
                                wasmicc_cx_expr *el = parse_assign(p);
                                if (ecnt == ecap) {
                                    size_t nc = ecap == 0u ? 4u : ecap * 2u;
                                    wasmicc_cx_expr **ne = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_expr *));
                                    if (ecnt > 0u) memcpy(ne, elems, ecnt * sizeof(wasmicc_cx_expr *));
                                    elems = ne; ecap = nc;
                                }
                                elems[ecnt++] = el;
                                if (!match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
                            }
                            expect_punct(p, WASMICC_CPPPUNCT_RBRACE, "expected '}'", "insert '}'");
                            dinit = alloc_expr(p, WASMICC_CXEXPR_BRACED_INIT, bsp);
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
                        cm = add_class_member(p, ty->cls);
                        cm->kind = WASMICC_CXMEM_FIELD;
                        cm->access = access;
                        cm->name = mdecl.name;
                        cm->type = mdecl.type;
                        cm->default_init = dinit;
                    }
                    if (!match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
                }
                expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after class member", "insert ';'");
            }
next_class_member:
            if (p->panic) sync_stmt(p);
            if (p->pos == loop_start && !at_eof(p)) advance(p);
        }
        expect_punct(p, WASMICC_CPPPUNCT_RBRACE, "expected '}'", "insert '}'");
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
            ensure_implicit_dtor(p, ty, sp);
            build_class_vtable(p, ty, any_virt, sp);
            ensure_implicit_ctor(p, ty, sp);
            ensure_implicit_special_members(p, ty, sp);
            populate_implicit_dtor_body(p, ty, sp);
            for (i = 0u; i < ty->cls->member_count; ++i) {
                if (ty->cls->members[i].body_end > ty->cls->members[i].body_start) {
                    parse_method_body(p, ty, &ty->cls->members[i]);
                }
            }
        }
        pop_scope(p);
        p->cur_class = saved_cls;
    }
    return ty;
}

static const wasmicc_cx_type *parse_record_spec(cx_parser *p, int is_union, int is_class)
{
    return parse_record_spec_into(p, is_union, is_class, NULL);
}

static const wasmicc_cx_type *parse_enum_spec(cx_parser *p)
{
    wasmicc_span sp = peek(p)->span;
    int is_scoped = 0;
    const char *tag = NULL;
    wasmicc_cx_type *ty = NULL;
    const wasmicc_cx_type *underlying = wasmicc_cx_type_prim(WASMICC_CX_INT);

    if (match_kw(p, WASMICC_CPPKW_CLASS) || match_kw(p, WASMICC_CPPKW_STRUCT)) {
        is_scoped = 1;
    }
    if (peek(p)->kind == WASMICC_TOK_IDENT) {
        tag = advance(p)->text;
    }
    if (match_punct(p, WASMICC_CPPPUNCT_COLON)) {
        underlying = parse_typename(p);
    }
    if (tag != NULL) {
        ty = lookup_tag(p, tag);
    }
    if (ty == NULL || ty->kind != WASMICC_CX_ENUM) {
        const char *ns_p[16];
        size_t ns_c = 0u;
        collect_ns_parts(p->cur_ns, ns_p, &ns_c);
        ty = wasmicc_cx_type_enum(p->arena, tag, underlying, is_scoped);
        if (ns_c > 0u) {
            const char **cp = (const char **)wasmicc_arena_alloc(p->arena, ns_c * sizeof(const char *));
            memcpy(cp, ns_p, ns_c * sizeof(const char *));
            ty->ns_parts = cp;
            ty->ns_count = ns_c;
        }
        if (tag != NULL) insert_tag(p, tag, ty, sp);
    }
    if (match_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        int64_t next_val = 0;
        const char **enames = NULL;
        int64_t *evals = NULL;
        size_t ecnt = 0u, ecap = 0u;
        if (is_scoped) push_scope(p);
        while (!at_eof(p) && !at_punct(p, WASMICC_CPPPUNCT_RBRACE)) {
            const wasmicc_tok *et;
            wasmicc_cx_sym *esym;
            if (peek(p)->kind != WASMICC_TOK_IDENT) {
                error_at(p, peek(p)->span, "expected enumerator name", NULL);
                break;
            }
            et = advance(p);
            if (match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
                wasmicc_cx_expr *ve = parse_cond(p);
                if (!cx_eval_int(ve, &next_val)) {
                    error_always(p, ve->span, "enumerator value is not an integer constant", NULL);
                }
            }
            esym = insert_sym(p, et->text, ty, WASMICC_CXSYM_ENUM_CONST, et->span);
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
            if (!match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
        }
        if (is_scoped) pop_scope(p);
        ty->enum_names = enames;
        ty->enum_vals = evals;
        ty->enum_count = ecnt;
        expect_punct(p, WASMICC_CPPPUNCT_RBRACE, "expected '}' after enum", "insert '}'");
    }
    return ty;
}

/* ---------- Stage 8: Template Parsing, Deduction, Specialization & Instantiation ---------- */

static int cx_is_dependent_tmpl_ctx(const cx_parser *p)
{
    size_t k;
    for (k = 0u; k < (p->scope != NULL ? p->scope->template_count : 0u); ++k) {
        if (p->scope->templates[k]->has_body == -1) return 1;
    }
    return 0;
}

static int resolve_qualified_mut_ex(
    cx_parser *p, size_t start_pos, size_t *out_end_pos, int *out_end_gt,
    wasmicc_cx_sym **out_sym, const wasmicc_cx_type **out_enum_ty,
    int64_t *out_enum_val, int *out_is_enum_val,
    cx_namespace **out_ns, cx_template_def **out_ftd,
    wasmicc_cx_targ_desc **out_ea, size_t *out_ecnt)
{
    size_t pos = start_pos;
    cx_namespace *cur = NULL;
    const wasmicc_cx_type *cur_rec = NULL;
    const wasmicc_tok *t;
    int end_gt = 0;

    *out_sym = NULL;
    *out_enum_ty = NULL;
    *out_enum_val = 0;
    *out_is_enum_val = 0;
    if (out_end_gt != NULL) *out_end_gt = 0;
    if (out_ns != NULL) *out_ns = NULL;
    if (out_ftd != NULL) *out_ftd = NULL;
    if (out_ea != NULL) *out_ea = NULL;
    if (out_ecnt != NULL) *out_ecnt = 0u;

    if (pos < p->count && p->toks[pos].kind == WASMICC_TOK_PUNCT &&
        p->toks[pos].subkind == WASMICC_CPPPUNCT_COLONCOLON) {
        cur = p->global_ns;
        pos++;
    }

    for (;;) {
        if (cur_rec != NULL && (cur_rec->kind == WASMICC_CX_STRUCT || cur_rec->kind == WASMICC_CX_UNION) &&
            cur_rec->cls != NULL && pos < p->count && p->toks[pos].kind == WASMICC_TOK_IDENT) {
            const char *mname = p->toks[pos].text;
            const wasmicc_cx_type *owner = NULL;
            const wasmicc_cx_member *cm = find_member_in_hierarchy(cur_rec, mname, -1, &owner, NULL);
            if (cm != NULL && cm->kind == WASMICC_CXMEM_TYPEDEF && cm->type != NULL &&
                pos + 1u < p->count && p->toks[pos + 1u].kind == WASMICC_TOK_PUNCT &&
                p->toks[pos + 1u].subkind == WASMICC_CPPPUNCT_COLONCOLON) {
                cur_rec = cm->type;
                pos += 2u;
                continue;
            }
            if (cm != NULL && cm->sym != NULL &&
                (cm->kind == WASMICC_CXMEM_STATIC_VAR ||
                 (cm->kind == WASMICC_CXMEM_METHOD && cm->is_static) ||
                 cm->kind == WASMICC_CXMEM_TYPEDEF)) {
                *out_sym = cm->sym;
                *out_end_pos = pos + 1u;
                if (out_end_gt != NULL) *out_end_gt = end_gt;
                return 1;
            }
            if (cm != NULL && cm->kind == WASMICC_CXMEM_FIELD && cm->sym != NULL) {
                *out_sym = cm->sym;
                *out_end_pos = pos + 1u;
                if (out_end_gt != NULL) *out_end_gt = end_gt;
                return 1;
            }
            if (p->sfinae_depth > 0) p->sfinae_failed = 1;
            return 0;
        }
        if (cur_rec != NULL && cur_rec->kind == WASMICC_CX_ENUM &&
            pos < p->count && p->toks[pos].kind == WASMICC_TOK_IDENT) {
            const char *ename = p->toks[pos].text;
            size_t k;
            for (k = 0u; k < cur_rec->enum_count; ++k) {
                if (strcmp(cur_rec->enum_names[k], ename) == 0) {
                    *out_is_enum_val = 1;
                    *out_enum_ty = cur_rec;
                    *out_enum_val = cur_rec->enum_vals[k];
                    *out_end_pos = pos + 1u;
                    if (out_end_gt != NULL) *out_end_gt = end_gt;
                    return 1;
                }
            }
            if (p->sfinae_depth > 0) p->sfinae_failed = 1;
            return 0;
        }
        if (cur_rec != NULL && cur_rec->kind == WASMICC_CX_TPARAM &&
            pos < p->count && p->toks[pos].kind == WASMICC_TOK_IDENT) {
            wasmicc_cx_type *dep = wasmicc_cx_type_tparam(p->arena, -1, p->toks[pos].text);
            if (pos + 1u < p->count && p->toks[pos + 1u].kind == WASMICC_TOK_PUNCT &&
                p->toks[pos + 1u].subkind == WASMICC_CPPPUNCT_COLONCOLON) {
                cur_rec = dep;
                pos += 2u;
                continue;
            }
            {
                wasmicc_cx_sym *tsym = (wasmicc_cx_sym *)wasmicc_arena_calloc(
                    p->arena, 1u, sizeof(wasmicc_cx_sym));
                if (tsym != NULL) {
                    tsym->name = p->toks[pos].text;
                    tsym->type = dep;
                    tsym->kind = WASMICC_CXSYM_TYPEDEF;
                    tsym->span = p->toks[pos].span;
                }
                *out_sym = tsym;
                *out_end_pos = pos + 1u;
                if (out_end_gt != NULL) *out_end_gt = end_gt;
                return 1;
            }
        }

        if (pos + 1u >= p->count || p->toks[pos].kind != WASMICC_TOK_IDENT) break;

        if (p->toks[pos + 1u].kind == WASMICC_TOK_PUNCT &&
            p->toks[pos + 1u].subkind == WASMICC_CPPPUNCT_LT) {
            const char *tname = p->toks[pos].text;
            cx_template_def *td = (cur == NULL)
                ? lookup_template(p, tname)
                : lookup_template_in_scope_rec(cur->scope, tname, 0);
            if (td != NULL && td->kind == CXTMPL_VAR) {
                size_t saved_pos = p->pos;
                int saved_pg = p->pending_gt;
                wasmicc_cx_targ_desc *vargs = NULL;
                size_t vacnt = 0u;
                wasmicc_cx_sym *vsym = NULL;
                p->pos = pos + 1u;
                p->pending_gt = 0;
                if (parse_tmpl_arg_list(p, td, &vargs, &vacnt, p->toks[pos].span)) {
                    vsym = instantiate_var_template(p, td, vargs, vacnt, p->toks[pos].span);
                }
                pos = p->pos;
                end_gt = p->pending_gt;
                p->pos = saved_pos;
                p->pending_gt = saved_pg;
                if (vsym == NULL) return 0;
                *out_sym = vsym;
                *out_end_pos = pos;
                if (out_end_gt != NULL) *out_end_gt = end_gt;
                return 1;
            }
            if (td != NULL && (td->kind == CXTMPL_CLASS || td->kind == CXTMPL_ALIAS)) {
                size_t saved_pos = p->pos;
                int saved_pg = p->pending_gt;
                wasmicc_cx_type *ity;
                p->pos = pos + 1u;
                p->pending_gt = 0;
                ity = parse_and_instantiate_tmpl_type(p, td, p->toks[pos].span);
                pos = p->pos;
                end_gt = p->pending_gt;
                p->pos = saved_pos;
                p->pending_gt = saved_pg;
                if (ity == NULL) return 0;
                if (!end_gt && pos < p->count && p->toks[pos].kind == WASMICC_TOK_PUNCT &&
                    p->toks[pos].subkind == WASMICC_CPPPUNCT_COLONCOLON) {
                    cur_rec = ity;
                    pos++;
                    continue;
                }
                {
                    wasmicc_cx_sym *tsym = (wasmicc_cx_sym *)wasmicc_arena_calloc(
                        p->arena, 1u, sizeof(wasmicc_cx_sym));
                    if (tsym != NULL) {
                        tsym->name = tname;
                        tsym->type = ity;
                        tsym->kind = WASMICC_CXSYM_TYPEDEF;
                        tsym->span = p->toks[pos > 0u ? pos - 1u : pos].span;
                    }
                    *out_sym = tsym;
                    *out_end_pos = pos;
                    if (out_end_gt != NULL) *out_end_gt = end_gt;
                    return 1;
                }
            }
            break;
        }

        if (p->toks[pos + 1u].kind != WASMICC_TOK_PUNCT ||
            p->toks[pos + 1u].subkind != WASMICC_CPPPUNCT_COLONCOLON) {
            break;
        }

        {
            const char *seg = p->toks[pos].text;
            cx_namespace *next_ns = cur == NULL ? lookup_ns_unqual(p, seg) : find_child_ns(cur, seg, 1, 0);
            if (next_ns != NULL) {
                cur = next_ns;
                pos += 2u;
                continue;
            }
            {
                wasmicc_cx_sym *es = cur == NULL ? lookup_sym(p, seg) : lookup_sym_in_scope_rec(cur->scope, seg, 0);
                if (es != NULL && es->kind == WASMICC_CXSYM_TYPEDEF && es->type != NULL) {
                    cur_rec = es->type;
                    pos += 2u;
                    continue;
                }
            }
            return 0;
        }
    }

    if (cur == NULL || pos >= p->count) return 0;
    t = &p->toks[pos];
    if (t->kind != WASMICC_TOK_IDENT) return 0;
    if (out_ns != NULL) *out_ns = cur;
    *out_sym = lookup_sym_in_scope_rec(cur->scope, t->text, 0);
    *out_end_pos = pos + 1u;
    if (out_ftd != NULL) {
        cx_template_def *ftd = lookup_template_in_scope_rec(cur->scope, t->text, 0);
        if (ftd != NULL && ftd->kind == CXTMPL_FUNC) {
            *out_ftd = ftd;
            if (pos + 1u < p->count && p->toks[pos + 1u].kind == WASMICC_TOK_PUNCT &&
                p->toks[pos + 1u].subkind == WASMICC_CPPPUNCT_LT &&
                out_ea != NULL && out_ecnt != NULL) {
                size_t saved_pos = p->pos;
                int saved_pg = p->pending_gt;
                p->pos = pos + 1u;
                p->pending_gt = 0;
                if (parse_tmpl_arg_list(p, ftd->next_overload == NULL ? ftd : NULL,
                                        out_ea, out_ecnt, t->span)) {
                    *out_end_pos = p->pos;
                    end_gt = p->pending_gt;
                }
                p->pos = saved_pos;
                p->pending_gt = saved_pg;
            }
        }
    }
    if (out_end_gt != NULL) *out_end_gt = end_gt;
    return (*out_sym != NULL) || (out_ftd != NULL && *out_ftd != NULL);
}

static int resolve_qualified_mut(
    cx_parser *p, size_t start_pos, size_t *out_end_pos, int *out_end_gt,
    wasmicc_cx_sym **out_sym, const wasmicc_cx_type **out_enum_ty,
    int64_t *out_enum_val, int *out_is_enum_val)
{
    return resolve_qualified_mut_ex(
        p, start_pos, out_end_pos, out_end_gt,
        out_sym, out_enum_ty, out_enum_val, out_is_enum_val,
        NULL, NULL, NULL, NULL);
}

static const char *cx_type_to_short_str(wasmicc_arena *arena, const wasmicc_cx_type *ty)
{
    if (ty == NULL) return "int";
    if (ty->tag != NULL) return ty->tag;
    switch (ty->kind) {
    case WASMICC_CX_VOID:   return "void";
    case WASMICC_CX_BOOL:   return "bool";
    case WASMICC_CX_CHAR:   return "char";
    case WASMICC_CX_INT:    return "int";
    case WASMICC_CX_UINT:   return "unsigned";
    case WASMICC_CX_LONG:   return "long";
    case WASMICC_CX_ULONG:  return "unsigned long";
    case WASMICC_CX_FLOAT:  return "float";
    case WASMICC_CX_DOUBLE: return "double";
    case WASMICC_CX_PTR: {
        const char *sub = cx_type_to_short_str(arena, ty->pointee);
        size_t n = strlen(sub);
        char *b = (char *)wasmicc_arena_alloc(arena, n + 3u);
        if (b != NULL) { memcpy(b, sub, n); b[n] = '*'; b[n + 1u] = '\0'; }
        return b != NULL ? b : "ptr";
    }
    default: return "T";
    }
}

static const char *format_tmpl_display_tag(
    wasmicc_arena *arena, const char *name, const wasmicc_cx_targ_desc *args, size_t acnt)
{
    char buf[256];
    size_t pos = 0u, i;
    size_t nl = name != NULL ? strlen(name) : 0u;
    if (nl > 120u) nl = 120u;
    if (nl > 0u) { memcpy(buf + pos, name, nl); pos += nl; }
    buf[pos++] = '<';
    for (i = 0u; i < acnt && pos < 230u; ++i) {
        if (i > 0u) { buf[pos++] = ','; buf[pos++] = ' '; }
        if (args[i].kind == 0) {
            const char *ts = cx_type_to_short_str(arena, args[i].type);
            size_t tl = strlen(ts);
            if (pos + tl >= 245u) tl = 245u - pos;
            memcpy(buf + pos, ts, tl);
            pos += tl;
        } else if (args[i].kind == 1) {
            char nb[32];
            int64_t v = args[i].val;
            size_t k = 0u;
            uint64_t uv;
            if (v < 0) { buf[pos++] = '-'; uv = (uint64_t)(-(v + 1)) + 1u; }
            else uv = (uint64_t)v;
            if (uv == 0u) nb[k++] = '0';
            while (uv > 0u && k < 31u) { nb[k++] = (char)('0' + (uv % 10u)); uv /= 10u; }
            while (k > 0u && pos < 245u) buf[pos++] = nb[--k];
        } else if (args[i].kind == 3) {
            size_t pk;
            for (pk = 0u; pk < args[i].pack_count && pos < 230u; ++pk) {
                const char *ts = args[i].pack_elems[pk].kind == 0
                    ? cx_type_to_short_str(arena, args[i].pack_elems[pk].type) : "val";
                size_t tl = strlen(ts);
                if (pk > 0u) { buf[pos++] = ','; buf[pos++] = ' '; }
                if (pos + tl >= 245u) tl = 245u - pos;
                memcpy(buf + pos, ts, tl);
                pos += tl;
            }
        } else {
            const char *tn = args[i].tmpl_name != NULL ? args[i].tmpl_name : "C";
            size_t tl = strlen(tn);
            if (pos + tl >= 245u) tl = 245u - pos;
            memcpy(buf + pos, tn, tl);
            pos += tl;
        }
    }
    buf[pos++] = '>';
    buf[pos] = '\0';
    {
        char *out = (char *)wasmicc_arena_alloc(arena, pos + 1u);
        if (out != NULL) memcpy(out, buf, pos + 1u);
        return out != NULL ? out : name;
    }
}

static int targ_desc_equal(const wasmicc_cx_targ_desc *a, const wasmicc_cx_targ_desc *b)
{
    size_t k;
    if (a->kind != b->kind) return 0;
    if (a->kind == 0) {
        if (a->type == b->type) return 1;
        if (a->type == NULL || b->type == NULL) return 0;
        return a->type->is_const == b->type->is_const &&
               a->type->is_volatile == b->type->is_volatile &&
               wasmicc_cx_type_equal_unqual(a->type, b->type);
    }
    if (a->kind == 1) {
        return a->val == b->val && a->tparam_idx == b->tparam_idx;
    }
    if (a->kind == 3) {
        if (a->pack_count != b->pack_count) return 0;
        for (k = 0u; k < a->pack_count; ++k) {
            if (!targ_desc_equal(&a->pack_elems[k], &b->pack_elems[k])) return 0;
        }
        return 1;
    }
    return a->tmpl_def == b->tmpl_def && a->tparam_idx == b->tparam_idx;
}

static void scan_tmpl_default_range(cx_parser *p, size_t *out_start, size_t *out_end)
{
    int adepth = 0, pdepth = 0;
    *out_start = p->pos;
    while (!at_eof(p)) {
        if (p->pending_gt) {
            if (pdepth == 0 && adepth == 0) break;
            p->pending_gt = 0;
            if (adepth > 0) adepth--;
            continue;
        }
        {
            const wasmicc_tok *t = peek(p);
            if (t->kind == WASMICC_TOK_PUNCT) {
                if (t->subkind == WASMICC_CPPPUNCT_LPAREN ||
                    t->subkind == WASMICC_CPPPUNCT_LBRACKET ||
                    t->subkind == WASMICC_CPPPUNCT_LBRACE) {
                    pdepth++;
                } else if (t->subkind == WASMICC_CPPPUNCT_RPAREN ||
                           t->subkind == WASMICC_CPPPUNCT_RBRACKET ||
                           t->subkind == WASMICC_CPPPUNCT_RBRACE) {
                    if (pdepth > 0) pdepth--;
                } else if (pdepth == 0) {
                    if (t->subkind == WASMICC_CPPPUNCT_COMMA && adepth == 0) {
                        break;
                    }
                    if (t->subkind == WASMICC_CPPPUNCT_LT) {
                        adepth++;
                    } else if (t->subkind == WASMICC_CPPPUNCT_GT) {
                        if (adepth == 0) break;
                        adepth--;
                    } else if (t->subkind == WASMICC_CPPPUNCT_RSHIFT) {
                        if (adepth == 0) break;
                        if (adepth == 1) {
                            advance(p);
                            p->pending_gt = 1;
                            p->pending_gt_span = t->span;
                            break;
                        }
                        adepth -= 2;
                    }
                }
            }
            advance(p);
        }
    }
    *out_end = p->pos;
}

static void parse_tmpl_param_list(cx_parser *p, cx_tparam **out_params, size_t *out_cnt)
{
    cx_tparam *arr = NULL;
    size_t cnt = 0u, cap = 0u;
    *out_params = NULL;
    *out_cnt = 0u;
    expect_punct(p, WASMICC_CPPPUNCT_LT, "expected '<' in template parameter list", "insert '<'");
    if (match_tmpl_gt(p)) return;
    push_scope(p);
    while (!at_eof(p) && !at_tmpl_gt(p)) {
        cx_tparam tp;
        wasmicc_span psp = peek(p)->span;
        memset(&tp, 0, sizeof(tp));
        if (match_kw(p, WASMICC_CPPKW_TEMPLATE)) {
            size_t sub_cnt = 1u;
            int ad = 1;
            tp.kind = CXTP_TMPL;
            expect_punct(p, WASMICC_CPPPUNCT_LT, "expected '<'", "insert '<'");
            while (!at_eof(p) && ad > 0) {
                if (at_punct(p, WASMICC_CPPPUNCT_LT)) { ad++; advance(p); }
                else if (at_punct(p, WASMICC_CPPPUNCT_GT)) { ad--; advance(p); }
                else if (at_punct(p, WASMICC_CPPPUNCT_RSHIFT)) {
                    if (ad <= 2) { advance(p); break; }
                    ad -= 2; advance(p);
                } else {
                    if (ad == 1 && at_punct(p, WASMICC_CPPPUNCT_COMMA)) sub_cnt++;
                    advance(p);
                }
            }
            tp.tmpl_param_count = sub_cnt;
            if (!match_kw(p, WASMICC_CPPKW_CLASS)) match_kw(p, WASMICC_CPPKW_TYPENAME);
            if (match_punct(p, WASMICC_CPPPUNCT_ELLIPSIS)) tp.is_pack = 1;
            if (peek(p)->kind == WASMICC_TOK_IDENT) tp.name = advance(p)->text;
        } else if (match_kw(p, WASMICC_CPPKW_TYPENAME) || match_kw(p, WASMICC_CPPKW_CLASS)) {
            tp.kind = CXTP_TYPE;
            if (match_punct(p, WASMICC_CPPPUNCT_ELLIPSIS)) tp.is_pack = 1;
            if (peek(p)->kind == WASMICC_TOK_IDENT) tp.name = advance(p)->text;
            if (tp.name != NULL) {
                insert_sym(p, tp.name, wasmicc_cx_type_tparam(p->arena, (int)cnt, tp.name),
                           WASMICC_CXSYM_TYPEDEF, psp);
            }
        } else {
            cx_decl_specs ds;
            cx_declarator decl;
            int saved_ita = p->in_tmpl_args;
            tp.kind = CXTP_NONTYPE;
            p->in_tmpl_args++;
            parse_decl_specs(p, &ds);
            if (match_punct(p, WASMICC_CPPPUNCT_ELLIPSIS)) tp.is_pack = 1;
            parse_declarator(p, ds.type, 1, &decl);
            p->in_tmpl_args = saved_ita;
            tp.nontype_ty = decl.type;
            tp.name = decl.name;
        }
        if (match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
            tp.has_default = 1;
            scan_tmpl_default_range(p, &tp.def_start, &tp.def_end);
        }
        if (cnt == cap) {
            size_t nc = cap == 0u ? 4u : cap * 2u;
            cx_tparam *na = (cx_tparam *)wasmicc_arena_alloc(p->arena, nc * sizeof(cx_tparam));
            if (cnt > 0u) memcpy(na, arr, cnt * sizeof(cx_tparam));
            arr = na; cap = nc;
        }
        arr[cnt++] = tp;
        if (!match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
    }
    pop_scope(p);
    expect_tmpl_gt(p, "expected '>' closing template parameter list", "insert '>'");
    *out_params = arr;
    *out_cnt = cnt;
}

static void bind_single_tparam(
    cx_parser *p, const cx_tparam *tp, const wasmicc_cx_targ_desc *arg, wasmicc_span sp)
{
    if (tp->name == NULL) return;
    if (arg->kind == 0) {
        insert_sym(p, tp->name, arg->type != NULL ? arg->type : wasmicc_cx_type_prim(WASMICC_CX_INT),
                   WASMICC_CXSYM_TYPEDEF, sp);
    } else if (arg->kind == 1) {
        const wasmicc_cx_type *vt = arg->val_ty != NULL ? arg->val_ty
            : (tp->nontype_ty != NULL ? tp->nontype_ty : wasmicc_cx_type_prim(WASMICC_CX_INT));
        wasmicc_cx_sym *sym = insert_sym(p, tp->name, vt, WASMICC_CXSYM_ENUM_CONST, sp);
        if (sym != NULL) {
            sym->has_const_int = 1;
            sym->const_int_val = arg->val;
            sym->enum_val = arg->val;
            sym->is_constexpr = 1;
            if (arg->tparam_idx >= 0) {
                sym->is_tparam_nontype = 1;
                sym->tparam_idx = arg->tparam_idx;
            }
        }
    } else if (arg->kind == 2 && arg->tmpl_def != NULL) {
        cx_template_def *src = (cx_template_def *)arg->tmpl_def;
        cx_template_def *alias = (cx_template_def *)wasmicc_arena_alloc(p->arena, sizeof(cx_template_def));
        if (alias != NULL) {
            *alias = *src;
            alias->name = tp->name;
            insert_template(p, alias);
        }
    } else if (arg->kind == 3) {
        scope_bind_tpack(p, p->scope, tp->name, arg->pack_elems, arg->pack_count);
    }
}

static void flatten_mangle_targs(
    wasmicc_arena *arena, const wasmicc_cx_targ_desc *args, size_t acnt,
    wasmicc_cx_mangle_targ **out_margs, size_t *out_cnt)
{
    size_t i, flat = 0u, pos = 0u;
    wasmicc_cx_mangle_targ *margs;
    for (i = 0u; i < acnt; ++i) {
        flat += (args[i].kind == 3) ? args[i].pack_count : 1u;
    }
    margs = flat > 0u ? (wasmicc_cx_mangle_targ *)wasmicc_arena_calloc(
        arena, flat, sizeof(wasmicc_cx_mangle_targ)) : NULL;
    for (i = 0u; i < acnt; ++i) {
        if (args[i].kind == 3) {
            size_t k;
            for (k = 0u; k < args[i].pack_count; ++k) {
                const wasmicc_cx_targ_desc *el = &args[i].pack_elems[k];
                margs[pos].kind = el->kind;
                margs[pos].type = el->type;
                margs[pos].val = el->val;
                margs[pos].val_ty = el->val_ty;
                margs[pos].tmpl_name = el->tmpl_name;
                pos++;
            }
        } else {
            margs[pos].kind = args[i].kind;
            margs[pos].type = args[i].type;
            margs[pos].val = args[i].val;
            margs[pos].val_ty = args[i].val_ty;
            margs[pos].tmpl_name = args[i].tmpl_name;
            pos++;
        }
    }
    *out_margs = margs;
    *out_cnt = flat;
}

static cx_scope *push_tmpl_scope(
    cx_parser *p, const cx_template_def *td, const cx_tparam *params, size_t pcnt,
    const wasmicc_cx_targ_desc *args, size_t acnt, wasmicc_span sp)
{
    cx_scope *saved_scope = p->scope;
    size_t i;
    if (td != NULL && td->def_scope != NULL) {
        p->scope = td->def_scope;
    }
    push_scope(p);
    for (i = 0u; i < pcnt && i < acnt; ++i) {
        bind_single_tparam(p, &params[i], &args[i], sp);
    }
    return saved_scope;
}

static int parse_tmpl_arg_list(
    cx_parser *p, const cx_template_def *td,
    wasmicc_cx_targ_desc **out_args, size_t *out_cnt, wasmicc_span sp)
{
    wasmicc_cx_targ_desc *args = NULL;
    size_t cnt = 0u, cap = 0u;
    size_t idx = 0u;
    expect_punct(p, WASMICC_CPPPUNCT_LT, "expected '<' for template arguments", "insert '<'");
    if (!at_tmpl_gt(p)) {
        for (;;) {
            wasmicc_cx_targ_desc targ;
            int expect_tmpl = (td != NULL && idx < td->param_count && td->params[idx].kind == CXTP_TMPL);
            int expect_nontype = (td != NULL && idx < td->param_count && td->params[idx].kind == CXTP_NONTYPE);
            memset(&targ, 0, sizeof(targ));
            targ.tparam_idx = -1;

            if (expect_tmpl) {
                if (peek(p)->kind == WASMICC_TOK_IDENT) {
                    const char *tname = advance(p)->text;
                    cx_template_def *arg_td = lookup_template(p, tname);
                    targ.kind = 2;
                    targ.tmpl_def = arg_td;
                    targ.tmpl_name = tname;
                    if (arg_td != NULL && arg_td->has_body == -1) {
                        targ.tparam_idx = (int)(arg_td->spec_start - 1u);
                    }
                } else {
                    error_at(p, peek(p)->span, "expected template name argument", NULL);
                    return 0;
                }
            } else if (expect_nontype || (!is_type_start(p) &&
                                          !(peek(p)->kind == WASMICC_TOK_IDENT &&
                                            lookup_template(p, peek(p)->text) != NULL &&
                                            !(peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                                              peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LT) &&
                                            (peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                                             (peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_COMMA ||
                                              peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_GT ||
                                              peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_RSHIFT))))) {
                wasmicc_cx_expr *ce;
                int64_t val = 0;
                p->in_tmpl_args++;
                ce = parse_cond(p);
                p->in_tmpl_args--;
                targ.kind = 1;
                targ.val_ty = (td != NULL && idx < td->param_count && td->params[idx].nontype_ty != NULL)
                    ? td->params[idx].nontype_ty : (ce->type != NULL ? ce->type : wasmicc_cx_type_prim(WASMICC_CX_INT));
                if (ce->kind == WASMICC_CXEXPR_IDENT && ce->as.ident.sym != NULL &&
                    ce->as.ident.sym->is_tparam_nontype) {
                    targ.tparam_idx = ce->as.ident.sym->tparam_idx;
                } else if (!cx_eval_int(ce, &val) && !cx_is_dependent_tmpl_ctx(p)) {
                    error_always(p, ce->span, "non-type template argument is not a constant expression", NULL);
                }
                targ.val = val;
            } else if (td == NULL && peek(p)->kind == WASMICC_TOK_IDENT &&
                       lookup_template(p, peek(p)->text) != NULL &&
                       !(peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                         peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LT) &&
                       peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                       (peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_COMMA ||
                        peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_GT ||
                        peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_RSHIFT)) {
                const char *tname = advance(p)->text;
                cx_template_def *arg_td = lookup_template(p, tname);
                targ.kind = 2;
                targ.tmpl_def = arg_td;
                targ.tmpl_name = tname;
                if (arg_td != NULL && arg_td->has_body == -1) {
                    targ.tparam_idx = (int)(arg_td->spec_start - 1u);
                }
            } else {
                p->in_tmpl_args++;
                targ.kind = 0;
                targ.type = parse_typename(p);
                p->in_tmpl_args--;
            }

            if (match_punct(p, WASMICC_CPPPUNCT_ELLIPSIS) && p->pack_elem_cursor < 0) {
                /* Pack expansion inside template argument list: Tmpl<Ts...> */
                const char *pk_name = NULL;
                size_t pk_len = 0u, pk_i;
                size_t back = p->pos >= 2u ? p->pos - 2u : 0u;
                while (back > 0u) {
                    if (p->toks[back].kind == WASMICC_TOK_IDENT &&
                        lookup_tpack(p, p->toks[back].text) != NULL) {
                        pk_name = p->toks[back].text;
                        break;
                    }
                    if (p->toks[back].kind == WASMICC_TOK_PUNCT &&
                        (p->toks[back].subkind == WASMICC_CPPPUNCT_COMMA ||
                         p->toks[back].subkind == WASMICC_CPPPUNCT_LT)) {
                        break;
                    }
                    back--;
                }
                if (pk_name != NULL && find_pack_len(p, pk_name, &pk_len)) {
                    const cx_tpack_binding *tb = lookup_tpack(p, pk_name);
                    if (tb != NULL) {
                        for (pk_i = 0u; pk_i < tb->count; ++pk_i) {
                            if (cnt == cap) {
                                size_t nc = cap == 0u ? 8u : cap * 2u;
                                wasmicc_cx_targ_desc *na = (wasmicc_cx_targ_desc *)wasmicc_arena_alloc(
                                    p->arena, nc * sizeof(wasmicc_cx_targ_desc));
                                if (cnt > 0u) memcpy(na, args, cnt * sizeof(wasmicc_cx_targ_desc));
                                args = na; cap = nc;
                            }
                            args[cnt++] = tb->elems[pk_i];
                            idx++;
                        }
                        if (p->pending_gt) break;
                        if (!match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
                        continue;
                    }
                }
            }

            if (cnt == cap) {
                size_t nc = cap == 0u ? 4u : cap * 2u;
                wasmicc_cx_targ_desc *na = (wasmicc_cx_targ_desc *)wasmicc_arena_alloc(
                    p->arena, nc * sizeof(wasmicc_cx_targ_desc));
                if (cnt > 0u) memcpy(na, args, cnt * sizeof(wasmicc_cx_targ_desc));
                args = na; cap = nc;
            }
            args[cnt++] = targ;
            idx++;
            if (p->pending_gt) break;
            if (!match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
        }
    }
    expect_tmpl_gt(p, "expected '>' closing template argument list", "insert '>'");

    /* If the template has a trailing variadic pack parameter, collapse remaining args into kind==3.
     * For function templates with no explicit pack args supplied (cnt <= pack_idx), leave them unbound
     * so function argument deduction can deduce the pack. */
    if (td != NULL && td->param_count > 0u && td->params[td->param_count - 1u].is_pack &&
        !(td->kind == CXTMPL_FUNC && cnt <= td->param_count - 1u)) {
        size_t pack_idx = td->param_count - 1u;
        size_t p_cnt = (cnt > pack_idx) ? (cnt - pack_idx) : 0u;
        wasmicc_cx_targ_desc *packed = p_cnt > 0u ? (wasmicc_cx_targ_desc *)wasmicc_arena_alloc(
            p->arena, p_cnt * sizeof(wasmicc_cx_targ_desc)) : NULL;
        wasmicc_cx_targ_desc *new_args = (wasmicc_cx_targ_desc *)wasmicc_arena_calloc(
            p->arena, td->param_count, sizeof(wasmicc_cx_targ_desc));
        size_t k;
        if (p_cnt > 0u) memcpy(packed, &args[pack_idx], p_cnt * sizeof(wasmicc_cx_targ_desc));
        for (k = 0u; k < pack_idx && k < cnt; ++k) new_args[k] = args[k];
        new_args[pack_idx].kind = 3;
        new_args[pack_idx].tparam_idx = -1;
        new_args[pack_idx].pack_elems = packed;
        new_args[pack_idx].pack_count = p_cnt;
        *out_args = new_args;
        *out_cnt = td->param_count;
        return 1;
    }

    /* Fill trailing default template arguments */
    if (td != NULL && cnt < td->param_count) {
        size_t saved_pos = p->pos;
        int saved_pg = p->pending_gt;
        cx_scope *saved_sc = push_tmpl_scope(p, td, td->params, td->param_count, args, cnt, sp);
        while (cnt < td->param_count) {
            const cx_tparam *tp = &td->params[cnt];
            wasmicc_cx_targ_desc targ;
            if (!tp->has_default) break;
            memset(&targ, 0, sizeof(targ));
            targ.tparam_idx = -1;
            p->pos = tp->def_start;
            p->pending_gt = 0;
            if (tp->kind == CXTP_TYPE) {
                targ.kind = 0;
                p->in_tmpl_args++;
                targ.type = parse_typename(p);
                p->in_tmpl_args--;
            } else if (tp->kind == CXTP_NONTYPE) {
                wasmicc_cx_expr *ce;
                int64_t val = 0;
                p->in_tmpl_args++;
                ce = parse_cond(p);
                p->in_tmpl_args--;
                (void)cx_eval_int(ce, &val);
                targ.kind = 1;
                targ.val = val;
                targ.val_ty = tp->nontype_ty != NULL ? tp->nontype_ty : wasmicc_cx_type_prim(WASMICC_CX_INT);
            } else if (tp->kind == CXTP_TMPL && peek(p)->kind == WASMICC_TOK_IDENT) {
                const char *tname = advance(p)->text;
                targ.kind = 2;
                targ.tmpl_def = lookup_template(p, tname);
                targ.tmpl_name = tname;
            }
            bind_single_tparam(p, tp, &targ, sp);
            if (cnt == cap) {
                size_t nc = cap == 0u ? 4u : cap * 2u;
                wasmicc_cx_targ_desc *na = (wasmicc_cx_targ_desc *)wasmicc_arena_alloc(
                    p->arena, nc * sizeof(wasmicc_cx_targ_desc));
                if (cnt > 0u) memcpy(na, args, cnt * sizeof(wasmicc_cx_targ_desc));
                args = na; cap = nc;
            }
            args[cnt++] = targ;
        }
        p->scope = saved_sc;
        p->pos = saved_pos;
        p->pending_gt = saved_pg;
    }

    *out_args = args;
    *out_cnt = cnt;
    return 1;
}

static int unify_cx_type(
    cx_parser *p, const wasmicc_cx_type *pat, const wasmicc_cx_type *conc, int conc_is_lval,
    wasmicc_cx_targ_desc *deduced, int *has_deduced, const int *is_explicit,
    const cx_tparam *tparams, size_t tpcnt, int *io_score)
{
    if (pat == NULL || conc == NULL) return 0;

    if (pat->kind == WASMICC_CX_TPARAM && pat->tmpl_def == NULL && pat->tparam_idx >= 0 &&
        (size_t)pat->tparam_idx < tpcnt) {
        int idx = pat->tparam_idx;
        const wasmicc_cx_type *cand = conc;
        if (pat->is_const && !conc->is_const) return 0;
        if (pat->is_const && conc->is_const) {
            cand = wasmicc_cx_type_unqual(p->arena, cand);
        } else if (!wasmicc_cx_type_is_ref(conc)) {
            if (cand->is_const || cand->is_volatile) cand = wasmicc_cx_type_unqual(p->arena, cand);
        }
        if (has_deduced[idx]) {
            if (is_explicit != NULL && is_explicit[idx]) return 1;
            return deduced[idx].kind == 0 && wasmicc_cx_type_equal_unqual(deduced[idx].type, cand);
        }
        deduced[idx].kind = 0;
        deduced[idx].type = cand;
        deduced[idx].tparam_idx = -1;
        has_deduced[idx] = 1;
        return 1;
    }

    if (pat->kind == WASMICC_CX_TPARAM && (pat->tmpl_def != NULL || pat->tparam_idx >= 0)) {
        size_t i;
        if (conc->tmpl_def == NULL || conc->tmpl_arg_count != pat->tmpl_arg_count) return 0;
        if (pat->tparam_idx >= 0 && (size_t)pat->tparam_idx < tpcnt) {
            int ti = pat->tparam_idx;
            if (has_deduced[ti]) {
                if (deduced[ti].kind != 2 || deduced[ti].tmpl_def != conc->tmpl_def) return 0;
            } else {
                cx_template_def *ctd = (cx_template_def *)conc->tmpl_def;
                deduced[ti].kind = 2;
                deduced[ti].tmpl_def = conc->tmpl_def;
                deduced[ti].tmpl_name = ctd != NULL ? ctd->name : "C";
                deduced[ti].tparam_idx = -1;
                has_deduced[ti] = 1;
            }
        } else if (pat->tmpl_def != conc->tmpl_def) {
            return 0;
        }
        if (io_score != NULL) (*io_score) += 2;
        for (i = 0u; i < pat->tmpl_arg_count; ++i) {
            const wasmicc_cx_targ_desc *pa = &pat->tmpl_args[i];
            const wasmicc_cx_targ_desc *ca = &conc->tmpl_args[i];
            if (pa->kind == 0 && ca->kind == 0) {
                if (!unify_cx_type(p, pa->type, ca->type, 0, deduced, has_deduced, is_explicit,
                                   tparams, tpcnt, io_score)) {
                    return 0;
                }
            } else if (pa->kind == 1 && ca->kind == 1) {
                if (pa->tparam_idx >= 0 && (size_t)pa->tparam_idx < tpcnt) {
                    int ni = pa->tparam_idx;
                    if (has_deduced[ni]) {
                        if (deduced[ni].kind != 1 || deduced[ni].val != ca->val) return 0;
                    } else {
                        deduced[ni].kind = 1;
                        deduced[ni].val = ca->val;
                        deduced[ni].val_ty = ca->val_ty;
                        deduced[ni].tparam_idx = -1;
                        has_deduced[ni] = 1;
                    }
                } else if (pa->val != ca->val) {
                    return 0;
                }
            } else {
                return 0;
            }
        }
        return 1;
    }

    if (pat->kind == WASMICC_CX_RREF) {
        if (conc->kind == WASMICC_CX_RREF) {
            if (io_score != NULL) (*io_score) += 2;
            return unify_cx_type(p, pat->pointee, conc->pointee, conc_is_lval < 0 ? -1 : 0,
                                 deduced, has_deduced, is_explicit, tparams, tpcnt, io_score);
        }
        if (conc_is_lval < 0) return 0;
        if (pat->pointee != NULL && pat->pointee->kind == WASMICC_CX_TPARAM &&
            pat->pointee->tparam_idx >= 0 && !pat->pointee->is_const) {
            int idx = pat->pointee->tparam_idx;
            const wasmicc_cx_type *ct = conc_is_lval ? wasmicc_cx_type_lref(p->arena, conc)
                                                     : wasmicc_cx_type_unqual(p->arena, conc);
            if (has_deduced[idx]) {
                if (is_explicit != NULL && is_explicit[idx]) return 1;
                return deduced[idx].kind == 0 && wasmicc_cx_type_equal_unqual(deduced[idx].type, ct);
            }
            deduced[idx].kind = 0;
            deduced[idx].type = ct;
            deduced[idx].tparam_idx = -1;
            has_deduced[idx] = 1;
            return 1;
        }
        if (conc_is_lval) return 0;
        if (io_score != NULL) (*io_score)++;
        return unify_cx_type(p, pat->pointee, conc, 0, deduced, has_deduced, is_explicit, tparams, tpcnt, io_score);
    }

    if (pat->kind == WASMICC_CX_LREF) {
        if (conc->kind == WASMICC_CX_LREF) {
            if (io_score != NULL) (*io_score) += 2;
            return unify_cx_type(p, pat->pointee, conc->pointee, conc_is_lval < 0 ? -1 : conc_is_lval,
                                 deduced, has_deduced, is_explicit, tparams, tpcnt, io_score);
        }
        if (conc_is_lval < 0) return 0;
        if (!conc_is_lval && (pat->pointee == NULL || !pat->pointee->is_const)) return 0;
        if (io_score != NULL) (*io_score)++;
        return unify_cx_type(p, pat->pointee, conc, conc_is_lval, deduced, has_deduced, is_explicit, tparams, tpcnt, io_score);
    }

    if (pat->kind == WASMICC_CX_PTR) {
        if (conc->kind != WASMICC_CX_PTR) return 0;
        if (io_score != NULL) (*io_score) += 2;
        return unify_cx_type(p, pat->pointee, conc->pointee, 0, deduced, has_deduced, is_explicit, tparams, tpcnt, io_score);
    }

    if (pat->kind == WASMICC_CX_ARRAY) {
        if (conc->kind != WASMICC_CX_ARRAY) return 0;
        if (pat->array_len_tparam_idx >= 0 && (size_t)pat->array_len_tparam_idx < tpcnt) {
            int ni = pat->array_len_tparam_idx;
            if (has_deduced[ni]) {
                if (deduced[ni].kind != 1 || deduced[ni].val != (int64_t)conc->array_len) return 0;
            } else {
                deduced[ni].kind = 1;
                deduced[ni].val = (int64_t)conc->array_len;
                deduced[ni].val_ty = tparams[ni].nontype_ty != NULL
                    ? tparams[ni].nontype_ty : wasmicc_cx_type_prim(WASMICC_CX_INT);
                deduced[ni].tparam_idx = -1;
                has_deduced[ni] = 1;
            }
        } else if (pat->array_len != conc->array_len) {
            return 0;
        }
        if (io_score != NULL) (*io_score) += 2;
        return unify_cx_type(p, pat->elem, conc->elem, 0, deduced, has_deduced, is_explicit, tparams, tpcnt, io_score);
    }

    if (pat->kind == WASMICC_CX_FUNC) {
        size_t fi;
        int has_tail_pack = 0;
        int pack_tp = -1;
        size_t fixed_pcnt;
        if (conc->kind != WASMICC_CX_FUNC) return 0;
        if (!unify_cx_type(p, pat->ret, conc->ret, 0, deduced, has_deduced, is_explicit, tparams, tpcnt, io_score)) {
            return 0;
        }
        if (pat->param_count > 0u) {
            const wasmicc_cx_type *scan_t = pat->params[pat->param_count - 1u];
            while (scan_t != NULL && (scan_t->kind == WASMICC_CX_PTR || scan_t->kind == WASMICC_CX_LREF ||
                                      scan_t->kind == WASMICC_CX_RREF)) {
                scan_t = scan_t->pointee;
            }
            if (scan_t != NULL && scan_t->kind == WASMICC_CX_TPARAM && scan_t->tparam_idx >= 0 &&
                (size_t)scan_t->tparam_idx < tpcnt && tparams[scan_t->tparam_idx].is_pack) {
                has_tail_pack = 1;
                pack_tp = scan_t->tparam_idx;
            }
        }
        if (!has_tail_pack) {
            if (pat->param_count != conc->param_count || pat->is_variadic != conc->is_variadic) return 0;
            for (fi = 0u; fi < pat->param_count; ++fi) {
                if (!unify_cx_type(p, pat->params[fi], conc->params[fi], 0,
                                   deduced, has_deduced, is_explicit, tparams, tpcnt, io_score)) {
                    return 0;
                }
            }
            if (io_score != NULL) (*io_score) += 4;
            return 1;
        }
        fixed_pcnt = pat->param_count - 1u;
        if (conc->param_count < fixed_pcnt) return 0;
        for (fi = 0u; fi < fixed_pcnt; ++fi) {
            if (!unify_cx_type(p, pat->params[fi], conc->params[fi], 0,
                               deduced, has_deduced, is_explicit, tparams, tpcnt, io_score)) {
                return 0;
            }
        }
        if (pack_tp >= 0) {
            size_t pk_cnt = conc->param_count - fixed_pcnt;
            const wasmicc_cx_type *ppat = pat->params[fixed_pcnt];
            wasmicc_cx_targ_desc *pk_arr = pk_cnt > 0u ? (wasmicc_cx_targ_desc *)wasmicc_arena_calloc(
                p->arena, pk_cnt, sizeof(wasmicc_cx_targ_desc)) : NULL;
            size_t pi;
            for (pi = 0u; pi < pk_cnt; ++pi) {
                wasmicc_cx_targ_desc *td_tmp = (wasmicc_cx_targ_desc *)wasmicc_arena_calloc(
                    p->arena, tpcnt, sizeof(wasmicc_cx_targ_desc));
                int *th_tmp = (int *)wasmicc_arena_calloc(p->arena, tpcnt, sizeof(int));
                size_t ti;
                for (ti = 0u; ti < tpcnt; ++ti) td_tmp[ti].tparam_idx = -1;
                if (!unify_cx_type(p, ppat, conc->params[fixed_pcnt + pi], 0,
                                   td_tmp, th_tmp, NULL, tparams, tpcnt, io_score) || !th_tmp[pack_tp]) {
                    return 0;
                }
                pk_arr[pi] = td_tmp[pack_tp];
            }
            deduced[pack_tp].kind = 3;
            deduced[pack_tp].tparam_idx = -1;
            deduced[pack_tp].pack_elems = pk_arr;
            deduced[pack_tp].pack_count = pk_cnt;
            has_deduced[pack_tp] = 1;
        }
        if (io_score != NULL) (*io_score) += 4;
        return 1;
    }

    if (io_score != NULL) (*io_score) += 4;
    if (pat->is_const && !conc->is_const) return 0;
    return wasmicc_cx_type_equal_unqual(pat, conc);
}

static cx_scope *push_tmpl_placeholder_scope(
    cx_parser *p, const cx_template_def *td, const cx_tparam *params, size_t pcnt,
    const wasmicc_cx_targ_desc *exp_args, size_t exp_cnt, wasmicc_span sp)
{
    cx_scope *saved_sc = p->scope;
    size_t i;
    if (td != NULL && td->def_scope != NULL) p->scope = td->def_scope;
    push_scope(p);
    for (i = 0u; i < pcnt; ++i) {
        if (exp_args != NULL && i < exp_cnt) {
            bind_single_tparam(p, &params[i], &exp_args[i], sp);
        } else if (params[i].name != NULL) {
            if (params[i].kind == CXTP_TYPE) {
                wasmicc_cx_type *tt = wasmicc_cx_type_tparam(p->arena, (int)i, params[i].name);
                if (tt != NULL) tt->is_pack = params[i].is_pack;
                insert_sym(p, params[i].name, tt, WASMICC_CXSYM_TYPEDEF, sp);
            } else if (params[i].kind == CXTP_NONTYPE) {
                const wasmicc_cx_type *nt = params[i].nontype_ty != NULL
                    ? params[i].nontype_ty : wasmicc_cx_type_prim(WASMICC_CX_INT);
                wasmicc_cx_sym *sym = insert_sym(p, params[i].name, nt, WASMICC_CXSYM_ENUM_CONST, sp);
                if (sym != NULL) {
                    sym->is_tparam_nontype = 1;
                    sym->tparam_idx = (int)i;
                    sym->has_const_int = 1;
                    sym->const_int_val = 1;
                    sym->enum_val = 1;
                }
            } else if (params[i].kind == CXTP_TMPL) {
                cx_template_def *ptd = (cx_template_def *)wasmicc_arena_calloc(
                    p->arena, 1u, sizeof(cx_template_def));
                if (ptd != NULL) {
                    ptd->kind = CXTMPL_CLASS;
                    ptd->name = params[i].name;
                    ptd->spec_start = i + 1u;
                    ptd->has_body = -1;
                    insert_template(p, ptd);
                }
            }
        }
    }
    return saved_sc;
}

static int match_tmpl_spec_pattern(
    cx_parser *p, cx_template_def *primary, const cx_tmpl_spec *spec,
    const wasmicc_cx_targ_desc *concrete, size_t ccnt,
    wasmicc_cx_targ_desc **out_deduced, int *out_score, wasmicc_span sp)
{
    size_t saved_pos = p->pos;
    int saved_pg = p->pending_gt;
    wasmicc_diag_list *saved_diags = p->diags;
    cx_scope *saved_sc = push_tmpl_placeholder_scope(
        p, primary, spec->params, spec->param_count, NULL, 0u, sp);
    wasmicc_cx_targ_desc *pats = NULL;
    size_t pat_cnt = 0u, i;
    int ok = 1, score = 0;
    wasmicc_cx_targ_desc *ded = spec->param_count > 0u
        ? (wasmicc_cx_targ_desc *)wasmicc_arena_calloc(p->arena, spec->param_count, sizeof(wasmicc_cx_targ_desc))
        : NULL;
    int *has = spec->param_count > 0u
        ? (int *)wasmicc_arena_calloc(p->arena, spec->param_count, sizeof(int)) : NULL;
    for (i = 0u; i < spec->param_count; ++i) ded[i].tparam_idx = -1;

    p->pos = spec->pat_start;
    p->pending_gt = 0;
    p->diags = NULL;
    if (!parse_tmpl_arg_list(p, primary, &pats, &pat_cnt, sp) || pat_cnt != ccnt) {
        ok = 0;
    } else {
        for (i = 0u; i < pat_cnt; ++i) {
            if (pats[i].kind != concrete[i].kind) { ok = 0; break; }
            if (pats[i].kind == 0) {
                if (!unify_cx_type(p, pats[i].type, concrete[i].type, -1, ded, has, NULL,
                                   spec->params, spec->param_count, &score)) {
                    ok = 0; break;
                }
            } else if (pats[i].kind == 1) {
                if (pats[i].tparam_idx >= 0 && (size_t)pats[i].tparam_idx < spec->param_count) {
                    int ni = pats[i].tparam_idx;
                    if (has[ni] && ded[ni].val != concrete[i].val) { ok = 0; break; }
                    ded[ni].kind = 1; ded[ni].val = concrete[i].val;
                    ded[ni].val_ty = concrete[i].val_ty; ded[ni].tparam_idx = -1; has[ni] = 1;
                } else {
                    if (pats[i].val != concrete[i].val) { ok = 0; break; }
                    score += 4;
                }
            } else {
                if (pats[i].tparam_idx >= 0 && (size_t)pats[i].tparam_idx < spec->param_count) {
                    int ti = pats[i].tparam_idx;
                    ded[ti].kind = 2; ded[ti].tmpl_def = concrete[i].tmpl_def;
                    ded[ti].tmpl_name = concrete[i].tmpl_name; ded[ti].tparam_idx = -1; has[ti] = 1;
                } else {
                    if (pats[i].tmpl_def != concrete[i].tmpl_def) { ok = 0; break; }
                    score += 4;
                }
            }
        }
        for (i = 0u; ok && i < spec->param_count; ++i) {
            if (!has[i]) ok = 0;
        }
    }

    p->scope = saved_sc;
    p->pos = saved_pos;
    p->pending_gt = saved_pg;
    p->diags = saved_diags;
    *out_deduced = ded;
    *out_score = score;
    return ok;
}

static wasmicc_cx_type *instantiate_class_template(
    cx_parser *p, cx_template_def *td, const wasmicc_cx_targ_desc *args, size_t acnt, wasmicc_span sp)
{
    size_t i;
    const cx_tparam *use_params;
    size_t use_pcnt;
    const wasmicc_cx_targ_desc *use_args;
    size_t use_acnt;
    size_t body_start, body_end;
    int use_union = td->is_union, use_class = !td->is_struct;
    const cx_tmpl_spec *best_spec = NULL;
    int best_score = -1;
    wasmicc_cx_targ_desc *best_ded = NULL;
    wasmicc_cx_type *rec;
    wasmicc_cx_mangle_targ *margs;
    const char *dtag, *mtag;
    size_t saved_pos;
    int saved_pg;
    cx_namespace *saved_ns;
    cx_scope *saved_sc;

    if (td == NULL) return NULL;
    if (td->has_body == -1) {
        wasmicc_cx_type *tpt = wasmicc_cx_type_tparam(p->arena, (int)(td->spec_start - 1u), td->name);
        if (acnt > 0u && args != NULL) {
            wasmicc_cx_targ_desc *cp = (wasmicc_cx_targ_desc *)wasmicc_arena_alloc(
                p->arena, acnt * sizeof(wasmicc_cx_targ_desc));
            memcpy(cp, args, acnt * sizeof(wasmicc_cx_targ_desc));
            tpt->tmpl_args = cp;
            tpt->tmpl_arg_count = acnt;
        }
        return tpt;
    }

    for (i = 0u; i < td->inst_count; ++i) {
        const cx_tmpl_inst *inst = &td->insts[i];
        size_t k;
        int eq = (inst->arg_count == acnt);
        for (k = 0u; eq && k < acnt; ++k) {
            if (!targ_desc_equal(&inst->args[k], &args[k])) eq = 0;
        }
        if (eq) return inst->cls_type;
    }

    for (i = 0u; i < td->spec_count; ++i) {
        const cx_tmpl_spec *sp_it = &td->specs[i];
        wasmicc_cx_targ_desc *ded = NULL;
        int sc = 0;
        if (match_tmpl_spec_pattern(p, td, sp_it, args, acnt, &ded, &sc, sp)) {
            if (sp_it->is_explicit_full) sc = 100000;
            if (best_spec == NULL || sc > best_score) {
                best_spec = sp_it;
                best_score = sc;
                best_ded = ded;
            }
        }
    }

    if (best_spec != NULL) {
        use_params = best_spec->params;
        use_pcnt = best_spec->param_count;
        use_args = best_ded;
        use_acnt = best_spec->param_count;
        body_start = best_spec->decl_start;
        body_end = best_spec->decl_end;
    } else {
        if (!td->has_body && td->spec_end <= td->spec_start) return NULL;
        use_params = td->params;
        use_pcnt = td->param_count;
        use_args = args;
        use_acnt = acnt;
        body_start = td->spec_start;
        body_end = td->spec_end;
    }
    (void)body_end;

    {
        size_t fm_cnt = 0u;
        flatten_mangle_targs(p->arena, args, acnt, &margs, &fm_cnt);
        dtag = format_tmpl_display_tag(p->arena, td->name, args, acnt);
        mtag = wasmicc_cx_mangle_tmpl_name(p->arena, td->name, margs, fm_cnt);
    }
    rec = wasmicc_cx_type_record(p->arena, dtag, use_union);
    rec->mangled_tag = mtag;
    rec->tmpl_def = td;
    if (acnt > 0u) {
        wasmicc_cx_targ_desc *cp = (wasmicc_cx_targ_desc *)wasmicc_arena_alloc(
            p->arena, acnt * sizeof(wasmicc_cx_targ_desc));
        memcpy(cp, args, acnt * sizeof(wasmicc_cx_targ_desc));
        rec->tmpl_args = cp;
        rec->tmpl_arg_count = acnt;
    }

    if (td->inst_count == td->inst_cap) {
        size_t nc = td->inst_cap == 0u ? 8u : td->inst_cap * 2u;
        cx_tmpl_inst *ni = (cx_tmpl_inst *)wasmicc_arena_alloc(p->arena, nc * sizeof(cx_tmpl_inst));
        if (td->inst_count > 0u) memcpy(ni, td->insts, td->inst_count * sizeof(cx_tmpl_inst));
        td->insts = ni; td->inst_cap = nc;
    }
    {
        cx_tmpl_inst *slot = &td->insts[td->inst_count++];
        memset(slot, 0, sizeof(*slot));
        slot->args = (wasmicc_cx_targ_desc *)rec->tmpl_args;
        slot->arg_count = acnt;
        slot->cls_type = rec;
    }

    saved_pos = p->pos;
    saved_pg = p->pending_gt;
    saved_ns = p->cur_ns;
    if (p->inst_depth < 32u) {
        p->inst_stack[p->inst_depth].desc = dtag;
        p->inst_stack[p->inst_depth].span = sp;
        p->inst_depth++;
    } else {
        error_always(p, sp, "template instantiation depth exceeded", NULL);
        p->pos = saved_pos;
        p->pending_gt = saved_pg;
        return rec;
    }

    p->cur_ns = td->def_ns != NULL ? td->def_ns : p->cur_ns;
    saved_sc = push_tmpl_scope(p, td, use_params, use_pcnt, use_args, use_acnt, sp);
    p->pos = body_start;
    p->pending_gt = 0;
    parse_record_spec_into(p, use_union, use_class, rec);

    for (i = 0u; i < td->oom_count; ++i) {
        const cx_tmpl_oom *oom = &td->ooms[i];
        cx_tmpl_spec tmp_spec;
        wasmicc_cx_targ_desc *oded = NULL;
        int osc = 0;
        memset(&tmp_spec, 0, sizeof(tmp_spec));
        tmp_spec.params = oom->params;
        tmp_spec.param_count = oom->param_count;
        tmp_spec.pat_start = oom->pat_start;
        tmp_spec.pat_end = oom->pat_end;
        if (match_tmpl_spec_pattern(p, td, &tmp_spec, args, acnt, &oded, &osc, sp)) {
            cx_scope *oom_sc = push_tmpl_scope(p, td, oom->params, oom->param_count, oded, oom->param_count, sp);
            p->pos = oom->decl_start;
            p->pending_gt = 0;
            parse_top_decl(p, p->cur_tu, p->cur_tu_cap);
            p->scope = oom_sc;
        }
    }

    p->scope = saved_sc;
    p->cur_ns = saved_ns;
    if (p->inst_depth > 0u) p->inst_depth--;
    p->pos = saved_pos;
    p->pending_gt = saved_pg;
    return rec;
}

static wasmicc_cx_sym *instantiate_func_template(
    cx_parser *p, cx_template_def *td, const wasmicc_cx_targ_desc *args, size_t acnt,
    const wasmicc_cx_type *enclosing_cls, wasmicc_span sp)
{
    size_t i;
    size_t saved_pos;
    int saved_pg;
    cx_namespace *saved_ns;
    cx_scope *saved_sc;
    const wasmicc_cx_type *saved_cls;
    cx_decl_specs ds;
    cx_declarator decl;
    int is_const_m = 0, rq = 0;
    const wasmicc_cx_type *u_fty, *c_fty, *rec;
    wasmicc_cx_sym *sym;
    wasmicc_cx_mangle_targ *margs;
    wasmicc_cx_decl *d;
    const char *mname;
    const wasmicc_cx_type *saved_ret;
    const char *saved_fn;
    wasmicc_cx_sym *saved_this;

    if (td == NULL) return NULL;
    rec = (enclosing_cls != NULL) ? enclosing_cls : td->enclosing_class;

    for (i = 0u; i < td->inst_count; ++i) {
        const cx_tmpl_inst *inst = &td->insts[i];
        size_t k;
        int eq = (inst->arg_count == acnt);
        for (k = 0u; eq && k < acnt; ++k) {
            if (!targ_desc_equal(&inst->args[k], &args[k])) eq = 0;
        }
        if (eq && inst->func_sym != NULL) return inst->func_sym;
    }

    saved_pos = p->pos;
    saved_pg = p->pending_gt;
    saved_ns = p->cur_ns;
    saved_cls = p->cur_class;
    saved_ret = p->cur_ret_type;
    saved_fn = p->cur_func_name;
    saved_this = p->cur_this_sym;

    if (p->inst_depth < 32u) {
        p->inst_stack[p->inst_depth].desc = format_tmpl_display_tag(p->arena, td->name, args, acnt);
        p->inst_stack[p->inst_depth].span = sp;
        p->inst_depth++;
    }

    p->cur_ns = td->def_ns != NULL ? td->def_ns : p->cur_ns;
    if (rec != NULL) p->cur_class = rec;
    saved_sc = push_tmpl_scope(p, td, td->params, td->param_count, args, acnt, sp);

    p->pos = td->decl_start;
    p->pending_gt = 0;
    if (td->is_generic_lambda) {
        const wasmicc_cx_type **ap = td->param_count > 0u ? (const wasmicc_cx_type **)wasmicc_arena_alloc(
            p->arena, td->param_count * sizeof(const wasmicc_cx_type *)) : NULL;
        size_t ai;
        for (ai = 0u; ai < td->param_count; ++ai) {
            ap[ai] = (ai < acnt && args[ai].kind == 0 && args[ai].type != NULL)
                ? args[ai].type
                : wasmicc_cx_type_tparam(p->arena, (int)ai, td->params[ai].name);
        }
        p->auto_param_types = ap;
        p->auto_param_count = td->param_count;
        p->auto_param_cursor = 0u;
        parse_declarator(p, wasmicc_cx_type_prim(WASMICC_CX_VOID), 1, &decl);
        p->auto_param_types = NULL;
        p->auto_param_count = 0u;
        p->auto_param_cursor = 0u;
        memset(&ds, 0, sizeof(ds));
        ds.type = wasmicc_cx_type_prim(WASMICC_CX_VOID);
        if (match_kw(p, WASMICC_CPPKW_MUTABLE)) {}
        if (match_kw(p, WASMICC_CPPKW_NOEXCEPT)) {
            if (at_punct(p, WASMICC_CPPPUNCT_LPAREN)) skip_balanced_parens(p);
        }
        if (match_punct(p, WASMICC_CPPPUNCT_ARROW)) {
            const wasmicc_cx_type *trt = parse_typename(p);
            if (decl.type != NULL && decl.type->kind == WASMICC_CX_FUNC) {
                decl.type = wasmicc_cx_type_func(
                    p->arena, trt, decl.type->params, decl.type->param_count, decl.type->is_variadic);
                decl.has_trailing_ret = 1;
            }
        }
        ds.is_auto = !decl.has_trailing_ret;
        is_const_m = td->lambda_is_const;
    } else {
        parse_decl_specs(p, &ds);
        parse_declarator(p, ds.type, 0, &decl);
        if (rec != NULL && match_kw(p, WASMICC_CPPKW_CONST)) is_const_m = 1;
        if (rec != NULL) {
            if (match_punct(p, WASMICC_CPPPUNCT_ANDAND)) rq = 2;
            else if (match_punct(p, WASMICC_CPPPUNCT_AMP)) rq = 1;
        }
    }
    u_fty = decl.type;

    if (rec != NULL && !ds.is_static && u_fty != NULL && u_fty->kind == WASMICC_CX_FUNC) {
        const wasmicc_cx_type *rt = is_const_m ? wasmicc_cx_type_qual(p->arena, rec, 1, 0) : rec;
        const wasmicc_cx_type *this_pt = wasmicc_cx_type_ptr(p->arena, rt);
        const wasmicc_cx_type **c_ptys = (const wasmicc_cx_type **)wasmicc_arena_alloc(
            p->arena, (u_fty->param_count + 1u) * sizeof(const wasmicc_cx_type *));
        size_t k;
        c_ptys[0] = this_pt;
        for (k = 0u; k < u_fty->param_count; ++k) c_ptys[k + 1u] = u_fty->params[k];
        c_fty = wasmicc_cx_type_func(p->arena, u_fty->ret, c_ptys, u_fty->param_count + 1u, u_fty->is_variadic);
    } else {
        c_fty = u_fty;
    }

    {
        size_t fm_cnt = 0u;
        flatten_mangle_targs(p->arena, args, acnt, &margs, &fm_cnt);
        if (rec != NULL && rec->cls != NULL) {
            mname = wasmicc_cx_mangle_method_tmpl(
                p->arena, rec->cls->ns_parts, rec->cls->ns_count,
                ds.is_static ? 0 : (is_const_m | (rq << 1)), 0,
                td->name, u_fty, margs, fm_cnt);
        } else {
            mname = wasmicc_cx_mangle_func_tmpl(
                p->arena, td->ns_parts, td->ns_count, td->name, u_fty, margs, fm_cnt);
        }
    }

    sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    sym->name = td->name;
    sym->mangled_name = mname;
    sym->type = c_fty;
    sym->kind = WASMICC_CXSYM_FUNC;
    sym->span = td->span;
    sym->is_inline = 1;
    sym->is_static = ds.is_static;
    sym->is_constexpr = ds.is_constexpr;
    sym->is_member_func = (rec != NULL && !ds.is_static);
    sym->is_const_method = is_const_m;
    sym->ref_qual = rq;
    sym->default_args = decl.default_args;
    sym->default_arg_count = decl.param_count;

    if (td->inst_count == td->inst_cap) {
        size_t nc = td->inst_cap == 0u ? 8u : td->inst_cap * 2u;
        cx_tmpl_inst *ni = (cx_tmpl_inst *)wasmicc_arena_alloc(p->arena, nc * sizeof(cx_tmpl_inst));
        if (td->inst_count > 0u) memcpy(ni, td->insts, td->inst_count * sizeof(cx_tmpl_inst));
        td->insts = ni; td->inst_cap = nc;
    }
    {
        cx_tmpl_inst *slot = &td->insts[td->inst_count++];
        wasmicc_cx_targ_desc *cp = acnt > 0u ? (wasmicc_cx_targ_desc *)wasmicc_arena_alloc(
            p->arena, acnt * sizeof(wasmicc_cx_targ_desc)) : NULL;
        if (acnt > 0u) memcpy(cp, args, acnt * sizeof(wasmicc_cx_targ_desc));
        slot->args = cp;
        slot->arg_count = acnt;
        slot->cls_type = NULL;
        slot->func_sym = sym;
    }

    if (td->is_generic_lambda || at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        size_t body_start = td->is_generic_lambda ? td->spec_start : p->pos;
        d = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
        d->kind = WASMICC_CXDECL_FUNC;
        d->sym = sym;
        d->span = td->span;
        d->param_count = c_fty != NULL ? c_fty->param_count : 0u;
        if (d->param_count > 0u) {
            size_t k;
            d->params = (wasmicc_cx_sym **)wasmicc_arena_alloc(p->arena, d->param_count * sizeof(wasmicc_cx_sym *));
            p->cur_func_name = td->name;
            push_scope_kind(p, CXSCOPE_FUNC);
            if (sym->is_member_func) {
                wasmicc_cx_sym *ts = insert_sym(p, "this", c_fty->params[0], WASMICC_CXSYM_PARAM, sym->span);
                d->params[0] = ts;
                p->cur_this_sym = ts;
                for (k = 0u; k < decl.param_count; ++k) {
                    const char *pn = decl.param_names != NULL ? decl.param_names[k] : NULL;
                    if (pn == NULL) pn = fmt_temp_name(p, "_arg", p->temp_counter++);
                    d->params[k + 1u] = insert_sym(p, pn, c_fty->params[k + 1u], WASMICC_CXSYM_PARAM, sym->span);
                }
            } else {
                p->cur_this_sym = NULL;
                for (k = 0u; k < decl.param_count; ++k) {
                    const char *pn = decl.param_names != NULL ? decl.param_names[k] : NULL;
                    if (pn == NULL) pn = fmt_temp_name(p, "_arg", p->temp_counter++);
                    d->params[k] = insert_sym(p, pn, c_fty->params[k], WASMICC_CXSYM_PARAM, sym->span);
                }
            }
            if (decl.ppack_name != NULL && decl.ppack_start + decl.ppack_count <= decl.param_count) {
                size_t poff = sym->is_member_func ? 1u : 0u;
                scope_bind_ppack(p, p->scope, decl.ppack_name, &d->params[poff + decl.ppack_start], decl.ppack_count);
            }
            p->cur_ret_type = c_fty != NULL ? c_fty->ret : wasmicc_cx_type_prim(WASMICC_CX_VOID);
            p->pos = body_start;
            {
                int saved_da = p->deduce_ret_auto;
                const wasmicc_cx_type *saved_drt = p->deduced_ret_type;
                if (ds.is_auto && !decl.has_trailing_ret) {
                    p->deduce_ret_auto = ds.is_decltype_auto ? 2 : 1;
                    p->deduced_ret_type = NULL;
                    p->cur_ret_type = NULL;
                } else {
                    p->deduce_ret_auto = 0;
                    p->deduced_ret_type = NULL;
                }
                d->body = parse_block(p);
                if (ds.is_auto && !decl.has_trailing_ret) {
                    const wasmicc_cx_type *rt = p->deduced_ret_type != NULL
                        ? p->deduced_ret_type : wasmicc_cx_type_prim(WASMICC_CX_VOID);
                    sym->type = wasmicc_cx_type_func(
                        p->arena, rt, c_fty->params, c_fty->param_count, c_fty->is_variadic);
                }
                p->deduce_ret_auto = saved_da;
                p->deduced_ret_type = saved_drt;
            }
            pop_scope(p);
        } else {
            p->cur_func_name = td->name;
            push_scope_kind(p, CXSCOPE_FUNC);
            if (decl.ppack_name != NULL) {
                scope_bind_ppack(p, p->scope, decl.ppack_name, NULL, 0u);
            }
            p->cur_this_sym = NULL;
            p->cur_ret_type = c_fty != NULL ? c_fty->ret : wasmicc_cx_type_prim(WASMICC_CX_VOID);
            p->pos = body_start;
            {
                int saved_da = p->deduce_ret_auto;
                const wasmicc_cx_type *saved_drt = p->deduced_ret_type;
                if (ds.is_auto && !decl.has_trailing_ret) {
                    p->deduce_ret_auto = ds.is_decltype_auto ? 2 : 1;
                    p->deduced_ret_type = NULL;
                    p->cur_ret_type = NULL;
                } else {
                    p->deduce_ret_auto = 0;
                    p->deduced_ret_type = NULL;
                }
                d->body = parse_block(p);
                if (ds.is_auto && !decl.has_trailing_ret) {
                    const wasmicc_cx_type *rt = p->deduced_ret_type != NULL
                        ? p->deduced_ret_type : wasmicc_cx_type_prim(WASMICC_CX_VOID);
                    sym->type = wasmicc_cx_type_func(
                        p->arena, rt, c_fty->params, c_fty->param_count, c_fty->is_variadic);
                }
                p->deduce_ret_auto = saved_da;
                p->deduced_ret_type = saved_drt;
            }
            pop_scope(p);
        }
        if (sym->is_constexpr) sym->constexpr_decl = d;
        if (p->cur_tu != NULL && p->cur_tu_cap != NULL) append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
    }

    p->scope = saved_sc;
    p->cur_ns = saved_ns;
    p->cur_class = saved_cls;
    p->cur_ret_type = saved_ret;
    p->cur_func_name = saved_fn;
    p->cur_this_sym = saved_this;
    if (p->inst_depth > 0u) p->inst_depth--;
    p->pos = saved_pos;
    p->pending_gt = saved_pg;
    return sym;
}

static int cx_type_has_tparam(const wasmicc_cx_type *t)
{
    size_t i;
    if (t == NULL) return 0;
    if (t->kind == WASMICC_CX_TPARAM) return 1;
    if (t->kind == WASMICC_CX_ARRAY && t->array_len_tparam_idx >= 0) return 1;
    if ((t->kind == WASMICC_CX_PTR || t->kind == WASMICC_CX_LREF || t->kind == WASMICC_CX_RREF) &&
        cx_type_has_tparam(t->pointee)) {
        return 1;
    }
    if (t->kind == WASMICC_CX_ARRAY && cx_type_has_tparam(t->elem)) return 1;
    if (t->kind == WASMICC_CX_FUNC) {
        if (cx_type_has_tparam(t->ret)) return 1;
        for (i = 0u; i < t->param_count; ++i) {
            if (cx_type_has_tparam(t->params[i])) return 1;
        }
    }
    for (i = 0u; i < t->tmpl_arg_count; ++i) {
        if (t->tmpl_args[i].kind == 0 && cx_type_has_tparam(t->tmpl_args[i].type)) return 1;
        if ((t->tmpl_args[i].kind == 1 || t->tmpl_args[i].kind == 2) &&
            t->tmpl_args[i].tparam_idx >= 0) {
            return 1;
        }
    }
    return 0;
}

static int deduce_func_template(
    cx_parser *p, cx_template_def *td,
    const wasmicc_cx_targ_desc *exp_args, size_t exp_cnt,
    wasmicc_cx_expr *const *raw_args, size_t raw_acnt,
    wasmicc_cx_targ_desc **out_args, size_t *out_cnt, wasmicc_span sp)
{
    size_t saved_pos = p->pos;
    int saved_pg = p->pending_gt;
    wasmicc_diag_list *saved_diags = p->diags;
    cx_scope *saved_sc;
    cx_decl_specs ds;
    cx_declarator decl;
    size_t k, req = 0u;
    int ok = 1;
    wasmicc_cx_targ_desc *ded;
    int *has, *is_exp;

    if (td == NULL || exp_cnt > td->param_count) return 0;
    saved_sc = push_tmpl_placeholder_scope(
        p, td, td->params, td->param_count, exp_args, exp_cnt, sp);

    p->pos = td->decl_start;
    p->pending_gt = 0;
    p->diags = NULL;
    p->sfinae_depth++;
    p->sfinae_failed = 0;
    if (td->is_generic_lambda) {
        const wasmicc_cx_type **ap = td->param_count > 0u ? (const wasmicc_cx_type **)wasmicc_arena_alloc(
            p->arena, td->param_count * sizeof(const wasmicc_cx_type *)) : NULL;
        size_t ai;
        for (ai = 0u; ai < td->param_count; ++ai) {
            ap[ai] = wasmicc_cx_type_tparam(p->arena, (int)ai, td->params[ai].name);
        }
        p->auto_param_types = ap;
        p->auto_param_count = td->param_count;
        p->auto_param_cursor = 0u;
        parse_declarator(p, wasmicc_cx_type_prim(WASMICC_CX_VOID), 1, &decl);
        p->auto_param_types = NULL;
        p->auto_param_count = 0u;
        p->auto_param_cursor = 0u;
    } else {
        parse_decl_specs(p, &ds);
        parse_declarator(p, ds.type, 0, &decl);
    }
    if (p->sfinae_failed) ok = 0;

    if (decl.type == NULL || decl.type->kind != WASMICC_CX_FUNC) {
        ok = 0;
    } else {
        size_t u_params = decl.type->param_count;
        if (decl.pack_param_idx >= 0) {
            size_t pk_req = (size_t)decl.pack_param_idx;
            if (raw_acnt < pk_req) ok = 0;
        } else {
            if (decl.default_args != NULL) {
                for (k = 0u; k < u_params && k < decl.param_count; ++k) {
                    if (decl.default_args[k] == NULL) req = k + 1u;
                }
            } else {
                req = u_params;
            }
            if (raw_acnt < req || (!decl.type->is_variadic && raw_acnt > u_params)) ok = 0;
        }
    }

    ded = td->param_count > 0u ? (wasmicc_cx_targ_desc *)wasmicc_arena_calloc(
        p->arena, td->param_count, sizeof(wasmicc_cx_targ_desc)) : NULL;
    has = td->param_count > 0u ? (int *)wasmicc_arena_calloc(p->arena, td->param_count, sizeof(int)) : NULL;
    is_exp = td->param_count > 0u ? (int *)wasmicc_arena_calloc(p->arena, td->param_count, sizeof(int)) : NULL;
    for (k = 0u; k < td->param_count; ++k) ded[k].tparam_idx = -1;

    for (k = 0u; k < exp_cnt && k < td->param_count; ++k) {
        if (td->params[k].is_pack) {
            if (exp_args[k].kind == 3) {
                ded[k] = exp_args[k];
                has[k] = 1;
                is_exp[k] = 1;
            } else {
                size_t p_cnt = exp_cnt - k;
                wasmicc_cx_targ_desc *pk = (wasmicc_cx_targ_desc *)wasmicc_arena_alloc(
                    p->arena, p_cnt * sizeof(wasmicc_cx_targ_desc));
                memcpy(pk, &exp_args[k], p_cnt * sizeof(wasmicc_cx_targ_desc));
                ded[k].kind = 3;
                ded[k].pack_elems = pk;
                ded[k].pack_count = p_cnt;
                has[k] = 1;
                is_exp[k] = 1;
                break;
            }
        } else {
            ded[k] = exp_args[k];
            has[k] = 1;
            is_exp[k] = 1;
        }
    }

    if (ok) {
        size_t fixed_end = (decl.pack_param_idx >= 0 && (size_t)decl.pack_param_idx < decl.type->param_count)
            ? (size_t)decl.pack_param_idx : decl.type->param_count;
        for (k = 0u; k < raw_acnt && k < fixed_end; ++k) {
            const wasmicc_cx_type *pt = decl.type->params[k];
            const wasmicc_cx_type *at = raw_args[k] != NULL ? raw_args[k]->type : NULL;
            if (!wasmicc_cx_type_is_ref(pt) && at != NULL) {
                at = wasmicc_cx_type_decay(p->arena, at);
            }
            if (cx_type_has_tparam(pt)) {
                if (!unify_cx_type(p, pt, at, raw_args[k] != NULL && is_lvalue_expr(raw_args[k]),
                                   ded, has, is_exp, td->params, td->param_count, NULL)) {
                    ok = 0;
                    break;
                }
            }
        }
        if (ok && decl.pack_param_idx >= 0 && (size_t)decl.pack_param_idx < decl.type->param_count) {
            const wasmicc_cx_type *pat = decl.type->params[decl.pack_param_idx];
            int pack_tp = -1;
            const wasmicc_cx_type *scan_t = pat;
            size_t pk_idx;
            while (scan_t != NULL && (scan_t->kind == WASMICC_CX_PTR || scan_t->kind == WASMICC_CX_LREF ||
                                      scan_t->kind == WASMICC_CX_RREF)) {
                scan_t = scan_t->pointee;
            }
            if (scan_t != NULL && scan_t->kind == WASMICC_CX_TPARAM && scan_t->tparam_idx >= 0 &&
                (size_t)scan_t->tparam_idx < td->param_count && td->params[scan_t->tparam_idx].is_pack) {
                pack_tp = scan_t->tparam_idx;
            }
            if (pack_tp < 0) {
                for (pk_idx = 0u; pk_idx < td->param_count; ++pk_idx) {
                    if (td->params[pk_idx].is_pack) { pack_tp = (int)pk_idx; break; }
                }
            }
            if (pack_tp >= 0 && !(is_exp != NULL && is_exp[pack_tp])) {
                size_t pk_start = (size_t)decl.pack_param_idx;
                size_t pk_cnt = (raw_acnt > pk_start) ? (raw_acnt - pk_start) : 0u;
                wasmicc_cx_targ_desc *pk_arr = pk_cnt > 0u ? (wasmicc_cx_targ_desc *)wasmicc_arena_calloc(
                    p->arena, pk_cnt, sizeof(wasmicc_cx_targ_desc)) : NULL;
                for (pk_idx = 0u; pk_idx < pk_cnt; ++pk_idx) {
                    wasmicc_cx_targ_desc *tmp_d = (wasmicc_cx_targ_desc *)wasmicc_arena_calloc(
                        p->arena, td->param_count, sizeof(wasmicc_cx_targ_desc));
                    int *tmp_h = (int *)wasmicc_arena_calloc(p->arena, td->param_count, sizeof(int));
                    const wasmicc_cx_type *at = raw_args[pk_start + pk_idx] != NULL ? raw_args[pk_start + pk_idx]->type : NULL;
                    size_t ti;
                    for (ti = 0u; ti < td->param_count; ++ti) tmp_d[ti].tparam_idx = -1;
                    if (!wasmicc_cx_type_is_ref(pat) && at != NULL) at = wasmicc_cx_type_decay(p->arena, at);
                    if (!unify_cx_type(p, pat, at,
                                       raw_args[pk_start + pk_idx] != NULL && is_lvalue_expr(raw_args[pk_start + pk_idx]),
                                       tmp_d, tmp_h, NULL, td->params, td->param_count, NULL) || !tmp_h[pack_tp]) {
                        ok = 0;
                        break;
                    }
                    pk_arr[pk_idx] = tmp_d[pack_tp];
                }
                if (ok) {
                    ded[pack_tp].kind = 3;
                    ded[pack_tp].tparam_idx = -1;
                    ded[pack_tp].pack_elems = pk_arr;
                    ded[pack_tp].pack_count = pk_cnt;
                    has[pack_tp] = 1;
                }
            }
        }
    }

    if (ok) {
        for (k = 0u; k < td->param_count; ++k) {
            if (!has[k]) {
                if (td->params[k].has_default) {
                    cx_scope *def_sc = push_tmpl_scope(p, td, td->params, td->param_count, ded, k, sp);
                    p->pos = td->params[k].def_start;
                    p->pending_gt = 0;
                    p->sfinae_failed = 0;
                    if (td->params[k].kind == CXTP_TYPE) {
                        ded[k].kind = 0;
                        p->in_tmpl_args++;
                        ded[k].type = parse_typename(p);
                        p->in_tmpl_args--;
                        ded[k].tparam_idx = -1;
                        has[k] = 1;
                    } else if (td->params[k].kind == CXTP_NONTYPE) {
                        int64_t val = 0;
                        p->in_tmpl_args++;
                        (void)cx_eval_int(parse_cond(p), &val);
                        p->in_tmpl_args--;
                        ded[k].kind = 1;
                        ded[k].val = val;
                        ded[k].val_ty = td->params[k].nontype_ty;
                        ded[k].tparam_idx = -1;
                        has[k] = 1;
                    }
                    p->scope = def_sc;
                    if (p->sfinae_failed) { ok = 0; break; }
                }
                if (!has[k]) { ok = 0; break; }
            }
        }
    }

    p->sfinae_depth--;
    p->sfinae_failed = 0;
    p->scope = saved_sc;
    p->pos = saved_pos;
    p->pending_gt = saved_pg;
    p->diags = saved_diags;
    *out_args = ded;
    *out_cnt = td->param_count;
    return ok;
}

static int cx_targ_is_dependent(const wasmicc_cx_targ_desc *a)
{
    if (a == NULL) return 0;
    if (a->kind == 0) return cx_type_has_tparam(a->type);
    return a->tparam_idx >= 0;
}

static wasmicc_cx_type *parse_and_instantiate_tmpl_type(
    cx_parser *p, cx_template_def *td, wasmicc_span sp)
{
    wasmicc_cx_targ_desc *args = NULL;
    size_t acnt = 0u, i;
    int is_dep = 0;
    if (td == NULL || !at_punct(p, WASMICC_CPPPUNCT_LT)) return NULL;
    if (!parse_tmpl_arg_list(p, td, &args, &acnt, sp)) return NULL;
    for (i = 0u; i < acnt; ++i) {
        if (cx_targ_is_dependent(&args[i])) { is_dep = 1; break; }
    }
    if (is_dep) {
        wasmicc_cx_type *dt = wasmicc_cx_type_tparam(p->arena, -1, td->name);
        if (dt != NULL) {
            dt->tmpl_def = td;
            if (acnt > 0u) {
                wasmicc_cx_targ_desc *cp = (wasmicc_cx_targ_desc *)wasmicc_arena_alloc(
                    p->arena, acnt * sizeof(wasmicc_cx_targ_desc));
                memcpy(cp, args, acnt * sizeof(wasmicc_cx_targ_desc));
                dt->tmpl_args = cp;
                dt->tmpl_arg_count = acnt;
            }
        }
        return dt;
    }
    if (td->kind == CXTMPL_ALIAS) {
        size_t saved_pos = p->pos;
        int saved_pg = p->pending_gt;
        cx_scope *saved_sc = push_tmpl_scope(p, td, td->params, td->param_count, args, acnt, sp);
        const wasmicc_cx_type *res;
        p->pos = td->spec_start;
        p->pending_gt = 0;
        res = parse_typename(p);
        p->scope = saved_sc;
        p->pos = saved_pos;
        p->pending_gt = saved_pg;
        return (wasmicc_cx_type *)res;
    }
    if (td->kind == CXTMPL_CLASS) {
        return instantiate_class_template(p, td, args, acnt, sp);
    }
    return NULL;
}

static const wasmicc_cx_type *deduce_auto_type(
    cx_parser *p, const cx_decl_specs *ds, const wasmicc_cx_type *decl_ty, const wasmicc_cx_expr *init);
static int is_static_init_const(const wasmicc_cx_expr *e);

static wasmicc_cx_sym *instantiate_var_template(
    cx_parser *p, cx_template_def *td, const wasmicc_cx_targ_desc *args, size_t acnt, wasmicc_span sp)
{
    size_t i;
    wasmicc_cx_targ_desc filled[32];
    size_t saved_pos;
    int saved_pg;
    cx_namespace *saved_ns;
    cx_scope *saved_sc;
    cx_decl_specs ds;
    cx_declarator decl;
    wasmicc_cx_expr *init = NULL;
    wasmicc_cx_sym *sym;
    wasmicc_cx_mangle_targ *margs;
    const char *mname;

    if (td == NULL || td->kind != CXTMPL_VAR) return NULL;
    if (acnt < td->param_count && td->param_count <= 32u) {
        for (i = 0u; i < acnt; ++i) filled[i] = args[i];
        for (i = acnt; i < td->param_count; ++i) {
            if (!td->params[i].has_default) break;
            cx_scope *def_sc = push_tmpl_scope(p, td, td->params, td->param_count, filled, i, sp);
            size_t s_pos = p->pos;
            int s_pg = p->pending_gt;
            p->pos = td->params[i].def_start;
            p->pending_gt = 0;
            memset(&filled[i], 0, sizeof(filled[i]));
            filled[i].tparam_idx = -1;
            if (td->params[i].kind == CXTP_TYPE) {
                filled[i].kind = 0;
                p->in_tmpl_args++;
                filled[i].type = parse_typename(p);
                p->in_tmpl_args--;
            } else if (td->params[i].kind == CXTP_NONTYPE) {
                int64_t val = 0;
                p->in_tmpl_args++;
                (void)cx_eval_int(parse_cond(p), &val);
                p->in_tmpl_args--;
                filled[i].kind = 1;
                filled[i].val = val;
                filled[i].val_ty = td->params[i].nontype_ty;
            }
            p->pos = s_pos;
            p->pending_gt = s_pg;
            p->scope = def_sc;
        }
        if (i == td->param_count) {
            args = filled;
            acnt = td->param_count;
        }
    }

    for (i = 0u; i < td->inst_count; ++i) {
        const cx_tmpl_inst *inst = &td->insts[i];
        size_t k;
        int eq = (inst->arg_count == acnt);
        for (k = 0u; eq && k < acnt; ++k) {
            if (!targ_desc_equal(&inst->args[k], &args[k])) eq = 0;
        }
        if (eq && inst->func_sym != NULL) return inst->func_sym;
    }

    saved_pos = p->pos;
    saved_pg = p->pending_gt;
    saved_ns = p->cur_ns;
    p->cur_ns = td->def_ns != NULL ? td->def_ns : p->cur_ns;
    saved_sc = push_tmpl_scope(p, td, td->params, td->param_count, args, acnt, sp);

    p->pos = td->decl_start;
    p->pending_gt = 0;
    parse_decl_specs(p, &ds);
    parse_declarator(p, ds.type, 0, &decl);
    if (match_punct(p, WASMICC_CPPPUNCT_ASSIGN) || at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        init = parse_initializer(p, &decl.type);
    }
    if (ds.is_auto) {
        decl.type = deduce_auto_type(p, &ds, decl.type, init);
    }

    margs = acnt > 0u ? (wasmicc_cx_mangle_targ *)wasmicc_arena_calloc(
        p->arena, acnt, sizeof(wasmicc_cx_mangle_targ)) : NULL;
    for (i = 0u; i < acnt; ++i) {
        margs[i].kind = args[i].kind;
        margs[i].type = args[i].type;
        margs[i].val = args[i].val;
        margs[i].val_ty = args[i].val_ty;
        margs[i].tmpl_name = args[i].tmpl_name;
    }
    mname = wasmicc_cx_mangle_func_tmpl(p->arena, td->ns_parts, td->ns_count, td->name, NULL, margs, acnt);
    sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    sym->name = td->name;
    sym->mangled_name = mname;
    sym->type = decl.type != NULL ? decl.type : wasmicc_cx_type_prim(WASMICC_CX_BOOL);
    sym->kind = WASMICC_CXSYM_GLOBAL;
    sym->span = td->span;
    sym->is_inline = 1;
    sym->is_constexpr = ds.is_constexpr;
    if (sym->type != NULL && sym->type->is_const && init != NULL && cx_eval_int(init, &sym->const_int_val)) {
        sym->has_const_int = 1;
        if (ds.is_constexpr && init->kind != WASMICC_CXEXPR_INT_LIT && !wasmicc_cx_type_is_ref(sym->type)) {
            wasmicc_cx_expr *lit = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
            lit->as.int_lit.val = sym->const_int_val;
            lit->type = wasmicc_cx_type_unqual(p->arena, sym->type);
            init = lit;
        }
    }
    if (p->cur_tu != NULL && p->cur_tu_cap != NULL) {
        wasmicc_cx_decl *vd = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
        vd->kind = WASMICC_CXDECL_GLOBAL_VAR;
        vd->sym = sym;
        vd->span = sp;
        vd->init = is_static_init_const(init) ? init : NULL;
        append_tu_decl(p, p->cur_tu, vd, p->cur_tu_cap);
    }

    if (td->inst_count == td->inst_cap) {
        size_t nc = td->inst_cap == 0u ? 8u : td->inst_cap * 2u;
        cx_tmpl_inst *ni = (cx_tmpl_inst *)wasmicc_arena_alloc(p->arena, nc * sizeof(cx_tmpl_inst));
        if (td->inst_count > 0u) memcpy(ni, td->insts, td->inst_count * sizeof(cx_tmpl_inst));
        td->insts = ni; td->inst_cap = nc;
    }
    {
        cx_tmpl_inst *slot = &td->insts[td->inst_count++];
        wasmicc_cx_targ_desc *cp = acnt > 0u ? (wasmicc_cx_targ_desc *)wasmicc_arena_alloc(
            p->arena, acnt * sizeof(wasmicc_cx_targ_desc)) : NULL;
        if (acnt > 0u) memcpy(cp, args, acnt * sizeof(wasmicc_cx_targ_desc));
        memset(slot, 0, sizeof(*slot));
        slot->args = cp;
        slot->arg_count = acnt;
        slot->func_sym = sym;
    }

    p->scope = saved_sc;
    p->cur_ns = saved_ns;
    p->pos = saved_pos;
    p->pending_gt = saved_pg;
    return sym;
}

static void skip_until_semi_or_brace_top(cx_parser *p, int stop_at_lbrace, size_t *out_semi_or_brace)
{
    int pdepth = 0;
    while (!at_eof(p)) {
        if (pdepth == 0) {
            if (at_punct(p, WASMICC_CPPPUNCT_SEMI)) {
                *out_semi_or_brace = p->pos;
                advance(p);
                return;
            }
            if (stop_at_lbrace && at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                size_t bs = 0u, be = 0u;
                *out_semi_or_brace = p->pos;
                skip_braced_range(p, &bs, &be);
                return;
            }
        }
        if (at_punct(p, WASMICC_CPPPUNCT_LPAREN) || at_punct(p, WASMICC_CPPPUNCT_LBRACKET)) pdepth++;
        else if (at_punct(p, WASMICC_CPPPUNCT_RPAREN) || at_punct(p, WASMICC_CPPPUNCT_RBRACKET)) {
            if (pdepth > 0) pdepth--;
        }
        advance(p);
    }
    *out_semi_or_brace = p->pos;
}

static void parse_template_decl_ex(
    cx_parser *p, wasmicc_cx_tu *tu, size_t *tu_cap,
    wasmicc_cx_type *enclosing_rec, wasmicc_cx_access access)
{
    wasmicc_span sp = advance(p)->span; /* 'template' */
    cx_tparam *params = NULL;
    size_t pcnt = 0u;
    (void)tu; (void)tu_cap;

    parse_tmpl_param_list(p, &params, &pcnt);

    if (at_kw(p, WASMICC_CPPKW_FRIEND)) {
        size_t dummy = 0u;
        advance(p);
        skip_until_semi_or_brace_top(p, 1, &dummy);
        return;
    }

    if (at_kw(p, WASMICC_CPPKW_STRUCT) || at_kw(p, WASMICC_CPPKW_CLASS) || at_kw(p, WASMICC_CPPKW_UNION)) {
        int is_u = at_kw(p, WASMICC_CPPKW_UNION);
        int is_s = at_kw(p, WASMICC_CPPKW_STRUCT);
        const char *tag;
        size_t spec_start, bs = 0u, be = 0u;
        advance(p);
        if (peek(p)->kind != WASMICC_TOK_IDENT) {
            error_at(p, peek(p)->span, "expected template tag name", NULL);
            sync_stmt(p);
            return;
        }
        tag = advance(p)->text;
        if (at_punct(p, WASMICC_CPPPUNCT_LT)) {
            cx_template_def *primary = lookup_template(p, tag);
            size_t pat_start = p->pos;
            size_t pat_end = 0u;
            size_t after_gt = 0u;
            cx_tmpl_spec spec;
            memset(&spec, 0, sizeof(spec));
            if (skip_tmpl_angle_pos(p, pat_start, &after_gt)) {
                pat_end = after_gt;
                p->pos = after_gt;
            }
            spec.params = params;
            spec.param_count = pcnt;
            spec.pat_start = pat_start;
            spec.pat_end = pat_end;
            spec.is_explicit_full = (pcnt == 0u);
            spec.decl_start = p->pos;
            while (!at_eof(p) && !at_punct(p, WASMICC_CPPPUNCT_LBRACE) && !at_punct(p, WASMICC_CPPPUNCT_SEMI)) {
                advance(p);
            }
            if (at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                skip_braced_range(p, &bs, &be);
                spec.decl_end = be;
                expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
            } else {
                expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                spec.decl_end = p->pos;
            }
            if (primary != NULL) {
                if (primary->spec_count == primary->spec_cap) {
                    size_t nc = primary->spec_cap == 0u ? 4u : primary->spec_cap * 2u;
                    cx_tmpl_spec *ns = (cx_tmpl_spec *)wasmicc_arena_alloc(p->arena, nc * sizeof(cx_tmpl_spec));
                    if (primary->spec_count > 0u) memcpy(ns, primary->specs, primary->spec_count * sizeof(cx_tmpl_spec));
                    primary->specs = ns; primary->spec_cap = nc;
                }
                primary->specs[primary->spec_count++] = spec;
            }
            return;
        }
        spec_start = p->pos;
        while (!at_eof(p) && !at_punct(p, WASMICC_CPPPUNCT_LBRACE) && !at_punct(p, WASMICC_CPPPUNCT_SEMI)) {
            advance(p);
        }
        if (at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
            skip_braced_range(p, &bs, &be);
            expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
        } else {
            expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
        }
        {
            cx_template_def *td = (cx_template_def *)wasmicc_arena_calloc(p->arena, 1u, sizeof(cx_template_def));
            td->kind = CXTMPL_CLASS;
            td->name = tag;
            td->params = params;
            td->param_count = pcnt;
            td->is_struct = is_s;
            td->is_union = is_u;
            td->def_ns = p->cur_ns;
            td->def_scope = p->scope;
            td->enclosing_class = enclosing_rec;
            collect_ns_parts(p->cur_ns, td->ns_parts, &td->ns_count);
            td->spec_start = spec_start;
            td->spec_end = be;
            td->has_body = (be > bs);
            td->span = sp;
            insert_template(p, td);
        }
        return;
    }

    if (match_kw(p, WASMICC_CPPKW_USING)) {
        const char *aname = (peek(p)->kind == WASMICC_TOK_IDENT) ? advance(p)->text : NULL;
        size_t rhs_start, rhs_end = 0u;
        expect_punct(p, WASMICC_CPPPUNCT_ASSIGN, "expected '=' in alias template", "insert '='");
        rhs_start = p->pos;
        skip_until_semi_or_brace_top(p, 0, &rhs_end);
        if (aname != NULL) {
            cx_template_def *td = (cx_template_def *)wasmicc_arena_calloc(p->arena, 1u, sizeof(cx_template_def));
            td->kind = CXTMPL_ALIAS;
            td->name = aname;
            td->params = params;
            td->param_count = pcnt;
            td->def_ns = p->cur_ns;
            td->def_scope = p->scope;
            td->enclosing_class = enclosing_rec;
            collect_ns_parts(p->cur_ns, td->ns_parts, &td->ns_count);
            td->spec_start = rhs_start;
            td->spec_end = rhs_end;
            td->has_body = 1;
            td->span = sp;
            insert_template(p, td);
        }
        return;
    }

    /* Function template OR out-of-class member / static var template definition */
    {
        size_t sig_start = p->pos;
        size_t scan = sig_start;
        int pdepth = 0;
        const char *fn_name = NULL;
        cx_template_def *oom_cls = NULL;
        size_t oom_pat_start = 0u, oom_pat_end = 0u;
        int is_static_oom = 0;
        size_t first_eq_pos = 0u;
        size_t stop_pos = 0u;

        while (scan < p->count && p->toks[scan].kind != WASMICC_TOK_EOF) {
            const wasmicc_tok *tk = &p->toks[scan];
            if (pdepth == 0) {
                if (tk->kind == WASMICC_TOK_KEYWORD && tk->subkind == WASMICC_CPPKW_OPERATOR &&
                    fn_name == NULL && first_eq_pos == 0u) {
                    size_t sp_pos = p->pos;
                    int sp_pg = p->pending_gt;
                    p->pos = scan + 1u;
                    p->pending_gt = 0;
                    fn_name = parse_operator_name(p);
                    scan = p->pos;
                    p->pos = sp_pos;
                    p->pending_gt = sp_pg;
                    continue;
                }
                if (tk->kind == WASMICC_TOK_PUNCT && tk->subkind == WASMICC_CPPPUNCT_SEMI) {
                    is_static_oom = 1;
                    break;
                }
                if (tk->kind == WASMICC_TOK_PUNCT && tk->subkind == WASMICC_CPPPUNCT_ASSIGN) {
                    if (fn_name == NULL && first_eq_pos == 0u) first_eq_pos = scan;
                    is_static_oom = 1;
                }
                if (tk->kind == WASMICC_TOK_PUNCT && tk->subkind == WASMICC_CPPPUNCT_LBRACE) {
                    break;
                }
                if (!is_static_oom && tk->kind == WASMICC_TOK_IDENT && scan + 1u < p->count &&
                    p->toks[scan + 1u].kind == WASMICC_TOK_PUNCT &&
                    p->toks[scan + 1u].subkind == WASMICC_CPPPUNCT_LT &&
                    !(scan > sig_start && p->toks[scan - 1u].kind == WASMICC_TOK_KEYWORD &&
                      p->toks[scan - 1u].subkind == WASMICC_CPPKW_TYPENAME)) {
                    cx_template_def *cand_ctd = lookup_template(p, tk->text);
                    size_t after_gt = 0u;
                    if (cand_ctd != NULL && cand_ctd->kind == CXTMPL_CLASS &&
                        skip_tmpl_angle_pos(p, scan + 1u, &after_gt) &&
                        after_gt + 2u < p->count &&
                        p->toks[after_gt].kind == WASMICC_TOK_PUNCT &&
                        p->toks[after_gt].subkind == WASMICC_CPPPUNCT_COLONCOLON &&
                        p->toks[after_gt + 1u].kind == WASMICC_TOK_IDENT &&
                        p->toks[after_gt + 2u].kind == WASMICC_TOK_PUNCT &&
                        (p->toks[after_gt + 2u].subkind == WASMICC_CPPPUNCT_LPAREN ||
                         p->toks[after_gt + 2u].subkind == WASMICC_CPPPUNCT_ASSIGN ||
                         p->toks[after_gt + 2u].subkind == WASMICC_CPPPUNCT_SEMI ||
                         p->toks[after_gt + 2u].subkind == WASMICC_CPPPUNCT_LBRACKET)) {
                        oom_cls = cand_ctd;
                        oom_pat_start = scan + 1u;
                        oom_pat_end = after_gt;
                        fn_name = p->toks[after_gt + 1u].text;
                        scan = after_gt + 2u;
                        continue;
                    }
                }
                if (tk->kind == WASMICC_TOK_PUNCT && tk->subkind == WASMICC_CPPPUNCT_LPAREN &&
                    fn_name == NULL && first_eq_pos == 0u && scan > sig_start) {
                    if (p->toks[scan - 1u].kind == WASMICC_TOK_IDENT) {
                        fn_name = p->toks[scan - 1u].text;
                    } else if ((p->toks[scan - 1u].kind == WASMICC_TOK_PUNCT &&
                                (p->toks[scan - 1u].subkind == WASMICC_CPPPUNCT_GT ||
                                 p->toks[scan - 1u].subkind == WASMICC_CPPPUNCT_RSHIFT))) {
                        size_t back = scan - 1u;
                        int ad = 0;
                        while (back > sig_start) {
                            if (p->toks[back].kind == WASMICC_TOK_PUNCT &&
                                p->toks[back].subkind == WASMICC_CPPPUNCT_GT) ad++;
                            else if (p->toks[back].kind == WASMICC_TOK_PUNCT &&
                                     p->toks[back].subkind == WASMICC_CPPPUNCT_RSHIFT) ad += 2;
                            else if (p->toks[back].kind == WASMICC_TOK_PUNCT &&
                                     p->toks[back].subkind == WASMICC_CPPPUNCT_LT) {
                                ad--;
                                if (ad <= 0) {
                                    if (back > sig_start && p->toks[back - 1u].kind == WASMICC_TOK_IDENT) {
                                        fn_name = p->toks[back - 1u].text;
                                    }
                                    break;
                                }
                            }
                            back--;
                        }
                    }
                }
            }
            if (tk->kind == WASMICC_TOK_PUNCT && tk->subkind == WASMICC_CPPPUNCT_LPAREN) pdepth++;
            else if (tk->kind == WASMICC_TOK_PUNCT && tk->subkind == WASMICC_CPPPUNCT_RPAREN && pdepth > 0) pdepth--;
            scan++;
        }

        skip_until_semi_or_brace_top(p, !is_static_oom, &stop_pos);

        if (oom_cls != NULL) {
            cx_tmpl_oom oom;
            size_t ii;
            memset(&oom, 0, sizeof(oom));
            oom.params = params;
            oom.param_count = pcnt;
            oom.pat_start = oom_pat_start;
            oom.pat_end = oom_pat_end;
            oom.is_static_var = is_static_oom;
            oom.decl_start = sig_start;
            oom.decl_end = p->pos;
            oom.span = sp;
            if (oom_cls->oom_count == oom_cls->oom_cap) {
                size_t nc = oom_cls->oom_cap == 0u ? 4u : oom_cls->oom_cap * 2u;
                cx_tmpl_oom *no = (cx_tmpl_oom *)wasmicc_arena_alloc(p->arena, nc * sizeof(cx_tmpl_oom));
                if (oom_cls->oom_count > 0u) memcpy(no, oom_cls->ooms, oom_cls->oom_count * sizeof(cx_tmpl_oom));
                oom_cls->ooms = no; oom_cls->oom_cap = nc;
            }
            oom_cls->ooms[oom_cls->oom_count++] = oom;
            for (ii = 0u; ii < oom_cls->inst_count; ++ii) {
                cx_tmpl_spec tmp_spec;
                wasmicc_cx_targ_desc *oded = NULL;
                int osc = 0;
                memset(&tmp_spec, 0, sizeof(tmp_spec));
                tmp_spec.params = oom.params; tmp_spec.param_count = oom.param_count;
                tmp_spec.pat_start = oom.pat_start; tmp_spec.pat_end = oom.pat_end;
                if (match_tmpl_spec_pattern(p, oom_cls, &tmp_spec,
                                            oom_cls->insts[ii].args, oom_cls->insts[ii].arg_count,
                                            &oded, &osc, sp)) {
                    size_t sp_pos = p->pos;
                    int sp_pg = p->pending_gt;
                    cx_scope *oom_sc = push_tmpl_scope(p, oom_cls, oom.params, oom.param_count, oded, oom.param_count, sp);
                    p->pos = oom.decl_start;
                    p->pending_gt = 0;
                    parse_top_decl(p, p->cur_tu, p->cur_tu_cap);
                    p->scope = oom_sc;
                    p->pos = sp_pos;
                    p->pending_gt = sp_pg;
                }
            }
            return;
        }

        if (oom_cls == NULL && fn_name == NULL && first_eq_pos > sig_start &&
            p->toks[first_eq_pos - 1u].kind == WASMICC_TOK_IDENT) {
            cx_template_def *vtd = (cx_template_def *)wasmicc_arena_calloc(p->arena, 1u, sizeof(cx_template_def));
            vtd->kind = CXTMPL_VAR;
            vtd->name = p->toks[first_eq_pos - 1u].text;
            vtd->params = params;
            vtd->param_count = pcnt;
            vtd->def_ns = p->cur_ns;
            vtd->def_scope = p->scope;
            vtd->enclosing_class = enclosing_rec;
            collect_ns_parts(p->cur_ns, vtd->ns_parts, &vtd->ns_count);
            vtd->decl_start = sig_start;
            vtd->decl_end = p->pos;
            vtd->spec_start = first_eq_pos + 1u;
            vtd->spec_end = stop_pos;
            vtd->has_body = 1;
            vtd->span = sp;
            insert_template(p, vtd);
            return;
        }

        if (fn_name != NULL && pcnt == 0u) {
            cx_template_def *ftd = lookup_template(p, fn_name);
            if (ftd != NULL && ftd->kind == CXTMPL_FUNC) {
                size_t end_pos = p->pos;
                int end_pg = p->pending_gt;
                cx_decl_specs ds;
                cx_declarator decl;
                const wasmicc_cx_type *ret_ty;
                wasmicc_cx_targ_desc *sargs = NULL;
                size_t sacnt = 0u, ii;
                cx_template_def *match_td = ftd;
                const wasmicc_cx_type *u_fty;
                wasmicc_cx_sym *sym;
                wasmicc_cx_mangle_targ *margs;
                const char *mname;

                p->pos = sig_start;
                p->pending_gt = 0;
                parse_decl_specs(p, &ds);
                ret_ty = ds.type;
                while (at_punct(p, WASMICC_CPPPUNCT_STAR) || at_punct(p, WASMICC_CPPPUNCT_AMP) ||
                       at_punct(p, WASMICC_CPPPUNCT_ANDAND)) {
                    if (match_punct(p, WASMICC_CPPPUNCT_AMP)) ret_ty = wasmicc_cx_type_lref(p->arena, ret_ty);
                    else if (match_punct(p, WASMICC_CPPPUNCT_ANDAND)) ret_ty = wasmicc_cx_type_rref(p->arena, ret_ty);
                    else { advance(p); ret_ty = wasmicc_cx_type_ptr(p->arena, ret_ty); }
                }
                if (peek(p)->kind == WASMICC_TOK_IDENT) advance(p);
                if (at_punct(p, WASMICC_CPPPUNCT_LT)) {
                    (void)parse_tmpl_arg_list(p, ftd, &sargs, &sacnt, sp);
                }
                parse_declarator(p, ret_ty, 1, &decl);
                u_fty = decl.type;
                if (sacnt > 0u) {
                    cx_template_def *c;
                    for (c = ftd; c != NULL; c = c->next_overload) {
                        if (c->param_count == sacnt) { match_td = c; break; }
                    }
                }
                margs = sacnt > 0u ? (wasmicc_cx_mangle_targ *)wasmicc_arena_calloc(
                    p->arena, sacnt, sizeof(wasmicc_cx_mangle_targ)) : NULL;
                for (ii = 0u; ii < sacnt; ++ii) {
                    margs[ii].kind = sargs[ii].kind;
                    margs[ii].type = sargs[ii].type;
                    margs[ii].val = sargs[ii].val;
                    margs[ii].val_ty = sargs[ii].val_ty;
                    margs[ii].tmpl_name = sargs[ii].tmpl_name;
                }
                mname = wasmicc_cx_mangle_func_tmpl(
                    p->arena, match_td->ns_parts, match_td->ns_count,
                    match_td->name, u_fty, margs, sacnt);
                sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
                sym->name = match_td->name;
                sym->mangled_name = mname;
                sym->type = u_fty;
                sym->kind = WASMICC_CXSYM_FUNC;
                sym->span = sp;
                sym->is_inline = 1;
                sym->is_static = ds.is_static;
                sym->default_args = decl.default_args;
                sym->default_arg_count = decl.param_count;
                if (match_td->inst_count == match_td->inst_cap) {
                    size_t nc = match_td->inst_cap == 0u ? 8u : match_td->inst_cap * 2u;
                    cx_tmpl_inst *ni = (cx_tmpl_inst *)wasmicc_arena_alloc(p->arena, nc * sizeof(cx_tmpl_inst));
                    if (match_td->inst_count > 0u) memcpy(ni, match_td->insts, match_td->inst_count * sizeof(cx_tmpl_inst));
                    match_td->insts = ni; match_td->inst_cap = nc;
                }
                {
                    cx_tmpl_inst *slot = &match_td->insts[match_td->inst_count++];
                    memset(slot, 0, sizeof(*slot));
                    slot->args = sargs;
                    slot->arg_count = sacnt;
                    slot->func_sym = sym;
                }
                if (at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                    wasmicc_cx_decl *d = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
                    const wasmicc_cx_type *s_ret = p->cur_ret_type;
                    const char *s_fn = p->cur_func_name;
                    size_t k;
                    d->kind = WASMICC_CXDECL_FUNC;
                    d->sym = sym;
                    d->span = sp;
                    d->param_count = u_fty != NULL ? u_fty->param_count : 0u;
                    if (d->param_count > 0u) {
                        d->params = (wasmicc_cx_sym **)wasmicc_arena_alloc(p->arena, d->param_count * sizeof(wasmicc_cx_sym *));
                    }
                    p->cur_func_name = match_td->name;
                    push_scope_kind(p, CXSCOPE_FUNC);
                    for (k = 0u; k < d->param_count; ++k) {
                        const char *pn = (decl.param_names != NULL && decl.param_names[k] != NULL)
                            ? decl.param_names[k] : fmt_temp_name(p, "_arg", p->temp_counter++);
                        d->params[k] = insert_sym(p, pn, u_fty->params[k], WASMICC_CXSYM_PARAM, sp);
                    }
                    p->cur_ret_type = u_fty != NULL ? u_fty->ret : wasmicc_cx_type_prim(WASMICC_CX_VOID);
                    d->body = parse_block(p);
                    pop_scope(p);
                    p->cur_ret_type = s_ret;
                    p->cur_func_name = s_fn;
                    if (p->cur_tu != NULL && p->cur_tu_cap != NULL) append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
                }
                p->pos = end_pos;
                p->pending_gt = end_pg;
                return;
            }
        }

        if (fn_name != NULL) {
            cx_template_def *td = (cx_template_def *)wasmicc_arena_calloc(p->arena, 1u, sizeof(cx_template_def));
            td->kind = CXTMPL_FUNC;
            td->name = fn_name;
            td->params = params;
            td->param_count = pcnt;
            td->def_ns = p->cur_ns;
            td->def_scope = p->scope;
            td->enclosing_class = enclosing_rec;
            collect_ns_parts(p->cur_ns, td->ns_parts, &td->ns_count);
            td->decl_start = sig_start;
            td->decl_end = p->pos;
            td->has_body = (stop_pos > sig_start && stop_pos < p->count &&
                            p->toks[stop_pos].kind == WASMICC_TOK_PUNCT &&
                            p->toks[stop_pos].subkind == WASMICC_CPPPUNCT_LBRACE);
            td->span = sp;
            insert_template(p, td);
            if (enclosing_rec != NULL && enclosing_rec->cls != NULL) {
                wasmicc_cx_member *cm = add_class_member(p, enclosing_rec->cls);
                if (cm != NULL) {
                    cm->kind = WASMICC_CXMEM_TEMPLATE;
                    cm->access = access;
                    cm->name = fn_name;
                    cm->tmpl_def = td;
                }
            }
        }
    }
}

static void parse_template_decl(cx_parser *p, wasmicc_cx_tu *tu, size_t *tu_cap)
{
    parse_template_decl_ex(p, tu, tu_cap, NULL, WASMICC_CXACC_PUBLIC);
}

static void parse_template_in_class(cx_parser *p, wasmicc_cx_type *rec, wasmicc_cx_access access)
{
    parse_template_decl_ex(p, p->cur_tu, p->cur_tu_cap, rec, access);
}

static void parse_decl_specs(cx_parser *p, cx_decl_specs *ds)
{
    int is_const = 0, is_vol = 0;
    int saw_void = 0, saw_bool = 0, saw_char = 0, saw_short = 0, saw_int = 0;
    int long_cnt = 0, saw_signed = 0, saw_unsigned = 0, saw_float = 0, saw_double = 0;
    const wasmicc_cx_type *base = NULL;

    memset(ds, 0, sizeof(*ds));
    for (;;) {
        skip_attributes(p);
        if (at_kw(p, WASMICC_CPPKW_STATIC)) { ds->is_static = 1; advance(p); }
        else if (at_kw(p, WASMICC_CPPKW_EXTERN)) { ds->is_extern = 1; advance(p); }
        else if (at_kw(p, WASMICC_CPPKW_INLINE)) { ds->is_inline = 1; advance(p); }
        else if (at_kw(p, WASMICC_CPPKW_TYPEDEF)) { ds->is_typedef = 1; advance(p); }
        else if (at_kw(p, WASMICC_CPPKW_CONSTEXPR)) { ds->is_constexpr = 1; is_const = 1; advance(p); }
        else if (at_kw(p, WASMICC_CPPKW_EXPLICIT)) { ds->is_explicit = 1; advance(p); }
        else if (at_kw(p, WASMICC_CPPKW_VIRTUAL)) { ds->is_virtual = 1; advance(p); }
        else if (at_kw(p, WASMICC_CPPKW_MUTABLE)) { advance(p); }
        else if (at_kw(p, WASMICC_CPPKW_AUTO)) {
            if (p->auto_param_types != NULL && p->auto_param_cursor < p->auto_param_count) {
                base = p->auto_param_types[p->auto_param_cursor++];
            } else {
                ds->is_auto = 1;
            }
            advance(p);
        }
        else if (at_kw(p, WASMICC_CPPKW_CONST)) { is_const = 1; advance(p); }
        else if (at_kw(p, WASMICC_CPPKW_VOLATILE)) { is_vol = 1; advance(p); }
        else if (at_kw(p, WASMICC_CPPKW_VOID)) { saw_void = 1; advance(p); }
        else if (at_kw(p, WASMICC_CPPKW_BOOL)) { saw_bool = 1; advance(p); }
        else if (at_kw(p, WASMICC_CPPKW_CHAR)) { saw_char = 1; advance(p); }
        else if (at_kw(p, WASMICC_CPPKW_WCHAR_T)) { saw_int = 1; advance(p); }
        else if (at_kw(p, WASMICC_CPPKW_CHAR16_T)) { saw_short = 1; saw_unsigned = 1; advance(p); }
        else if (at_kw(p, WASMICC_CPPKW_CHAR32_T)) { saw_int = 1; saw_unsigned = 1; advance(p); }
        else if (at_kw(p, WASMICC_CPPKW_SHORT)) { saw_short = 1; advance(p); }
        else if (at_kw(p, WASMICC_CPPKW_INT)) { saw_int = 1; advance(p); }
        else if (at_kw(p, WASMICC_CPPKW_LONG)) { long_cnt++; advance(p); }
        else if (at_kw(p, WASMICC_CPPKW_SIGNED)) { saw_signed = 1; advance(p); }
        else if (at_kw(p, WASMICC_CPPKW_UNSIGNED)) { saw_unsigned = 1; advance(p); }
        else if (at_kw(p, WASMICC_CPPKW_FLOAT)) { saw_float = 1; advance(p); }
        else if (at_kw(p, WASMICC_CPPKW_DOUBLE)) { saw_double = 1; advance(p); }
        else if (at_kw(p, WASMICC_CPPKW_ALIGNAS) || tok_is_ident_str(peek(p), "_Alignas")) {
            advance(p);
            expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '(' after alignas", "insert '('");
            if (is_type_start(p)) {
                const wasmicc_cx_type *at = parse_typename(p);
                if (at != NULL && at->c_type != NULL) ds->explicit_align = at->c_type->align;
            } else {
                int64_t av = 0;
                wasmicc_cx_expr *ae = parse_cond(p);
                if (cx_eval_int(ae, &av) && av > 0) ds->explicit_align = (uint32_t)av;
            }
            expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
        } else if (match_kw(p, WASMICC_CPPKW_STRUCT) || match_kw(p, WASMICC_CPPKW_CLASS)) {
            int is_cls = (peek_n(p, -1)->subkind == WASMICC_CPPKW_CLASS);
            base = parse_record_spec(p, 0, is_cls);
        } else if (match_kw(p, WASMICC_CPPKW_UNION)) {
            base = parse_record_spec(p, 1, 0);
        } else if (match_kw(p, WASMICC_CPPKW_ENUM)) {
            base = parse_enum_spec(p);
        } else if (match_kw(p, WASMICC_CPPKW_TYPENAME)) {
            continue;
        } else if (match_kw(p, WASMICC_CPPKW_DECLTYPE)) {
            expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '(' after 'decltype'", "insert '('");
            if (match_kw(p, WASMICC_CPPKW_AUTO)) {
                ds->is_auto = 1;
                ds->is_decltype_auto = 1;
            } else {
                int is_paren = at_punct(p, WASMICC_CPPPUNCT_LPAREN);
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
                               is_lvalue_expr(de)) {
                        base = wasmicc_cx_type_lref(p->arena, de->type);
                    } else {
                        base = de->type;
                    }
                } else {
                    base = wasmicc_cx_type_prim(WASMICC_CX_INT);
                }
            }
            expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')' closing 'decltype'", "insert ')'");
        } else if (tok_is_ident_str(peek(p), "__builtin_va_list")) {
            advance(p);
            base = wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID));
        } else if (tok_is_ident_str(peek(p), "__underlying_type")) {
            const wasmicc_cx_type *et;
            advance(p);
            expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
            et = parse_typename(p);
            expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            if (et != NULL && et->unqual_self != NULL) et = et->unqual_self;
            base = (et != NULL && et->kind == WASMICC_CX_ENUM && et->enum_underlying != NULL)
                ? et->enum_underlying : wasmicc_cx_type_prim(WASMICC_CX_INT);
        } else if (base == NULL && !saw_void && !saw_bool && !saw_char && !saw_short &&
                   !saw_int && long_cnt == 0 && !saw_signed && !saw_unsigned &&
                   !saw_float && !saw_double &&
                   (peek(p)->kind == WASMICC_TOK_IDENT ||
                    (peek(p)->kind == WASMICC_TOK_PUNCT && peek(p)->subkind == WASMICC_CPPPUNCT_COLONCOLON))) {
            wasmicc_cx_sym *qsym = NULL;
            const wasmicc_cx_type *qet = NULL;
            int64_t qev = 0;
            int qiev = 0;
            size_t qend = 0u;
            int qgt = 0;
            if (resolve_qualified_mut(p, p->pos, &qend, &qgt, &qsym, &qet, &qev, &qiev) &&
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
                    cx_namespace *nx = qcur == NULL ? lookup_ns_unqual(p, p->toks[qpos].text)
                                                    : find_child_ns(qcur, p->toks[qpos].text, 1, 0);
                    if (nx == NULL) { qcur = NULL; break; }
                    qcur = nx; qpos += 2u;
                }
                if (qcur != NULL && qpos < p->count && p->toks[qpos].kind == WASMICC_TOK_IDENT &&
                    !(qpos + 1u < p->count && p->toks[qpos + 1u].kind == WASMICC_TOK_PUNCT &&
                      p->toks[qpos + 1u].subkind == WASMICC_CPPPUNCT_LT)) {
                    cx_template_def *qtd = lookup_template_in_scope_rec(qcur->scope, p->toks[qpos].text, 0);
                    if (qtd != NULL && qtd->kind == CXTMPL_CLASS) {
                        ctad = qtd;
                        p->pos = qpos + 1u;
                    }
                }
                if (ctad != NULL) {
                    ds->ctad_td = ctad;
                    base = wasmicc_cx_type_prim(WASMICC_CX_INT);
                } else if (peek(p)->kind == WASMICC_TOK_IDENT) {
                    cx_template_def *td = lookup_template(p, peek(p)->text);
                    wasmicc_cx_sym *lsym = lookup_sym(p, peek(p)->text);
                    if (td != NULL && (td->kind == CXTMPL_CLASS || td->kind == CXTMPL_ALIAS) &&
                        peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                        peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LT) {
                        wasmicc_span tsp = advance(p)->span;
                        base = parse_and_instantiate_tmpl_type(p, td, tsp);
                    } else if (lsym != NULL && lsym->kind == WASMICC_CXSYM_TYPEDEF) {
                        base = lsym->type;
                        advance(p);
                    } else if (td != NULL && td->kind == CXTMPL_CLASS &&
                               !(peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                                 peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LT)) {
                        advance(p);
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

static double bits_to_double(uint64_t u)
{
    double d = 0.0;
    memcpy(&d, &u, sizeof(d));
    return d;
}

static const char *parse_operator_name(cx_parser *p)
{
    const wasmicc_tok *op = advance(p);
    if (op->kind == WASMICC_TOK_PUNCT) {
        switch ((wasmicc_cpp_punct_id)op->subkind) {
        case WASMICC_CPPPUNCT_LBRACKET:
            expect_punct(p, WASMICC_CPPPUNCT_RBRACKET, "expected ']'", "insert ']'");
            return "operator[]";
        case WASMICC_CPPPUNCT_LPAREN:
            expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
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
            if (match_punct(p, WASMICC_CPPPUNCT_LBRACKET)) {
                expect_punct(p, WASMICC_CPPPUNCT_RBRACKET, "expected ']'", "insert ']'");
                return "operator new[]";
            }
            return "operator new";
        }
        if (op->subkind == WASMICC_CPPKW_DELETE) {
            if (match_punct(p, WASMICC_CPPPUNCT_LBRACKET)) {
                expect_punct(p, WASMICC_CPPPUNCT_RBRACKET, "expected ']'", "insert ']'");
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

    while (at_punct(p, WASMICC_CPPPUNCT_STAR) || at_punct(p, WASMICC_CPPPUNCT_AMP) ||
           at_punct(p, WASMICC_CPPPUNCT_ANDAND) ||
           (peek(p)->kind == WASMICC_TOK_IDENT &&
            peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
            peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_COLONCOLON &&
            peek_n(p, 2u)->kind == WASMICC_TOK_PUNCT &&
            peek_n(p, 2u)->subkind == WASMICC_CPPPUNCT_STAR)) {
        if (match_punct(p, WASMICC_CPPPUNCT_AMP)) {
            if (pcnt < 16u) {
                memset(&ptrs[pcnt], 0, sizeof(ptrs[pcnt]));
                ptrs[pcnt].kind = WRAP_LREF;
                pcnt++;
            }
        } else if (match_punct(p, WASMICC_CPPPUNCT_ANDAND)) {
            if (pcnt < 16u) {
                memset(&ptrs[pcnt], 0, sizeof(ptrs[pcnt]));
                ptrs[pcnt].kind = WRAP_RREF;
                pcnt++;
            }
        } else if (peek(p)->kind == WASMICC_TOK_IDENT) {
            const char *cname = advance(p)->text;
            const wasmicc_cx_type *cty = lookup_tag(p, cname);
            int pc = 0, pv = 0;
            if (cty == NULL) {
                wasmicc_cx_sym *cs = lookup_sym(p, cname);
                if (cs != NULL && cs->kind == WASMICC_CXSYM_TYPEDEF) cty = cs->type;
            }
            if (cty != NULL && cty->unqual_self != NULL) cty = cty->unqual_self;
            advance(p); /* '::' */
            advance(p); /* '*' */
            while (at_kw(p, WASMICC_CPPKW_CONST) || at_kw(p, WASMICC_CPPKW_VOLATILE)) {
                if (match_kw(p, WASMICC_CPPKW_CONST)) pc = 1;
                if (match_kw(p, WASMICC_CPPKW_VOLATILE)) pv = 1;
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
            advance(p); /* '*' */
            while (at_kw(p, WASMICC_CPPKW_CONST) || at_kw(p, WASMICC_CPPKW_VOLATILE)) {
                if (match_kw(p, WASMICC_CPPKW_CONST)) pc = 1;
                if (match_kw(p, WASMICC_CPPKW_VOLATILE)) pv = 1;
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

    if (at_punct(p, WASMICC_CPPPUNCT_LPAREN) &&
        (!allow_abstract ||
         (peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
          (peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_STAR ||
           peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_AMP ||
           peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_ANDAND ||
           peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LBRACKET ||
           peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LPAREN)) ||
         (peek_n(p, 1u)->kind == WASMICC_TOK_IDENT &&
          peek_n(p, 2u)->kind == WASMICC_TOK_PUNCT &&
          peek_n(p, 2u)->subkind == WASMICC_CPPPUNCT_COLONCOLON))) {
        advance(p);
        parse_decl_inner_v2(p, allow_abstract, wraps, wcnt, out_name, out_span);
        expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
    } else if (match_kw(p, WASMICC_CPPKW_OPERATOR)) {
        *out_span = peek_n(p, -1)->span;
        *out_name = parse_operator_name(p);
    } else {
        if (match_punct(p, WASMICC_CPPPUNCT_ELLIPSIS)) {}
        if (peek(p)->kind == WASMICC_TOK_IDENT) {
            const wasmicc_tok *t = advance(p);
            *out_name = t->text;
            *out_span = t->span;
        }
    }

    for (;;) {
        if (match_punct(p, WASMICC_CPPPUNCT_LBRACKET)) {
            int64_t len = 0;
            int len_tp = -1;
            int saved_ita = p->in_tmpl_args;
            p->in_tmpl_args = 0;
            if (!at_punct(p, WASMICC_CPPPUNCT_RBRACKET)) {
                wasmicc_cx_expr *le = parse_cond(p);
                if (le->kind == WASMICC_CXEXPR_IDENT && le->as.ident.sym != NULL &&
                    le->as.ident.sym->is_tparam_nontype) {
                    len_tp = le->as.ident.sym->tparam_idx;
                } else if (!cx_eval_int(le, &len) || len < 0) {
                    error_always(p, le->span, "array bound is not a non-negative integer constant", NULL);
                    len = 1;
                }
            }
            p->in_tmpl_args = saved_ita;
            expect_punct(p, WASMICC_CPPPUNCT_RBRACKET, "expected ']'", "insert ']'");
            if (*wcnt < 32u) {
                wraps[*wcnt].kind = WRAP_ARRAY;
                wraps[*wcnt].array_len = (uint32_t)len;
                wraps[*wcnt].array_len_tparam_idx = len_tp;
                (*wcnt)++;
            }
        } else if (at_punct(p, WASMICC_CPPPUNCT_LPAREN) &&
                   (pcnt > 0u || *wcnt > 0u || *out_name == NULL ||
                    (peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                     (peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_RPAREN ||
                      peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_ELLIPSIS)) ||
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

            advance(p); /* '(' */

            if (at_kw(p, WASMICC_CPPKW_VOID) && peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_RPAREN) {
                advance(p);
            } else {
                while (!at_eof(p) && !at_punct(p, WASMICC_CPPPUNCT_RPAREN)) {
                    cx_decl_specs pds;
                    cx_declarator pdecl;
                    const wasmicc_cx_type *pty;
                    wasmicc_cx_expr *darg = NULL;
                    size_t p_start = p->pos;
                    int scan_ell = 0, scan_pd = 0, scan_ad = 0;
                    size_t scan_p = p_start, scan_ell_pos = 0u, scan_end = p_start;
                    size_t pk_len = 0u;
                    if (match_punct(p, WASMICC_CPPPUNCT_ELLIPSIS)) {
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
                        find_pack_len_in_range(p, p_start, scan_end, &pk_len)) {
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
                            parse_decl_specs(p, &pds);
                            e_pty = parse_declarator(p, pds.type, 1, &pdecl);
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
                            pnames[param_cnt] = fmt_temp_name(p, "_pk", p->temp_counter++);
                            pspans[param_cnt] = pdecl.span;
                            pdargs[param_cnt] = NULL;
                            param_cnt++;
                        }
                        p->pos = scan_end;
                        if (!match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
                        continue;
                    }

                    parse_decl_specs(p, &pds);
                    pty = parse_declarator(p, pds.type, 1, &pdecl);
                    if (pty != NULL && pty->kind == WASMICC_CX_ARRAY) {
                        pty = wasmicc_cx_type_ptr(p->arena, pty->elem);
                    } else if (pty != NULL && pty->kind == WASMICC_CX_FUNC) {
                        pty = wasmicc_cx_type_ptr(p->arena, pty);
                    }
                    if (scan_ell && pk_idx < 0) {
                        pk_idx = (int)param_cnt;
                        pk_name = pdecl.name;
                    }
                    if (match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
                        darg = parse_assign(p);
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
                    if (!match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
                }
            }
            expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            if (match_kw(p, WASMICC_CPPKW_NOEXCEPT)) {
                if (at_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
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
                    fn_c = match_kw(p, WASMICC_CPPKW_CONST);
                    if (match_punct(p, WASMICC_CPPPUNCT_ANDAND)) {}
                    else match_punct(p, WASMICC_CPPPUNCT_AMP);
                }
                /* Trailing return type: [const] [&|&&] [noexcept] -> Type */
                {
                    size_t lp = p->pos;
                    int lpg = p->pending_gt;
                    int maybe_tr = 0;
                    if (at_punct(p, WASMICC_CPPPUNCT_ARROW)) {
                        maybe_tr = 1;
                    } else if (!has_mp && (at_kw(p, WASMICC_CPPKW_CONST) || at_punct(p, WASMICC_CPPPUNCT_AMP) ||
                                           at_punct(p, WASMICC_CPPPUNCT_ANDAND))) {
                        while (match_kw(p, WASMICC_CPPKW_CONST) || match_punct(p, WASMICC_CPPPUNCT_AMP) ||
                               match_punct(p, WASMICC_CPPPUNCT_ANDAND) || match_kw(p, WASMICC_CPPKW_NOEXCEPT)) {}
                        if (at_punct(p, WASMICC_CPPPUNCT_ARROW)) maybe_tr = 1;
                        p->pos = lp;
                        p->pending_gt = lpg;
                    }
                    if (maybe_tr) {
                        if (!has_mp) {
                            while (match_kw(p, WASMICC_CPPKW_CONST) || match_punct(p, WASMICC_CPPPUNCT_AMP) ||
                                   match_punct(p, WASMICC_CPPPUNCT_ANDAND)) {
                                if (peek_n(p, -1)->kind == WASMICC_TOK_KEYWORD &&
                                    peek_n(p, -1)->subkind == WASMICC_CPPKW_CONST) fn_c = 1;
                            }
                            if (match_kw(p, WASMICC_CPPKW_NOEXCEPT)) {
                                if (at_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
                                    skip_balanced_any_parens(p, WASMICC_CPPPUNCT_LPAREN, WASMICC_CPPPUNCT_RPAREN);
                                }
                            }
                        }
                        if (match_punct(p, WASMICC_CPPPUNCT_ARROW)) {
                            size_t pi;
                            push_scope(p);
                            for (pi = 0u; pi < param_cnt; ++pi) {
                                if (pnames != NULL && pnames[pi] != NULL) {
                                    insert_sym(p, pnames[pi], ptys[pi], WASMICC_CXSYM_PARAM, pspans[pi]);
                                }
                            }
                            tret = parse_typename(p);
                            pop_scope(p);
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

static const wasmicc_cx_type *parse_declarator(
    cx_parser *p, const wasmicc_cx_type *base, int allow_abstract, cx_declarator *out)
{
    cx_decl_wrap wraps[32];
    size_t wcnt = 0u, i;
    const char *name = NULL;
    wasmicc_span sp = peek(p)->span;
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

static const wasmicc_cx_type *parse_typename(cx_parser *p)
{
    cx_decl_specs ds;
    cx_declarator decl;
    parse_decl_specs(p, &ds);
    return parse_declarator(p, ds.type, 1, &decl);
}

/* ---------- Expression Parsing ---------- */

static uint32_t compute_base_offset(const wasmicc_cx_type *derived, const wasmicc_cx_type *base);
static wasmicc_cx_expr *coerce_for_target(
    cx_parser *p, const wasmicc_cx_type *dst_ty, wasmicc_cx_expr *e, wasmicc_span sp);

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
        return make_cast(p, target_ptr_ty, ptr, sp);
    }
    tmp = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    tmp->name = fmt_temp_name(p, "_ap", p->temp_counter++);
    tmp->mangled_name = tmp->name;
    tmp->type = ptr->type;
    tmp->kind = WASMICC_CXSYM_LOCAL;
    vd = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
    vd->as.var_decl.sym = tmp;
    vd->as.var_decl.init = ptr;
    tid = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    tid->as.ident.sym = tmp;
    tid->type = ptr->type;
    zero = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
    zero->type = ptr->type;
    cond = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
    cond->as.binary.op = WASMICC_CBIN_NE;
    cond->as.binary.lhs = tid;
    cond->as.binary.rhs = zero;
    cond->type = wasmicc_cx_type_prim(WASMICC_CX_BOOL);
    adj = adjust_ptr_offset(p, tid, target_ptr_ty, delta, sp);
    null_v = make_cast(p, target_ptr_ty, alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp), sp);
    tern = alloc_expr(p, WASMICC_CXEXPR_TERNARY, sp);
    tern->as.ternary.cond = cond;
    tern->as.ternary.then_expr = adj;
    tern->as.ternary.else_expr = null_v;
    tern->type = target_ptr_ty;
    bstmts = (wasmicc_cx_stmt **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_stmt *));
    bstmts[0] = vd;
    se = alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
    se->as.stmt_expr.stmts = bstmts;
    se->as.stmt_expr.count = 1u;
    se->as.stmt_expr.value = tern;
    se->type = target_ptr_ty;
    return se;
}

static wasmicc_cx_expr *encode_memptr_func(
    cx_parser *p, wasmicc_cx_sym *msym, const wasmicc_cx_type *memptr_ty, wasmicc_span sp)
{
    if (msym == NULL) {
        wasmicc_cx_expr *z = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        z->type = memptr_ty;
        return z;
    }
    if (msym->is_virtual && msym->vslot >= 0) {
        wasmicc_cx_expr *v = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        v->as.int_lit.val = (int64_t)(((uint64_t)(uint32_t)msym->vslot << 1u) | 1ULL);
        v->type = memptr_ty;
        return v;
    }
    {
        const wasmicc_cx_type *ul = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
        wasmicc_cx_expr *fn = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        wasmicc_cx_expr *fn_ul, *one, *sh, *c;
        fn->as.ident.sym = msym;
        fn->type = msym->type;
        fn_ul = alloc_expr(p, WASMICC_CXEXPR_CAST, sp);
        fn_ul->as.cast.target_type = ul;
        fn_ul->as.cast.expr = fn;
        fn_ul->type = ul;
        one = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        one->as.int_lit.val = 1;
        one->type = ul;
        sh = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
        sh->as.binary.op = WASMICC_CBIN_SHL;
        sh->as.binary.lhs = fn_ul;
        sh->as.binary.rhs = one;
        sh->type = ul;
        c = alloc_expr(p, WASMICC_CXEXPR_CAST, sp);
        c->as.cast.target_type = memptr_ty;
        c->as.cast.expr = sh;
        c->type = memptr_ty;
        return c;
    }
}

static wasmicc_cx_expr *coerce_overload_for_target(
    cx_parser *p, wasmicc_cx_expr *e, const wasmicc_cx_type *target_ty)
{
    const wasmicc_cx_type *fty = target_ty;
    size_t i, k;
    wasmicc_cx_sym *pick = NULL;
    if (e == NULL || e->kind != WASMICC_CXEXPR_OVERLOAD_SET || e->as.overload_set.count == 0u) return e;
    if (e->as.overload_set.is_addr_of_member) {
        const wasmicc_cx_type *mp_ty = target_ty;
        const wasmicc_cx_type *pt = (target_ty != NULL && target_ty->kind == WASMICC_CX_MEMPTR)
            ? target_ty->pointee : NULL;
        int want_const = (pt != NULL) ? pt->is_const : 0;
        if (pt != NULL && pt->unqual_self != NULL) pt = pt->unqual_self;
        if (pt != NULL && pt->kind == WASMICC_CX_FUNC) {
            for (i = 0u; i < e->as.overload_set.count; ++i) {
                wasmicc_cx_sym *s = e->as.overload_set.syms[i];
                size_t off = s->is_member_func ? 1u : 0u;
                if (s->type != NULL && s->type->kind == WASMICC_CX_FUNC &&
                    s->type->param_count == pt->param_count + off &&
                    s->is_const_method == want_const) {
                    int eq = 1;
                    for (k = 0u; k < pt->param_count; ++k) {
                        if (!wasmicc_cx_type_equal_unqual(s->type->params[k + off], pt->params[k])) {
                            eq = 0; break;
                        }
                    }
                    if (eq) { pick = s; break; }
                }
            }
        }
        if (pick == NULL) pick = e->as.overload_set.syms[0];
        if (mp_ty == NULL || mp_ty->kind != WASMICC_CX_MEMPTR) {
            mp_ty = (e->type != NULL && e->type->kind == WASMICC_CX_MEMPTR)
                ? e->type : wasmicc_cx_type_memptr(p->arena, e->as.overload_set.owner_class, pick->type);
        }
        return encode_memptr_func(p, pick, mp_ty, e->span);
    }
    if (fty != NULL && fty->kind == WASMICC_CX_PTR) fty = fty->pointee;
    if (fty != NULL && fty->kind == WASMICC_CX_FUNC) {
        for (i = 0u; i < e->as.overload_set.count; ++i) {
            wasmicc_cx_sym *s = e->as.overload_set.syms[i];
            if (s->type != NULL && s->type->kind == WASMICC_CX_FUNC &&
                s->type->param_count == fty->param_count) {
                int eq = 1;
                for (k = 0u; k < fty->param_count; ++k) {
                    if (!wasmicc_cx_type_equal_unqual(s->type->params[k], fty->params[k])) { eq = 0; break; }
                }
                if (eq) { pick = s; break; }
            }
        }
    }
    if (pick == NULL) pick = e->as.overload_set.syms[0];
    {
        wasmicc_cx_expr *id = alloc_expr(p, WASMICC_CXEXPR_IDENT, e->span);
        id->as.ident.sym = pick;
        id->type = pick->type;
        return id;
    }
}

static wasmicc_cx_expr *cx_decay(cx_parser *p, wasmicc_cx_expr *e)
{
    if (e == NULL || e->kind == WASMICC_CXEXPR_INIT_LIST) return e;
    if (e->kind == WASMICC_CXEXPR_OVERLOAD_SET) {
        if (e->as.overload_set.count == 1u) {
            e = coerce_overload_for_target(p, e, e->as.overload_set.is_addr_of_member ? e->type : NULL);
        } else {
            return e;
        }
    }
    if (e->type == NULL) return e;
    if (e->type->kind == WASMICC_CX_ARRAY || e->type->kind == WASMICC_CX_FUNC) {
        wasmicc_cx_expr *c = alloc_expr(p, WASMICC_CXEXPR_CAST, e->span);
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

static void append_agg_init_flat(
    cx_parser *p, const wasmicc_cx_type *ty, wasmicc_cx_expr **args, size_t acnt, size_t *arg_i,
    uint32_t base_off, wasmicc_cx_init_item **items, size_t *icnt, size_t *icap)
{
    size_t k;
    if (ty == NULL || *arg_i >= acnt) return;
    if (ty->kind == WASMICC_CX_ARRAY) {
        uint32_t esz = (ty->elem != NULL && ty->elem->c_type != NULL && ty->elem->c_type->size > 0u)
            ? ty->elem->c_type->size : 1u;
        for (k = 0u; k < (size_t)ty->array_len && *arg_i < acnt; ++k) {
            append_agg_init_flat(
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
                append_agg_init_flat(p, ft, args, acnt, arg_i, base_off + fld->offset, items, icnt, icap);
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

static wasmicc_cx_sym *find_conv_op_sym(
    const wasmicc_cx_type *src_cls, const wasmicc_cx_type *dst, int allow_explicit);
static wasmicc_cx_expr *apply_conv_op(
    cx_parser *p, wasmicc_cx_sym *conv_sym, wasmicc_cx_expr *obj, wasmicc_span sp);

static wasmicc_cx_expr *make_cast(cx_parser *p, const wasmicc_cx_type *ty, wasmicc_cx_expr *e, wasmicc_span sp)
{
    wasmicc_cx_expr *c;
    if (e != NULL && e->kind == WASMICC_CXEXPR_OVERLOAD_SET) {
        e = cx_decay(p, coerce_overload_for_target(p, e, ty));
    }
    if (e != NULL && e->type != NULL &&
        (e->type->kind == WASMICC_CX_STRUCT || e->type->kind == WASMICC_CX_UNION) &&
        ty != NULL && ty->kind != WASMICC_CX_STRUCT && ty->kind != WASMICC_CX_UNION) {
        wasmicc_cx_sym *cs = find_conv_op_sym(e->type, ty, 1);
        if (cs != NULL) {
            e = apply_conv_op(p, cs, e, sp);
            if (wasmicc_cx_type_equal_unqual(e->type, ty)) return e;
        }
    }
    if (e != NULL && e->type != NULL && ty != NULL) {
        if (ty->kind == WASMICC_CX_PTR && e->type->kind == WASMICC_CX_PTR &&
            cx_type_is_record(ty->pointee) && cx_type_is_record(e->type->pointee)) {
            if (cx_is_derived(e->type->pointee, ty->pointee)) {
                uint32_t off = compute_base_offset(e->type->pointee, ty->pointee);
                if (off != 0u) return adjust_ptr_null_safe(p, e, ty, (int32_t)off, sp);
            } else if (cx_is_derived(ty->pointee, e->type->pointee)) {
                uint32_t off = compute_base_offset(ty->pointee, e->type->pointee);
                if (off != 0u) return adjust_ptr_null_safe(p, e, ty, -(int32_t)off, sp);
            }
        }
        if (cx_type_is_record(ty) && cx_type_is_record(e->type) &&
            !wasmicc_cx_type_equal_unqual(e->type, ty) &&
            cx_is_derived(e->type, ty)) {
            return step_to_owner_expr(p, e, 0, e->type, ty, sp);
        }
        if (ty->kind == WASMICC_CX_MEMPTR && e->type->kind == WASMICC_CX_MEMPTR &&
            ty->owner_class != NULL && e->type->owner_class != NULL &&
            !wasmicc_cx_type_equal_unqual(ty->owner_class, e->type->owner_class) &&
            cx_is_derived(ty->owner_class, e->type->owner_class) &&
            (ty->pointee == NULL || ty->pointee->kind != WASMICC_CX_FUNC)) {
            uint32_t off = compute_base_offset(ty->owner_class, e->type->owner_class);
            if (off != 0u) {
                const wasmicc_cx_type *ul = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
                wasmicc_cx_sym *tmp = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
                wasmicc_cx_stmt *vd = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
                wasmicc_cx_expr *tid, *z, *cond, *dv, *add, *res, *se;
                wasmicc_cx_stmt **bstmts = (wasmicc_cx_stmt **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_stmt *));
                tmp->name = fmt_temp_name(p, "_mp", p->temp_counter++);
                tmp->mangled_name = tmp->name; tmp->type = ul; tmp->kind = WASMICC_CXSYM_LOCAL;
                vd->as.var_decl.sym = tmp;
                c = alloc_expr(p, WASMICC_CXEXPR_CAST, sp);
                c->as.cast.target_type = ul; c->as.cast.expr = e; c->type = ul;
                vd->as.var_decl.init = c;
                tid = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                tid->as.ident.sym = tmp; tid->type = ul;
                z = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp); z->type = ul;
                cond = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
                cond->as.binary.op = WASMICC_CBIN_NE; cond->as.binary.lhs = tid; cond->as.binary.rhs = z;
                cond->type = wasmicc_cx_type_prim(WASMICC_CX_BOOL);
                dv = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp); dv->as.int_lit.val = (int64_t)off; dv->type = ul;
                add = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
                add->as.binary.op = WASMICC_CBIN_ADD; add->as.binary.lhs = tid; add->as.binary.rhs = dv; add->type = ul;
                res = alloc_expr(p, WASMICC_CXEXPR_TERNARY, sp);
                res->as.ternary.cond = cond;
                res->as.ternary.then_expr = make_cast(p, ty, add, sp);
                res->as.ternary.else_expr = make_cast(p, ty, z, sp);
                res->type = ty;
                bstmts[0] = vd;
                se = alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
                se->as.stmt_expr.stmts = bstmts; se->as.stmt_expr.count = 1u; se->as.stmt_expr.value = res;
                se->type = ty;
                return se;
            }
        }
    }
    c = alloc_expr(p, WASMICC_CXEXPR_CAST, sp);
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
                error_always(p, sp, "cannot implicitly convert 'void *' to typed pointer in C++",
                             "add an explicit cast");
            }
        }
    }
}

static int is_lvalue_expr(const wasmicc_cx_expr *e)
{
    if (e == NULL || e->is_xvalue) return 0;
    switch (e->kind) {
    case WASMICC_CXEXPR_IDENT:
        return e->as.ident.sym != NULL &&
               e->as.ident.sym->kind != WASMICC_CXSYM_ENUM_CONST &&
               e->as.ident.sym->kind != WASMICC_CXSYM_TYPEDEF &&
               (e->type == NULL || e->type->kind != WASMICC_CX_FUNC);
    case WASMICC_CXEXPR_INDEX:
        return 1;
    case WASMICC_CXEXPR_MEMBER:
        return e->as.member.is_arrow || is_lvalue_expr(e->as.member.base);
    case WASMICC_CXEXPR_UNARY:
        return e->as.unary.op == WASMICC_CUNOP_DEREF ||
               e->as.unary.op == WASMICC_CUNOP_PRE_INC ||
               e->as.unary.op == WASMICC_CUNOP_PRE_DEC;
    case WASMICC_CXEXPR_BINARY:
        return e->as.binary.op == WASMICC_CBIN_ASSIGN ||
               (e->as.binary.op >= WASMICC_CBIN_ADD_ASSIGN && e->as.binary.op <= WASMICC_CBIN_SHR_ASSIGN);
    default:
        return 0;
    }
}

static wasmicc_cx_expr *bind_ref_arg(
    cx_parser *p, const wasmicc_cx_type *ref_ty, wasmicc_cx_expr *rhs, wasmicc_span sp)
{
    const wasmicc_cx_type *pt;
    if (ref_ty == NULL || !wasmicc_cx_type_is_ref(ref_ty) || rhs == NULL) return rhs;
    pt = ref_ty->pointee != NULL ? ref_ty->pointee : wasmicc_cx_type_prim(WASMICC_CX_INT);
    if (ref_ty->kind == WASMICC_CX_RREF) {
        if (rhs->is_xvalue && rhs->kind == WASMICC_CXEXPR_UNARY && rhs->as.unary.op == WASMICC_CUNOP_DEREF) {
            wasmicc_cx_expr *addr = rhs->as.unary.operand;
            const wasmicc_cx_type *rt = rhs->type;
            if (rt != NULL && cx_type_is_record(rt) && cx_type_is_record(pt) &&
                !wasmicc_cx_type_equal_unqual(rt, pt) && cx_is_derived(rt, pt)) {
                uint32_t off = compute_base_offset(rt, pt);
                return adjust_ptr_offset(p, addr, wasmicc_cx_type_ptr(p->arena, pt), (int32_t)off, sp);
            }
            return make_cast(p, wasmicc_cx_type_ptr(p->arena, pt), addr, sp);
        }
        if (is_lvalue_expr(rhs)) {
            error_always(p, sp, "cannot bind rvalue reference to lvalue", NULL);
        }
    } else if (is_lvalue_expr(rhs)) {
        wasmicc_cx_expr *addr = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
        const wasmicc_cx_type *rt = rhs->type;
        addr->as.unary.op = WASMICC_CUNOP_ADDR;
        addr->as.unary.operand = rhs;
        addr->type = wasmicc_cx_type_ptr(p->arena, rt != NULL ? rt : pt);
        if (rt != NULL && cx_type_is_record(rt) && cx_type_is_record(pt) &&
            !wasmicc_cx_type_equal_unqual(rt, pt) && cx_is_derived(rt, pt)) {
            uint32_t off = compute_base_offset(rt, pt);
            return adjust_ptr_offset(p, addr, wasmicc_cx_type_ptr(p->arena, pt), (int32_t)off, sp);
        }
        addr->type = wasmicc_cx_type_ptr(p->arena, pt);
        return addr;
    }
    if (ref_ty->kind == WASMICC_CX_LREF && !pt->is_const) {
        error_always(p, sp, "cannot bind non-const lvalue reference to temporary", NULL);
    }
    if (rhs->kind == WASMICC_CXEXPR_STMT_EXPR && rhs->as.stmt_expr.value != NULL &&
        is_lvalue_expr(rhs->as.stmt_expr.value) && (ref_ty->kind == WASMICC_CX_RREF || pt->is_const)) {
        wasmicc_cx_expr *val_e = rhs->as.stmt_expr.value;
        const wasmicc_cx_type *rt = val_e->type;
        wasmicc_cx_expr *addr = make_addr_of(p, val_e, sp);
        wasmicc_cx_expr *se = alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
        if (rt != NULL && cx_type_is_record(rt) && cx_type_is_record(pt) &&
            !wasmicc_cx_type_equal_unqual(rt, pt) && cx_is_derived(rt, pt)) {
            uint32_t off = compute_base_offset(rt, pt);
            addr = adjust_ptr_offset(p, addr, wasmicc_cx_type_ptr(p->arena, pt), (int32_t)off, sp);
        } else {
            addr = make_cast(p, wasmicc_cx_type_ptr(p->arena, pt), addr, sp);
        }
        se->as.stmt_expr.stmts = rhs->as.stmt_expr.stmts;
        se->as.stmt_expr.count = rhs->as.stmt_expr.count;
        se->as.stmt_expr.value = addr;
        se->type = wasmicc_cx_type_ptr(p->arena, pt);
        return se;
    }
    {
        wasmicc_cx_expr *mt = alloc_expr(p, WASMICC_CXEXPR_MAT_TEMP, sp);
        wasmicc_cx_expr *val = cx_decay(p, rhs);
        if (val->type != NULL && pt->c_type != NULL && val->type->c_type != pt->c_type &&
            wasmicc_cx_type_is_scalar(pt) && wasmicc_cx_type_is_scalar(val->type)) {
            val = make_cast(p, wasmicc_cx_type_unqual(p->arena, pt), val, sp);
        } else if (val->type != NULL && cx_type_is_record(val->type) && cx_type_is_record(pt) &&
                   !wasmicc_cx_type_equal_unqual(val->type, pt) && cx_is_derived(val->type, pt)) {
            val = step_to_owner_expr(p, val, 0, val->type, pt, sp);
        }
        mt->as.mat_temp.expr = val;
        mt->as.mat_temp.val_type = wasmicc_cx_type_unqual(p->arena, pt);
        mt->type = wasmicc_cx_type_ptr(p->arena, pt);
        return mt;
    }
}

static const wasmicc_cx_type *deduce_auto_type(
    cx_parser *p, const cx_decl_specs *ds, const wasmicc_cx_type *decl_ty, const wasmicc_cx_expr *init)
{
    const wasmicc_cx_type *it = (init != NULL && init->type != NULL)
        ? init->type : wasmicc_cx_type_prim(WASMICC_CX_INT);
    if (ds->is_decltype_auto) {
        if (init != NULL && init->is_xvalue) return wasmicc_cx_type_rref(p->arena, wasmicc_cx_type_strip_ref(it));
        if (init != NULL && is_lvalue_expr(init)) return wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_strip_ref(it));
        return wasmicc_cx_type_decay(p->arena, it);
    }
    if (decl_ty != NULL && decl_ty->kind == WASMICC_CX_RREF) {
        const wasmicc_cx_type *pt = wasmicc_cx_type_strip_ref(it);
        if (ds->auto_const || ds->auto_vol) {
            pt = wasmicc_cx_type_qual(p->arena, pt, ds->auto_const, ds->auto_vol);
        }
        return is_lvalue_expr(init) ? wasmicc_cx_type_lref(p->arena, pt) : wasmicc_cx_type_rref(p->arena, pt);
    }
    if (decl_ty != NULL && decl_ty->kind == WASMICC_CX_LREF) {
        const wasmicc_cx_type *pt = wasmicc_cx_type_strip_ref(it);
        if (ds->auto_const || ds->auto_vol) {
            pt = wasmicc_cx_type_qual(p->arena, pt, ds->auto_const, ds->auto_vol);
        }
        return wasmicc_cx_type_lref(p->arena, pt);
    }
    it = wasmicc_cx_type_decay(p->arena, it);
    if (decl_ty != NULL && decl_ty->kind == WASMICC_CX_PTR && it->kind == WASMICC_CX_PTR) {
        const wasmicc_cx_type *pt = it->pointee;
        const wasmicc_cx_type *nt;
        if (ds->auto_const || ds->auto_vol) {
            pt = wasmicc_cx_type_qual(p->arena, pt, ds->auto_const, ds->auto_vol);
        }
        nt = wasmicc_cx_type_ptr(p->arena, pt);
        if (decl_ty->is_const || decl_ty->is_volatile) {
            nt = wasmicc_cx_type_qual(p->arena, nt, decl_ty->is_const, decl_ty->is_volatile);
        }
        return nt;
    }
    it = wasmicc_cx_type_unqual(p->arena, it);
    if (ds->auto_const || ds->auto_vol) {
        it = wasmicc_cx_type_qual(p->arena, it, ds->auto_const, ds->auto_vol);
    }
    return it;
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
    wasmicc_cpp_punct_id close_p = match_punct(p, WASMICC_CPPPUNCT_LBRACE)
        ? WASMICC_CPPPUNCT_RBRACE : (expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('"), WASMICC_CPPPUNCT_RPAREN);
    if (ty != NULL && (ty->kind == WASMICC_CX_STRUCT || ty->kind == WASMICC_CX_UNION)) {
        wasmicc_cx_expr **args = NULL;
        size_t acnt = 0u, acap = 0u;
        wasmicc_cx_sym *tmp;
        wasmicc_cx_stmt **stmts = NULL;
        size_t cnt = 0u, cap = 0u;
        wasmicc_cx_stmt *vd = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
        wasmicc_cx_expr *rid, *se;
        if (ty->cls != NULL && ty->cls->is_abstract) {
            error_always(p, sp, "cannot instantiate abstract class", NULL);
        }
        while (!at_eof(p) && !at_punct(p, close_p)) {
            wasmicc_cx_expr *a = parse_assign(p);
            if (acnt == acap) {
                size_t nc = acap == 0u ? 4u : acap * 2u;
                wasmicc_cx_expr **na = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_expr *));
                if (acnt > 0u) memcpy(na, args, acnt * sizeof(wasmicc_cx_expr *));
                args = na; acap = nc;
            }
            args[acnt++] = a;
            if (!match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
        }
        expect_punct(p, close_p, "expected closing delimiter", NULL);
        tmp = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        tmp->name = fmt_temp_name(p, "_ctmp", p->temp_counter++);
        tmp->mangled_name = tmp->name;
        tmp->type = ty;
        tmp->kind = WASMICC_CXSYM_LOCAL;
        if (wasmicc_cx_type_has_dtor(ty)) {
            wasmicc_cx_sym *asym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
            wasmicc_cx_stmt *sa = alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
            wasmicc_cx_expr *ae = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            wasmicc_cx_expr *aid = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
            wasmicc_cx_expr *one = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
            asym->name = fmt_temp_name(p, "_tact", p->temp_counter++);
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
            append_stmt(p, &stmts, &cnt, &cap, sa);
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
            append_stmt(p, &stmts, &cnt, &cap, vd);
        }
        if (ty->cls != NULL && (ty->cls->has_user_ctor || ty->cls->def_ctor_sym != NULL)) {
            wasmicc_cx_expr *tid = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
            wasmicc_cx_stmt *inits;
            tid->as.ident.sym = tmp;
            tid->type = ty;
            inits = emit_object_init_stmts(p, make_addr_of(p, tid, sp), ty, args, acnt, sp);
            if (inits != NULL) append_stmt(p, &stmts, &cnt, &cap, inits);
        } else if (acnt == 1u && args[0]->type != NULL && wasmicc_cx_type_equal_unqual(args[0]->type, ty)) {
            vd->as.var_decl.init = args[0];
        } else {
            wasmicc_cx_expr *il = alloc_expr(p, WASMICC_CXEXPR_INIT_LIST, sp);
            wasmicc_cx_init_item *items = NULL;
            size_t icnt_l = 0u, icap_l = 0u, ai = 0u;
            if (acnt > 0u && ty->c_type != NULL) {
                append_agg_init_flat(p, ty, args, acnt, &ai, 0u, &items, &icnt_l, &icap_l);
                il->as.init_list.item_count = icnt_l;
            }
            il->as.init_list.items = items;
            il->type = ty;
            if (!wasmicc_cx_type_has_dtor(ty)) {
                vd->as.var_decl.init = il;
            } else {
                wasmicc_cx_stmt *asn_s = alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
                wasmicc_cx_expr *asn = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
                wasmicc_cx_expr *tid = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                tid->as.ident.sym = tmp;
                tid->type = ty;
                asn->as.binary.op = WASMICC_CBIN_ASSIGN;
                asn->as.binary.lhs = tid;
                asn->as.binary.rhs = il;
                asn->type = ty;
                asn_s->as.expr_stmt.expr = asn;
                append_stmt(p, &stmts, &cnt, &cap, asn_s);
            }
        }
        rid = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        rid->as.ident.sym = tmp;
        rid->type = ty;
        se = alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
        se->as.stmt_expr.stmts = stmts;
        se->as.stmt_expr.count = cnt;
        se->as.stmt_expr.value = rid;
        se->type = ty;
        return se;
    }
    {
        wasmicc_cx_expr *arg;
        if (match_punct(p, close_p)) {
            arg = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
            arg->as.int_lit.val = 0;
            arg->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
        } else {
            arg = parse_expr(p);
            expect_punct(p, close_p, "expected ')'", "insert ')'");
        }
        return make_cast(p, ty, cx_decay(p, arg), sp);
    }
}

/* ---------- Stage 5 Overload Resolution, ADL & Operator Dispatch ---------- */

static void add_cand_sym(wasmicc_cx_sym ***cands, size_t *cnt, size_t *cap, wasmicc_arena *arena, wasmicc_cx_sym *sym)
{
    size_t i;
    if (sym == NULL) return;
    for (i = 0u; i < *cnt; ++i) {
        if ((*cands)[i] == sym) return;
    }
    if (*cnt == *cap) {
        size_t nc = *cap == 0u ? 8u : *cap * 2u;
        wasmicc_cx_sym **na = (wasmicc_cx_sym **)wasmicc_arena_alloc(arena, nc * sizeof(wasmicc_cx_sym *));
        if (*cnt > 0u) memcpy(na, *cands, *cnt * sizeof(wasmicc_cx_sym *));
        *cands = na; *cap = nc;
    }
    (*cands)[(*cnt)++] = sym;
}

static void collect_scope_cands_rec(
    const cx_scope *s, const char *name, wasmicc_cx_sym ***cands, size_t *cnt, size_t *cap,
    wasmicc_arena *arena, int depth)
{
    size_t i;
    if (s == NULL || name == NULL || depth > 16) return;
    for (i = s->sym_count; i > 0u; --i) {
        wasmicc_cx_sym *sym = s->syms[i - 1u];
        if (sym->kind == WASMICC_CXSYM_FUNC && sym->name != NULL && strcmp(sym->name, name) == 0) {
            add_cand_sym(cands, cnt, cap, arena, sym);
        }
    }
    for (i = 0u; i < s->using_ns_count; ++i) {
        if (s->using_ns[i] != NULL && s->using_ns[i]->scope != NULL) {
            collect_scope_cands_rec(s->using_ns[i]->scope, name, cands, cnt, cap, arena, depth + 1);
        }
    }
}

static void collect_lexical_cands(
    const cx_parser *p, const char *name, wasmicc_cx_sym ***cands, size_t *cnt, size_t *cap)
{
    const cx_scope *s;
    for (s = p->scope; s != NULL; s = s->parent) {
        size_t before = *cnt;
        wasmicc_cx_sym *non_fn = lookup_sym_in(s, name);
        if (non_fn != NULL && non_fn->kind != WASMICC_CXSYM_FUNC) break;
        collect_scope_cands_rec(s, name, cands, cnt, cap, p->arena, 0);
        if (*cnt > before) break;
    }
}

static cx_namespace *find_ns_by_parts(const cx_parser *p, const char *const *parts, size_t cnt)
{
    cx_namespace *cur = p->global_ns;
    size_t i;
    for (i = 0u; i < cnt && cur != NULL; ++i) {
        cur = find_child_ns(cur, parts[i], 0, 0);
    }
    return cur;
}

static void collect_adl_cands_for_type(
    const cx_parser *p, const wasmicc_cx_type *ty, const char *name,
    wasmicc_cx_sym ***cands, size_t *cnt, size_t *cap)
{
    cx_namespace *ns = NULL;
    while (ty != NULL && (ty->kind == WASMICC_CX_PTR || ty->kind == WASMICC_CX_LREF ||
                          ty->kind == WASMICC_CX_RREF || ty->kind == WASMICC_CX_ARRAY)) {
        ty = (ty->kind == WASMICC_CX_ARRAY) ? ty->elem : ty->pointee;
    }
    if (ty == NULL) return;
    if (ty->unqual_self != NULL) ty = ty->unqual_self;
    if (ty->ns_count > 0u && ty->ns_parts != NULL) {
        ns = find_ns_by_parts(p, ty->ns_parts, ty->ns_count);
    }
    if (ns != NULL && ns->scope != NULL) {
        collect_scope_cands_rec(ns->scope, name, cands, cnt, cap, p->arena, 0);
    }
}

static wasmicc_cx_sym *find_conv_op_sym(
    const wasmicc_cx_type *src_cls, const wasmicc_cx_type *dst, int allow_explicit)
{
    size_t i;
    if (src_cls == NULL) return NULL;
    if (src_cls->unqual_self != NULL) src_cls = src_cls->unqual_self;
    if (src_cls->cls == NULL) return NULL;
    for (i = 0u; i < src_cls->cls->member_count; ++i) {
        const wasmicc_cx_member *m = &src_cls->cls->members[i];
        if (m->kind == WASMICC_CXMEM_METHOD && m->is_conversion && m->sym != NULL && m->type != NULL &&
            m->type->ret != NULL) {
            if (m->is_explicit && !allow_explicit) continue;
            if (wasmicc_cx_type_equal_unqual(m->type->ret, dst)) return m->sym;
            if (wasmicc_cx_type_is_arith(m->type->ret) && wasmicc_cx_type_is_arith(dst)) return m->sym;
        }
    }
    return NULL;
}

static void eval_std_ics(
    cx_parser *p, const wasmicc_cx_type *st, int st_lval, int st_const,
    int st_is_null, const wasmicc_cx_type *dst, cx_ics *out)
{
    const wasmicc_cx_type *dt = wasmicc_cx_type_strip_ref(dst);
    out->rank = ICS_BAD;
    out->sub = 0;
    out->user_fn = NULL;
    out->user_is_ctor = 0;
    if (st == NULL || dt == NULL) return;

    if (dst->kind == WASMICC_CX_RREF) {
        if (st_lval) return;
        if (dst->pointee != NULL && st_const && !dst->pointee->is_const) return;
        if (wasmicc_cx_type_equal_unqual(st, dt)) {
            out->rank = ICS_EXACT;
            out->sub = (dst->pointee != NULL && dst->pointee->is_const && !st_const) ? 1 : 0;
            return;
        }
        if (cx_type_is_record(st) && cx_type_is_record(dt) && cx_is_derived(st, dt)) {
            out->rank = ICS_CONV;
            out->sub = 0;
            return;
        }
        return;
    }

    if (dst->kind == WASMICC_CX_LREF) {
        if (dst->pointee != NULL && !dst->pointee->is_const) {
            if (!st_lval || st_const) return;
            if (wasmicc_cx_type_equal_unqual(st, dt)) {
                out->rank = ICS_EXACT;
                out->sub = 0;
                return;
            }
            if (cx_type_is_record(st) && cx_type_is_record(dt) &&
                cx_is_derived(st, dt)) {
                out->rank = ICS_CONV;
                out->sub = 0;
                return;
            }
            return;
        }
        /* const T & */
        if (wasmicc_cx_type_equal_unqual(st, dt)) {
            out->rank = ICS_EXACT;
            out->sub = st_lval ? (st_const ? 1 : 0) : 2;
            return;
        }
        if (cx_type_is_record(st) && cx_type_is_record(dt) &&
            cx_is_derived(st, dt)) {
            out->rank = ICS_CONV;
            out->sub = st_lval ? 0 : 1;
            return;
        }
    }

    st = wasmicc_cx_type_decay(p->arena, st);
    if (wasmicc_cx_type_equal_unqual(st, dt)) {
        out->rank = ICS_EXACT;
        if (st->kind == WASMICC_CX_PTR && dt->kind == WASMICC_CX_PTR &&
            st->pointee != NULL && dt->pointee != NULL) {
            if (st->pointee->is_const && !dt->pointee->is_const) { out->rank = ICS_BAD; return; }
            out->sub = (!st->pointee->is_const && dt->pointee->is_const) ? 1 : 0;
        }
        return;
    }

    if (cx_type_is_record(st) && cx_type_is_record(dt) &&
        cx_is_derived(st, dt)) {
        out->rank = ICS_CONV;
        out->sub = 0;
        return;
    }

    /* Qualification conversion T* -> const T*, Derived* -> Base*, T* -> void* */
    if (st->kind == WASMICC_CX_PTR && dt->kind == WASMICC_CX_PTR) {
        if (st_is_null) {
            out->rank = ICS_CONV; out->sub = 1; return;
        }
        if (st->pointee != NULL && dt->pointee != NULL) {
            if (st->pointee->is_const && !dt->pointee->is_const) return;
            if (wasmicc_cx_type_equal_unqual(st->pointee, dt->pointee)) {
                out->rank = ICS_EXACT;
                out->sub = (!st->pointee->is_const && dt->pointee->is_const) ? 1 : 0;
                return;
            }
            if (cx_type_is_record(st->pointee) && cx_type_is_record(dt->pointee) &&
                cx_is_derived(st->pointee, dt->pointee)) {
                out->rank = ICS_CONV; out->sub = 0; return;
            }
            if (dt->pointee->kind == WASMICC_CX_VOID) {
                out->rank = ICS_CONV; out->sub = 2; return;
            }
        }
        return;
    }
    if (dt->kind == WASMICC_CX_PTR && dt->pointee != NULL && dt->pointee->kind == WASMICC_CX_FUNC &&
        st->kind == WASMICC_CX_STRUCT && st->cls != NULL && st->cls->is_captureless_lambda) {
        out->rank = ICS_CONV; out->sub = 0; return;
    }
    if (dt->kind == WASMICC_CX_PTR && st_is_null) {
        out->rank = ICS_CONV; out->sub = 1; return;
    }
    if (dt->kind == WASMICC_CX_MEMPTR) {
        if (st_is_null) {
            out->rank = ICS_CONV; out->sub = 1; return;
        }
        if (st->kind == WASMICC_CX_MEMPTR &&
            wasmicc_cx_type_equal_unqual(st->pointee, dt->pointee)) {
            if (wasmicc_cx_type_equal_unqual(st->owner_class, dt->owner_class)) {
                out->rank = ICS_EXACT; out->sub = 0; return;
            }
            if (st->owner_class != NULL && dt->owner_class != NULL &&
                cx_is_derived(dt->owner_class, st->owner_class)) {
                out->rank = ICS_CONV; out->sub = 0; return;
            }
        }
    }

    /* Integral promotions & float->double promotion */
    if ((st->kind == WASMICC_CX_BOOL || st->kind == WASMICC_CX_CHAR ||
         st->kind == WASMICC_CX_SCHAR || st->kind == WASMICC_CX_UCHAR ||
         st->kind == WASMICC_CX_SHORT || st->kind == WASMICC_CX_USHORT ||
         (st->kind == WASMICC_CX_ENUM && !st->is_scoped_enum)) &&
        dt->kind == WASMICC_CX_INT) {
        out->rank = ICS_PROMO; out->sub = 0; return;
    }
    if (st->kind == WASMICC_CX_FLOAT && dt->kind == WASMICC_CX_DOUBLE) {
        out->rank = ICS_PROMO; out->sub = 0; return;
    }

    /* Standard arithmetic & pointer->bool conversions */
    if (wasmicc_cx_type_is_arith(st) && wasmicc_cx_type_is_arith(dt)) {
        out->rank = ICS_CONV;
        out->sub = (dt->kind == WASMICC_CX_BOOL) ? 1 : 0;
        return;
    }
    if (st->kind == WASMICC_CX_PTR && dt->kind == WASMICC_CX_BOOL) {
        out->rank = ICS_CONV; out->sub = 2; return;
    }
}

static int cx_is_convertible_ty(cx_parser *p, const wasmicc_cx_type *from, const wasmicc_cx_type *to)
{
    const wasmicc_cx_type *uf, *ut;
    cx_ics ics;
    if (from == NULL || to == NULL) return 0;
    uf = wasmicc_cx_type_strip_ref(from);
    ut = wasmicc_cx_type_strip_ref(to);
    if (uf->kind == WASMICC_CX_VOID && ut->kind == WASMICC_CX_VOID) return 1;
    if (uf->kind == WASMICC_CX_VOID || ut->kind == WASMICC_CX_VOID) return 0;
    if (to->kind == WASMICC_CX_LREF) {
        int is_lv = (from->kind == WASMICC_CX_LREF);
        eval_std_ics(p, uf, is_lv, uf->is_const, 0, to, &ics);
        return ics.rank != ICS_BAD;
    }
    if (to->kind == WASMICC_CX_RREF) {
        int is_lv = (from->kind == WASMICC_CX_LREF);
        eval_std_ics(p, uf, is_lv, uf->is_const, 0, to, &ics);
        return ics.rank != ICS_BAD;
    }
    eval_std_ics(p, wasmicc_cx_type_decay(p->arena, uf), 0, 0, 0, to, &ics);
    return ics.rank != ICS_BAD;
}

static wasmicc_cx_type *deduce_ctad_class(
    cx_parser *p, cx_template_def *td, wasmicc_cx_expr **cargs, size_t cacnt, wasmicc_span sp)
{
    size_t saved_pos = p->pos;
    int saved_pg = p->pending_gt;
    cx_scope *saved_sc = push_tmpl_placeholder_scope(p, td, td->params, td->param_count, NULL, 0u, sp);
    wasmicc_cx_targ_desc *ded = td->param_count > 0u ? (wasmicc_cx_targ_desc *)wasmicc_arena_calloc(
        p->arena, td->param_count, sizeof(wasmicc_cx_targ_desc)) : NULL;
    int *has = td->param_count > 0u ? (int *)wasmicc_arena_calloc(p->arena, td->param_count, sizeof(int)) : NULL;
    int *is_exp = td->param_count > 0u ? (int *)wasmicc_arena_calloc(p->arena, td->param_count, sizeof(int)) : NULL;
    size_t scan = td->spec_start;
    int bd = 0, deduced_ok = 0;
    size_t k;

    for (k = 0u; k < td->param_count; ++k) ded[k].tparam_idx = -1;
    p->pos = td->spec_start;
    p->pending_gt = 0;

    while (scan < td->spec_end && scan < p->count) {
        const wasmicc_tok *tk = &p->toks[scan];
        if (tk->kind == WASMICC_TOK_PUNCT && tk->subkind == WASMICC_CPPPUNCT_LBRACE) bd++;
        else if (tk->kind == WASMICC_TOK_PUNCT && tk->subkind == WASMICC_CPPPUNCT_RBRACE && bd > 0) bd--;
        else if (bd == 1 && tk->kind == WASMICC_TOK_IDENT && td->name != NULL &&
                 strcmp(tk->text, td->name) == 0 && scan + 1u < td->spec_end &&
                 p->toks[scan + 1u].kind == WASMICC_TOK_PUNCT &&
                 p->toks[scan + 1u].subkind == WASMICC_CPPPUNCT_LPAREN) {
            cx_declarator cdecl;
            p->pos = scan;
            parse_declarator(p, wasmicc_cx_type_prim(WASMICC_CX_VOID), 0, &cdecl);
            if (cdecl.type != NULL && cdecl.type->kind == WASMICC_CX_FUNC) {
                const wasmicc_cx_type *et = NULL;
                size_t req = cdecl.type->param_count;
                if (cdecl.default_args != NULL) {
                    req = 0u;
                    for (k = 0u; k < cdecl.type->param_count && k < cdecl.param_count; ++k) {
                        if (cdecl.default_args[k] == NULL) req = k + 1u;
                    }
                }
                if (cdecl.type->param_count == 1u && cx_is_init_list_type(cdecl.type->params[0], &et) &&
                    et != NULL && cacnt > 0u) {
                    int all_ok = 1;
                    memset(has, 0, td->param_count * sizeof(int));
                    for (k = 0u; k < cacnt && all_ok; ++k) {
                        if (!unify_cx_type(p, et, cargs[k]->type, 0, ded, has, is_exp, td->params, td->param_count, NULL)) {
                            all_ok = 0;
                        }
                    }
                    if (all_ok) { deduced_ok = 1; break; }
                } else if (cacnt >= req && cacnt <= cdecl.type->param_count) {
                    int all_ok = 1;
                    memset(has, 0, td->param_count * sizeof(int));
                    for (k = 0u; k < cacnt && all_ok; ++k) {
                        const wasmicc_cx_type *pt = cdecl.type->params[k];
                        const wasmicc_cx_type *at = cargs[k]->type;
                        if (!wasmicc_cx_type_is_ref(pt) && at != NULL) at = wasmicc_cx_type_decay(p->arena, at);
                        if (cx_type_has_tparam(pt)) {
                            if (!unify_cx_type(p, pt, at, is_lvalue_expr(cargs[k]),
                                               ded, has, is_exp, td->params, td->param_count, NULL)) {
                                all_ok = 0;
                            }
                        }
                    }
                    if (all_ok) { deduced_ok = 1; break; }
                }
            }
        }
        scan++;
    }
    p->scope = saved_sc;
    p->pos = saved_pos;
    p->pending_gt = saved_pg;
    if (!deduced_ok) return NULL;
    for (k = 0u; k < td->param_count; ++k) {
        if (!has[k]) return NULL;
    }
    return instantiate_class_template(p, td, ded, td->param_count, sp);
}

static void eval_expr_ics(cx_parser *p, const wasmicc_cx_expr *arg, const wasmicc_cx_type *dst, cx_ics *out)
{
    const wasmicc_cx_type *dt = wasmicc_cx_type_strip_ref(dst);
    out->rank = ICS_BAD;
    out->sub = 0;
    out->user_fn = NULL;
    out->user_is_ctor = 0;
    if (arg == NULL || dst == NULL) return;

    if (arg->kind == WASMICC_CXEXPR_BRACED_INIT) {
        const wasmicc_cx_type *il_elem = NULL;
        if (cx_is_init_list_type(dt, &il_elem)) {
            out->rank = ICS_EXACT; out->sub = 0; return;
        }
        if (dt != NULL && (dt->kind == WASMICC_CX_STRUCT || dt->kind == WASMICC_CX_UNION)) {
            out->rank = ICS_EXACT; out->sub = 0; return;
        }
        if (arg->as.braced_init.elem_count == 1u) {
            eval_expr_ics(p, arg->as.braced_init.elems[0], dst, out);
            return;
        }
        if (arg->as.braced_init.elem_count == 0u && wasmicc_cx_type_is_scalar(dt)) {
            out->rank = ICS_EXACT; out->sub = 0; return;
        }
        return;
    }

    eval_std_ics(
        p, arg->type, is_lvalue_expr(arg), arg->type != NULL ? arg->type->is_const : 0,
        arg->is_null_const, dst, out);
    if (out->rank != ICS_BAD) return;

    /* User-defined conversion operator on arg->type */
    if (arg->type != NULL && (arg->type->kind == WASMICC_CX_STRUCT || arg->type->kind == WASMICC_CX_UNION)) {
        wasmicc_cx_sym *cs = find_conv_op_sym(arg->type, dt, 0);
        if (cs != NULL) {
            out->rank = ICS_USER;
            out->sub = (cs->type != NULL && cs->type->ret != NULL &&
                        wasmicc_cx_type_equal_unqual(cs->type->ret, dt)) ? 0 : 1;
            out->user_fn = cs;
            out->user_is_ctor = 0;
            return;
        }
    }

    if (dt != NULL && dt->unqual_self != NULL) dt = dt->unqual_self;
    /* Non-explicit single-arg converting constructor on dst */
    if (dt != NULL && (dt->kind == WASMICC_CX_STRUCT || dt->kind == WASMICC_CX_UNION) &&
        dt->cls != NULL) {
        size_t i;
        for (i = 0u; i < dt->cls->member_count; ++i) {
            const wasmicc_cx_member *m = &dt->cls->members[i];
            if (m->kind == WASMICC_CXMEM_CTOR && !m->is_explicit && !m->is_deleted &&
                m->type != NULL && m->type->param_count == 1u && m->sym != NULL) {
                cx_ics inner;
                eval_std_ics(
                    p, arg->type, is_lvalue_expr(arg), arg->type != NULL ? arg->type->is_const : 0,
                    arg->is_null_const, m->type->params[0], &inner);
                if (inner.rank != ICS_BAD) {
                    out->rank = ICS_USER;
                    out->sub = (int)inner.rank;
                    out->user_fn = m->sym;
                    out->user_is_ctor = 1;
                    return;
                }
            }
        }
    }
}

static wasmicc_cx_expr *materialize_braced_arg(
    cx_parser *p, const wasmicc_cx_expr *b, const wasmicc_cx_type *target_ty)
{
    const wasmicc_cx_type *dt = wasmicc_cx_type_unqual(p->arena, wasmicc_cx_type_strip_ref(target_ty));
    const wasmicc_cx_type *il_elem = NULL;
    wasmicc_span sp = b->span;
    if (cx_is_init_list_type(dt, &il_elem)) {
        return build_initializer_list_expr(p, dt, il_elem, b->as.braced_init.elems, b->as.braced_init.elem_count, sp);
    }
    if (dt != NULL && (dt->kind == WASMICC_CX_STRUCT || dt->kind == WASMICC_CX_UNION)) {
        wasmicc_cx_sym *tmp = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        wasmicc_cx_stmt **stmts = NULL;
        size_t cnt = 0u, cap = 0u;
        wasmicc_cx_stmt *vd = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
        wasmicc_cx_expr *rid, *se;
        tmp->name = fmt_temp_name(p, "_btmp", p->temp_counter++);
        tmp->mangled_name = tmp->name; tmp->type = dt; tmp->kind = WASMICC_CXSYM_LOCAL;
        if (dt->cls != NULL && dt->cls->has_user_ctor) {
            wasmicc_cx_expr *tid = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
            vd->as.var_decl.sym = tmp;
            append_stmt(p, &stmts, &cnt, &cap, vd);
            tid->as.ident.sym = tmp; tid->type = dt;
            append_stmt(p, &stmts, &cnt, &cap, emit_object_init_stmts(
                p, make_addr_of(p, tid, sp), dt, b->as.braced_init.elems, b->as.braced_init.elem_count, sp));
        } else {
            wasmicc_cx_expr *il = alloc_expr(p, WASMICC_CXEXPR_INIT_LIST, sp);
            wasmicc_cx_init_item *items = NULL;
            size_t icnt_l = 0u, icap_l = 0u, ai = 0u;
            if (b->as.braced_init.elem_count > 0u && dt->c_type != NULL) {
                append_agg_init_flat(p, dt, b->as.braced_init.elems, b->as.braced_init.elem_count,
                                     &ai, 0u, &items, &icnt_l, &icap_l);
            }
            il->as.init_list.items = items;
            il->as.init_list.item_count = icnt_l;
            il->type = dt;
            vd->as.var_decl.sym = tmp;
            vd->as.var_decl.init = il;
            append_stmt(p, &stmts, &cnt, &cap, vd);
        }
        rid = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        rid->as.ident.sym = tmp; rid->type = dt;
        se = alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
        se->as.stmt_expr.stmts = stmts; se->as.stmt_expr.count = cnt;
        se->as.stmt_expr.value = rid; se->type = dt;
        return se;
    }
    if (b->as.braced_init.elem_count >= 1u) return cx_decay(p, b->as.braced_init.elems[0]);
    return make_cast(p, dt, alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp), sp);
}

static wasmicc_cx_expr *apply_conv_op(
    cx_parser *p, wasmicc_cx_sym *conv_sym, wasmicc_cx_expr *obj, wasmicc_span sp)
{
    wasmicc_cx_expr **aa = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_expr *));
    aa[0] = is_lvalue_expr(obj) ? make_addr_of(p, obj, sp)
        : bind_ref_arg(p, wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_qual(p->arena, obj->type, 1, 0)), obj, sp);
    return make_call_expr(p, conv_sym, aa, 1u, sp);
}

static wasmicc_cx_expr *apply_converting_ctor(
    cx_parser *p, wasmicc_cx_sym *ctor_sym, const wasmicc_cx_type *dst_ty, wasmicc_cx_expr *arg, wasmicc_span sp)
{
    wasmicc_cx_sym *tmp = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    wasmicc_cx_stmt **stmts = NULL;
    size_t cnt = 0u, cap = 0u;
    wasmicc_cx_stmt *vd = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
    wasmicc_cx_stmt *cs = alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
    wasmicc_cx_expr *tid = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    wasmicc_cx_expr *se;
    const wasmicc_cx_type *dt = wasmicc_cx_type_unqual(p->arena, wasmicc_cx_type_strip_ref(dst_ty));
    tmp->name = fmt_temp_name(p, "_ctmp", p->temp_counter++);
    tmp->mangled_name = tmp->name; tmp->type = dt; tmp->kind = WASMICC_CXSYM_LOCAL;
    vd->as.var_decl.sym = tmp;
    append_stmt(p, &stmts, &cnt, &cap, vd);
    tid->as.ident.sym = tmp; tid->type = dt;
    cs->as.expr_stmt.expr = make_ctor_call_with_this(p, ctor_sym, NULL, make_addr_of(p, tid, sp), &arg, 1u, sp);
    append_stmt(p, &stmts, &cnt, &cap, cs);
    se = alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
    se->as.stmt_expr.stmts = stmts; se->as.stmt_expr.count = cnt;
    se->as.stmt_expr.value = tid; se->type = dt;
    return se;
}

static wasmicc_cx_expr *resolve_and_build_call_tmpl(
    cx_parser *p, wasmicc_cx_sym *const *in_cands, size_t in_cnt,
    void *tmpl_cands, const wasmicc_cx_targ_desc *exp_targs, size_t exp_cnt,
    wasmicc_cx_expr *bound_this, const wasmicc_cx_type *obj_ty, int obj_is_lval,
    int is_qualified, wasmicc_cx_expr **raw_args, size_t raw_acnt, wasmicc_span sp)
{
    size_t i, k;
    wasmicc_cx_sym *cands[64];
    int cand_is_tmpl[64];
    size_t cand_cnt = 0u;
    int best_idx = -1;
    int ambiguous = 0;
    cx_ics best_ics[32];
    int best_this_sub = 99;
    wasmicc_cx_sym *chosen;
    const wasmicc_cx_type *fty;
    size_t param_off, total_acnt;
    wasmicc_cx_expr **final_args;
    wasmicc_cx_expr *call;

    for (i = 0u; i < in_cnt && cand_cnt < 64u; ++i) {
        cands[cand_cnt] = in_cands[i];
        cand_is_tmpl[cand_cnt] = 0;
        cand_cnt++;
    }
    if (tmpl_cands != NULL) {
        cx_template_def *td;
        for (td = (cx_template_def *)tmpl_cands; td != NULL && cand_cnt < 64u; td = td->next_overload) {
            wasmicc_cx_targ_desc *ded_args = NULL;
            size_t ded_cnt = 0u;
            if (deduce_func_template(p, td, exp_targs, exp_cnt, raw_args, raw_acnt, &ded_args, &ded_cnt, sp)) {
                wasmicc_cx_sym *tsym = instantiate_func_template(p, td, ded_args, ded_cnt, obj_ty, sp);
                if (tsym != NULL) {
                    cands[cand_cnt] = tsym;
                    cand_is_tmpl[cand_cnt] = 1;
                    cand_cnt++;
                }
            }
        }
    }

    if (cand_cnt == 0u) {
        error_always(p, sp, "no matching function for call", NULL);
        return alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
    }

    for (i = 0u; i < cand_cnt; ++i) {
        wasmicc_cx_sym *s = cands[i];
        const wasmicc_cx_type *st = s->type;
        size_t off = s->is_member_func ? 1u : 0u;
        size_t u_params, req = 0u;
        int this_sub = 0;
        cx_ics cur_ics[32];
        int ok = 1;
        if (st == NULL || st->kind != WASMICC_CX_FUNC) continue;
        if (s->is_member_func && obj_ty != NULL) {
            if (obj_ty->is_const && !s->is_const_method) continue;
            if (s->ref_qual == 1 && !obj_is_lval) continue;
            if (s->ref_qual == 2 && obj_is_lval) continue;
            if (!obj_ty->is_const && s->is_const_method) this_sub += 2;
            if (s->ref_qual == 0) this_sub += 1;
        }
        u_params = st->param_count >= off ? st->param_count - off : 0u;
        if (s->default_args != NULL) {
            for (k = 0u; k < u_params && k < s->default_arg_count; ++k) {
                if (s->default_args[k] == NULL) req = k + 1u;
            }
        } else {
            req = u_params;
        }
        if (raw_acnt < req || (!st->is_variadic && raw_acnt > u_params)) continue;

        for (k = 0u; k < raw_acnt && k < 32u; ++k) {
            if (k < u_params) {
                eval_expr_ics(p, raw_args[k], st->params[k + off], &cur_ics[k]);
            } else {
                cur_ics[k].rank = ICS_ELLIP;
                cur_ics[k].sub = 0;
                cur_ics[k].user_fn = NULL;
            }
            if (cur_ics[k].rank == ICS_BAD) { ok = 0; break; }
        }
        if (!ok) continue;

        if (best_idx < 0) {
            best_idx = (int)i;
            best_this_sub = this_sub;
            for (k = 0u; k < raw_acnt && k < 32u; ++k) best_ics[k] = cur_ics[k];
            ambiguous = 0;
        } else {
            int cur_better = 0, best_better = 0;
            if (this_sub < best_this_sub) cur_better = 1;
            else if (best_this_sub < this_sub) best_better = 1;
            for (k = 0u; k < raw_acnt && k < 32u; ++k) {
                if (cur_ics[k].rank < best_ics[k].rank ||
                    (cur_ics[k].rank == best_ics[k].rank && cur_ics[k].sub < best_ics[k].sub)) {
                    cur_better = 1;
                } else if (best_ics[k].rank < cur_ics[k].rank ||
                           (best_ics[k].rank == cur_ics[k].rank && best_ics[k].sub < cur_ics[k].sub)) {
                    best_better = 1;
                }
            }
            if (cur_better && !best_better) {
                best_idx = (int)i;
                best_this_sub = this_sub;
                for (k = 0u; k < raw_acnt && k < 32u; ++k) best_ics[k] = cur_ics[k];
                ambiguous = 0;
            } else if (!cur_better && !best_better) {
                if (!cand_is_tmpl[i] && cand_is_tmpl[best_idx]) {
                    best_idx = (int)i;
                    best_this_sub = this_sub;
                    for (k = 0u; k < raw_acnt && k < 32u; ++k) best_ics[k] = cur_ics[k];
                    ambiguous = 0;
                } else if (cand_is_tmpl[i] && !cand_is_tmpl[best_idx]) {
                    /* non-template stays better */
                } else {
                    ambiguous = 1;
                }
            } else if (cur_better && best_better) {
                ambiguous = 1;
            }
        }
    }

    if (best_idx < 0) {
        error_always(p, sp, "no matching function for call", NULL);
        chosen = cands[0];
        for (k = 0u; k < raw_acnt && k < 32u; ++k) {
            best_ics[k].rank = ICS_EXACT; best_ics[k].user_fn = NULL;
        }
    } else {
        if (ambiguous) error_always(p, sp, "call to overloaded function is ambiguous", NULL);
        chosen = cands[best_idx];
        if (chosen->is_deleted) error_always(p, sp, "call to deleted function", NULL);
    }

    fty = chosen->type;
    param_off = chosen->is_member_func ? 1u : 0u;
    total_acnt = param_off + raw_acnt;
    if (fty != NULL && fty->param_count > total_acnt && chosen->default_args != NULL) {
        total_acnt = fty->param_count;
    }
    final_args = total_acnt > 0u
        ? (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, total_acnt * sizeof(wasmicc_cx_expr *)) : NULL;

    if (chosen->is_member_func) {
        if (bound_this != NULL && fty != NULL && fty->param_count >= 1u &&
            fty->params[0] != NULL && fty->params[0]->kind == WASMICC_CX_PTR &&
            bound_this->type != NULL && bound_this->type->kind == WASMICC_CX_PTR &&
            cx_type_is_record(bound_this->type->pointee) &&
            cx_type_is_record(fty->params[0]->pointee) &&
            !wasmicc_cx_type_equal_unqual(bound_this->type->pointee, fty->params[0]->pointee) &&
            cx_is_derived(bound_this->type->pointee, fty->params[0]->pointee)) {
            uint32_t off = compute_base_offset(bound_this->type->pointee, fty->params[0]->pointee);
            bound_this = adjust_ptr_offset(p, bound_this, fty->params[0], (int32_t)off, sp);
        }
        final_args[0] = bound_this;
    }
    for (k = 0u; k < raw_acnt; ++k) {
        const wasmicc_cx_type *pt = (fty != NULL && (k + param_off) < fty->param_count)
            ? fty->params[k + param_off] : NULL;
        wasmicc_cx_expr *a = raw_args[k];
        if (a->kind == WASMICC_CXEXPR_BRACED_INIT && pt != NULL) {
            a = materialize_braced_arg(p, a, pt);
        } else if (k < 32u && best_ics[k].rank == ICS_USER && best_ics[k].user_fn != NULL) {
            a = best_ics[k].user_is_ctor
                ? apply_converting_ctor(p, best_ics[k].user_fn, pt, a, a->span)
                : apply_conv_op(p, best_ics[k].user_fn, a, a->span);
        }
        if (pt != NULL && wasmicc_cx_type_is_ref(pt)) {
            final_args[k + param_off] = bind_ref_arg(p, pt, a, a->span);
        } else if (pt != NULL && cx_type_is_record(pt) && a->type != NULL &&
                   wasmicc_cx_type_equal_unqual(a->type, pt) &&
                   (is_lvalue_expr(a) || a->is_xvalue) &&
                   (type_needs_copy_move_ctor(pt, a->is_xvalue) ||
                    (pt->cls != NULL && (pt->cls->has_user_move_ctor || pt->cls->has_user_move_assign)))) {
            const wasmicc_cx_type *ut = wasmicc_cx_type_unqual(p->arena, pt);
            wasmicc_cx_sym *ptmp = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
            wasmicc_cx_stmt **pstmts = NULL;
            size_t pcnt_s = 0u, pcap_s = 0u;
            wasmicc_cx_stmt *vd = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, a->span);
            wasmicc_cx_expr *pid = alloc_expr(p, WASMICC_CXEXPR_IDENT, a->span);
            wasmicc_cx_expr *se = alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, a->span);
            wasmicc_cx_stmt *inits;
            ptmp->name = fmt_temp_name(p, "_parg", p->temp_counter++);
            ptmp->mangled_name = ptmp->name; ptmp->type = ut; ptmp->kind = WASMICC_CXSYM_LOCAL;
            vd->as.var_decl.sym = ptmp;
            append_stmt(p, &pstmts, &pcnt_s, &pcap_s, vd);
            pid->as.ident.sym = ptmp; pid->type = ut;
            inits = emit_object_init_stmts_ex(p, make_addr_of(p, pid, a->span), ut, &a, 1u, 0, a->span);
            if (inits != NULL) append_stmt(p, &pstmts, &pcnt_s, &pcap_s, inits);
            if (wasmicc_cx_type_has_dtor(ut)) {
                wasmicc_cx_sym *asym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
                wasmicc_cx_stmt *sa = alloc_stmt(p, WASMICC_CXSTMT_EXPR, a->span);
                wasmicc_cx_expr *ae = alloc_expr(p, WASMICC_CXEXPR_BINARY, a->span);
                wasmicc_cx_expr *aid = alloc_expr(p, WASMICC_CXEXPR_IDENT, a->span);
                wasmicc_cx_expr *one = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, a->span);
                asym->name = fmt_temp_name(p, "_pact", p->temp_counter++);
                asym->mangled_name = asym->name; asym->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                asym->kind = WASMICC_CXSYM_LOCAL;
                aid->as.ident.sym = asym; aid->type = asym->type;
                one->as.int_lit.val = 1; one->type = asym->type;
                ae->as.binary.op = WASMICC_CBIN_ASSIGN; ae->as.binary.lhs = aid; ae->as.binary.rhs = one;
                ae->type = asym->type; sa->as.expr_stmt.expr = ae;
                pstmts[0] = sa;
                if (p->full_temp_count == p->full_temp_cap) {
                    size_t nc = p->full_temp_cap == 0u ? 8u : p->full_temp_cap * 2u;
                    cx_temp_item *nt = (cx_temp_item *)wasmicc_arena_alloc(p->arena, nc * sizeof(cx_temp_item));
                    if (p->full_temp_count > 0u) memcpy(nt, p->full_temps, p->full_temp_count * sizeof(cx_temp_item));
                    p->full_temps = nt; p->full_temp_cap = nc;
                }
                p->full_temps[p->full_temp_count].sym = ptmp;
                p->full_temps[p->full_temp_count].active_sym = asym;
                p->full_temps[p->full_temp_count].ty = ut;
                p->full_temp_count++;
            }
            se->as.stmt_expr.stmts = pstmts; se->as.stmt_expr.count = pcnt_s;
            se->as.stmt_expr.value = pid; se->type = ut;
            final_args[k + param_off] = se;
        } else {
            if (pt != NULL) a = coerce_for_target(p, pt, a, a->span);
            final_args[k + param_off] = cx_decay(p, a);
        }
    }
    if (fty != NULL && param_off + raw_acnt < total_acnt && chosen->default_args != NULL) {
        for (k = raw_acnt; param_off + k < total_acnt; ++k) {
            wasmicc_cx_expr *da = (k < chosen->default_arg_count && chosen->default_args[k] != NULL)
                ? chosen->default_args[k] : alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
            const wasmicc_cx_type *pt = fty->params[k + param_off];
            final_args[k + param_off] = (pt != NULL && wasmicc_cx_type_is_ref(pt))
                ? bind_ref_arg(p, pt, da, sp) : cx_decay(p, da);
        }
    }

    if (!is_qualified && chosen->is_member_func && chosen->is_virtual && chosen->vslot >= 0) {
        call = emit_virtual_call_expr(p, chosen->vslot, fty, final_args, total_acnt, sp);
    } else {
        call = make_call_expr(p, chosen, final_args, total_acnt, sp);
    }
    if (call->type != NULL && wasmicc_cx_type_is_ref(call->type)) {
        wasmicc_cx_expr *d = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
        d->as.unary.op = WASMICC_CUNOP_DEREF;
        d->as.unary.operand = call;
        d->type = call->type->pointee;
        if (call->type->kind == WASMICC_CX_RREF) d->is_xvalue = 1;
        return d;
    }
    return call;
}

static wasmicc_cx_expr *resolve_and_build_call(
    cx_parser *p, wasmicc_cx_sym *const *cands, size_t cand_cnt,
    wasmicc_cx_expr *bound_this, const wasmicc_cx_type *obj_ty, int obj_is_lval,
    wasmicc_cx_expr **raw_args, size_t raw_acnt, wasmicc_span sp)
{
    return resolve_and_build_call_tmpl(
        p, cands, cand_cnt, NULL, NULL, 0u, bound_this, obj_ty, obj_is_lval, 0, raw_args, raw_acnt, sp);
}

static wasmicc_cx_expr *try_overloaded_op(
    cx_parser *p, const char *opname, wasmicc_cx_expr **args, size_t acnt, wasmicc_span sp)
{
    int has_cls_or_enum = 0;
    size_t i;
    wasmicc_cx_sym **cands = NULL;
    size_t cnt = 0u, cap = 0u;
    wasmicc_cx_expr *obj_ptr = NULL;
    const wasmicc_cx_type *obj_ty = NULL;
    int obj_lval = 0;

    for (i = 0u; i < acnt; ++i) {
        const wasmicc_cx_type *t = args[i] != NULL ? args[i]->type : NULL;
        if (t != NULL && (t->kind == WASMICC_CX_STRUCT || t->kind == WASMICC_CX_UNION || t->kind == WASMICC_CX_ENUM)) {
            has_cls_or_enum = 1;
            break;
        }
    }
    if (!has_cls_or_enum) return NULL;

    /* 1. Try member operator on args[0] if it is a class */
    if (acnt >= 1u && args[0]->type != NULL &&
        (args[0]->type->kind == WASMICC_CX_STRUCT || args[0]->type->kind == WASMICC_CX_UNION)) {
        const wasmicc_cx_type *ut = args[0]->type->unqual_self != NULL ? args[0]->type->unqual_self : args[0]->type;
        if (ut->cls != NULL) {
            cx_template_def *op_td = find_class_member_template(ut, opname);
            for (i = 0u; i < ut->cls->member_count; ++i) {
                const wasmicc_cx_member *m = &ut->cls->members[i];
                if (m->kind == WASMICC_CXMEM_METHOD && m->name != NULL &&
                    strcmp(m->name, opname) == 0 && m->sym != NULL) {
                    if (m->type != NULL &&
                        (m->type->param_count == acnt - 1u ||
                         (strcmp(opname, "operator()") == 0 && m->type->param_count >= acnt - 1u))) {
                        add_cand_sym(&cands, &cnt, &cap, p->arena, m->sym);
                    }
                }
            }
            if (cnt > 0u || op_td != NULL) {
                obj_ty = args[0]->type;
                obj_lval = is_lvalue_expr(args[0]);
                obj_ptr = obj_lval ? make_addr_of(p, args[0], sp)
                    : bind_ref_arg(p, wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_qual(p->arena, ut, 1, 0)), args[0], sp);
                return resolve_and_build_call_tmpl(
                    p, cands, cnt, op_td, NULL, 0u, obj_ptr, obj_ty, obj_lval, 0, args + 1, acnt - 1u, sp);
            }
        }
    }

    /* 2. Free / ADL non-member operator (operator= must be a member) */
    if (strcmp(opname, "operator=") == 0) return NULL;
    collect_lexical_cands(p, opname, &cands, &cnt, &cap);
    for (i = 0u; i < acnt; ++i) {
        collect_adl_cands_for_type(p, args[i]->type, opname, &cands, &cnt, &cap);
    }
    if (cnt > 0u) {
        return resolve_and_build_call(p, cands, cnt, NULL, NULL, 0, args, acnt, sp);
    }
    return NULL;
}

static wasmicc_cx_expr *coerce_for_target(
    cx_parser *p, const wasmicc_cx_type *dst_ty, wasmicc_cx_expr *e, wasmicc_span sp)
{
    cx_ics ics;
    if (e == NULL || dst_ty == NULL) return e;
    if (e->kind == WASMICC_CXEXPR_OVERLOAD_SET) {
        e = cx_decay(p, coerce_overload_for_target(p, e, dst_ty));
    }
    if (e->kind == WASMICC_CXEXPR_BRACED_INIT) {
        return materialize_braced_arg(p, e, dst_ty);
    }
    if (dst_ty->kind == WASMICC_CX_MEMPTR) {
        if (e->is_null_const || (e->kind == WASMICC_CXEXPR_INT_LIT && e->as.int_lit.val == 0)) {
            return make_cast(p, dst_ty, e, sp);
        }
        if (e->type != NULL && e->type->kind == WASMICC_CX_MEMPTR) {
            return make_cast(p, dst_ty, e, sp);
        }
    }
    if (dst_ty->kind == WASMICC_CX_PTR && dst_ty->pointee != NULL && dst_ty->pointee->kind == WASMICC_CX_FUNC &&
        e->type != NULL) {
        const wasmicc_cx_type *ut = e->type->unqual_self != NULL ? e->type->unqual_self : e->type;
        if (ut->kind == WASMICC_CX_STRUCT && ut->cls != NULL && ut->cls->is_captureless_lambda) {
            const wasmicc_cx_member *opm = find_class_member(ut, "operator()", WASMICC_CXMEM_METHOD);
            const wasmicc_cx_type *fty = dst_ty->pointee;
            if (opm != NULL && opm->sym != NULL && p->cur_tu != NULL && p->cur_tu_cap != NULL) {
                wasmicc_cx_sym *tsym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
                wasmicc_cx_decl *td = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
                wasmicc_cx_sym **pms = fty->param_count > 0u ? (wasmicc_cx_sym **)wasmicc_arena_alloc(
                    p->arena, fty->param_count * sizeof(wasmicc_cx_sym *)) : NULL;
                wasmicc_cx_sym *lsym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
                wasmicc_cx_stmt *lvd = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
                wasmicc_cx_expr *lid = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                wasmicc_cx_expr **cargs = (wasmicc_cx_expr **)wasmicc_arena_alloc(
                    p->arena, (fty->param_count + 1u) * sizeof(wasmicc_cx_expr *));
                wasmicc_cx_expr *call_e;
                wasmicc_cx_stmt **bstmts = NULL;
                size_t bcnt = 0u, bcap = 0u, k;
                wasmicc_cx_stmt *blk = alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
                wasmicc_cx_expr *fnid;
                tsym->name = fmt_temp_name(p, "__ltramp_", p->temp_counter++);
                tsym->mangled_name = tsym->name; tsym->type = fty; tsym->kind = WASMICC_CXSYM_FUNC;
                tsym->is_static = 1; tsym->span = sp;
                lsym->name = "_lc"; lsym->mangled_name = lsym->name; lsym->type = ut; lsym->kind = WASMICC_CXSYM_LOCAL;
                lvd->as.var_decl.sym = lsym;
                append_stmt(p, &bstmts, &bcnt, &bcap, lvd);
                lid->as.ident.sym = lsym; lid->type = ut;
                cargs[0] = make_addr_of(p, lid, sp);
                for (k = 0u; k < fty->param_count; ++k) {
                    wasmicc_cx_sym *ps = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
                    wasmicc_cx_expr *pe = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                    ps->name = fmt_temp_name(p, "_lp", p->temp_counter++);
                    ps->mangled_name = ps->name; ps->type = fty->params[k]; ps->kind = WASMICC_CXSYM_PARAM;
                    pms[k] = ps;
                    pe->as.ident.sym = ps; pe->type = fty->params[k];
                    cargs[k + 1u] = pe;
                }
                call_e = make_call_expr(p, opm->sym, cargs, fty->param_count + 1u, sp);
                if (fty->ret != NULL && fty->ret->kind == WASMICC_CX_VOID) {
                    wasmicc_cx_stmt *es = alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
                    es->as.expr_stmt.expr = call_e;
                    append_stmt(p, &bstmts, &bcnt, &bcap, es);
                } else {
                    wasmicc_cx_stmt *rs = alloc_stmt(p, WASMICC_CXSTMT_RETURN, sp);
                    rs->as.ret_stmt.expr = call_e;
                    append_stmt(p, &bstmts, &bcnt, &bcap, rs);
                }
                blk->as.block.stmts = bstmts; blk->as.block.count = bcnt;
                td->kind = WASMICC_CXDECL_FUNC; td->sym = tsym; td->span = sp;
                td->params = pms; td->param_count = fty->param_count; td->body = blk;
                append_tu_decl(p, p->cur_tu, td, p->cur_tu_cap);
                fnid = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                fnid->as.ident.sym = tsym; fnid->type = fty;
                return make_addr_of(p, fnid, sp);
            }
        }
    }
    if (dst_ty->kind == WASMICC_CX_PTR && e->type != NULL) {
        const wasmicc_cx_type *st = wasmicc_cx_type_decay(p->arena, e->type);
        if (st != NULL && st->kind == WASMICC_CX_PTR &&
            cx_type_is_record(dst_ty->pointee) && cx_type_is_record(st->pointee) &&
            !wasmicc_cx_type_equal_unqual(st->pointee, dst_ty->pointee) &&
            cx_is_derived(st->pointee, dst_ty->pointee)) {
            return make_cast(p, dst_ty, e, sp);
        }
    }
    if (cx_type_is_record(dst_ty) && e->type != NULL && cx_type_is_record(e->type) &&
        !wasmicc_cx_type_equal_unqual(e->type, dst_ty) &&
        cx_is_derived(e->type, dst_ty)) {
        return step_to_owner_expr(p, e, 0, e->type, dst_ty, sp);
    }
    eval_expr_ics(p, e, dst_ty, &ics);
    if (ics.rank == ICS_USER && ics.user_fn != NULL) {
        e = ics.user_is_ctor
            ? apply_converting_ctor(p, ics.user_fn, dst_ty, e, sp)
            : apply_conv_op(p, ics.user_fn, e, sp);
    }
    return e;
}

static wasmicc_cx_expr *coerce_contextual_bool(cx_parser *p, wasmicc_cx_expr *e, wasmicc_span sp)
{
    if (e != NULL && e->type != NULL &&
        (e->type->kind == WASMICC_CX_STRUCT || e->type->kind == WASMICC_CX_UNION)) {
        wasmicc_cx_sym *cs = find_conv_op_sym(e->type, wasmicc_cx_type_prim(WASMICC_CX_BOOL), 1);
        if (cs != NULL) return apply_conv_op(p, cs, e, sp);
    }
    return e;
}

static const char *binop_to_opname(wasmicc_c_binop op)
{
    switch (op) {
    case WASMICC_CBIN_ADD:        return "operator+";
    case WASMICC_CBIN_SUB:        return "operator-";
    case WASMICC_CBIN_MUL:        return "operator*";
    case WASMICC_CBIN_DIV:        return "operator/";
    case WASMICC_CBIN_MOD:        return "operator%";
    case WASMICC_CBIN_SHL:        return "operator<<";
    case WASMICC_CBIN_SHR:        return "operator>>";
    case WASMICC_CBIN_LT:         return "operator<";
    case WASMICC_CBIN_LE:         return "operator<=";
    case WASMICC_CBIN_GT:         return "operator>";
    case WASMICC_CBIN_GE:         return "operator>=";
    case WASMICC_CBIN_EQ:         return "operator==";
    case WASMICC_CBIN_NE:         return "operator!=";
    case WASMICC_CBIN_BITAND:     return "operator&";
    case WASMICC_CBIN_BITXOR:     return "operator^";
    case WASMICC_CBIN_BITOR:      return "operator|";
    case WASMICC_CBIN_LOGAND:     return "operator&&";
    case WASMICC_CBIN_LOGOR:      return "operator||";
    case WASMICC_CBIN_ASSIGN:     return "operator=";
    case WASMICC_CBIN_ADD_ASSIGN: return "operator+=";
    case WASMICC_CBIN_SUB_ASSIGN: return "operator-=";
    case WASMICC_CBIN_MUL_ASSIGN: return "operator*=";
    case WASMICC_CBIN_DIV_ASSIGN: return "operator/=";
    case WASMICC_CBIN_MOD_ASSIGN: return "operator%=";
    case WASMICC_CBIN_SHL_ASSIGN: return "operator<<=";
    case WASMICC_CBIN_SHR_ASSIGN: return "operator>>=";
    case WASMICC_CBIN_AND_ASSIGN: return "operator&=";
    case WASMICC_CBIN_XOR_ASSIGN: return "operator^=";
    case WASMICC_CBIN_OR_ASSIGN:  return "operator|=";
    case WASMICC_CBIN_COMMA:      return "operator,";
    default: return NULL;
    }
}

static wasmicc_cx_sym *lookup_local_above_class(const cx_parser *p, const char *name)
{
    const cx_scope *s;
    for (s = p->scope; s != NULL; s = s->parent) {
        wasmicc_cx_sym *found;
        if (s->class_scope != NULL || s->parent == NULL) break;
        found = lookup_sym_in_scope_rec(s, name, 0);
        if (found != NULL) return found;
        if (s->kind == CXSCOPE_FUNC) break;
    }
    return NULL;
}

static int peek_binop(const cx_parser *p, wasmicc_c_binop *out_op, int *out_prec);
static wasmicc_cx_expr *build_bin_node(
    cx_parser *p, wasmicc_c_binop op, wasmicc_cx_expr *l, wasmicc_cx_expr *r, wasmicc_span sp);

static wasmicc_cx_expr *parse_primary(cx_parser *p)
{
    const wasmicc_tok *t = peek(p);
    if (t->kind == WASMICC_TOK_INT_LIT) {
        advance(p);
        return parse_int_lit(p, t);
    }
    if (t->kind == WASMICC_TOK_FLOAT_LIT) {
        advance(p);
        return parse_float_lit(p, t);
    }
    if (t->kind == WASMICC_TOK_CHAR_LIT) {
        advance(p);
        return parse_char_lit(p, t);
    }
    if (t->kind == WASMICC_TOK_STR_LIT) {
        return parse_str_lit(p);
    }
    if (match_kw(p, WASMICC_CPPKW_TRUE)) {
        wasmicc_cx_expr *e = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
        e->as.int_lit.val = 1;
        e->type = wasmicc_cx_type_prim(WASMICC_CX_BOOL);
        return e;
    }
    if (match_kw(p, WASMICC_CPPKW_FALSE)) {
        wasmicc_cx_expr *e = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
        e->as.int_lit.val = 0;
        e->type = wasmicc_cx_type_prim(WASMICC_CX_BOOL);
        return e;
    }
    if (match_kw(p, WASMICC_CPPKW_NULLPTR)) {
        wasmicc_cx_expr *e = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
        e->as.int_lit.val = 0;
        e->is_null_const = 1;
        e->type = wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID));
        return e;
    }
    if (match_kw(p, WASMICC_CPPKW_THIS)) {
        wasmicc_cx_expr *e = alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
        if (p->cur_this_sym == NULL) {
            error_always(p, t->span, "invalid use of 'this' outside member function", NULL);
            e->type = wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_VOID));
            return e;
        }
        if (p->cur_class != NULL && p->cur_class->cls != NULL) {
            const wasmicc_cx_member *tm = find_class_member(p->cur_class, "__this", WASMICC_CXMEM_FIELD);
            if (tm != NULL) {
                wasmicc_cx_expr *th = alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                wasmicc_cx_expr *me = alloc_expr(p, WASMICC_CXEXPR_MEMBER, t->span);
                th->as.ident.sym = p->cur_this_sym; th->type = p->cur_this_sym->type;
                me->as.member.base = th; me->as.member.field_name = tm->name;
                me->as.member.field = wasmicc_c_type_find_field(p->cur_class->c_type, tm->name);
                me->as.member.is_arrow = 1; me->type = tm->type;
                return me;
            }
            tm = find_class_member(p->cur_class, "__self", WASMICC_CXMEM_FIELD);
            if (tm != NULL) {
                wasmicc_cx_expr *th = alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                wasmicc_cx_expr *me = alloc_expr(p, WASMICC_CXEXPR_MEMBER, t->span);
                th->as.ident.sym = p->cur_this_sym; th->type = p->cur_this_sym->type;
                me->as.member.base = th; me->as.member.field_name = tm->name;
                me->as.member.field = wasmicc_c_type_find_field(p->cur_class->c_type, tm->name);
                me->as.member.is_arrow = 1; me->type = tm->type;
                return make_addr_of(p, me, t->span);
            }
        }
        e->as.ident.sym = p->cur_this_sym;
        e->type = p->cur_this_sym->type;
        return e;
    }
    if (at_kw(p, WASMICC_CPPKW_THROW)) {
        advance(p);
        error_always(p, t->span, "C++ exceptions are not supported (-fno-exceptions)", NULL);
        return alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
    }
    if (at_kw(p, WASMICC_CPPKW_TYPEID) || at_kw(p, WASMICC_CPPKW_DYNAMIC_CAST)) {
        advance(p);
        error_always(p, t->span, "RTTI is not supported (-fno-rtti)", NULL);
        return alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
    }
    if (match_kw(p, WASMICC_CPPKW_STATIC_CAST) ||
        match_kw(p, WASMICC_CPPKW_CONST_CAST) ||
        match_kw(p, WASMICC_CPPKW_REINTERPRET_CAST)) {
        const wasmicc_cx_type *ty;
        wasmicc_cx_expr *arg;
        expect_punct(p, WASMICC_CPPPUNCT_LT, "expected '<' after cast", "insert '<'");
        ty = parse_typename(p);
        expect_punct(p, WASMICC_CPPPUNCT_GT, "expected '>' after type in cast", "insert '>'");
        expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '(' after '>'", "insert '('");
        arg = parse_expr(p);
        expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
        if (ty != NULL && wasmicc_cx_type_is_ref(ty)) {
            wasmicc_cx_expr *b;
            if (ty->kind == WASMICC_CX_RREF && (is_lvalue_expr(arg) || arg->is_xvalue)) {
                const wasmicc_cx_type *at = arg->type;
                const wasmicc_cx_type *pt = ty->pointee != NULL ? ty->pointee : wasmicc_cx_type_prim(WASMICC_CX_INT);
                wasmicc_cx_expr *addr = (arg->is_xvalue && arg->kind == WASMICC_CXEXPR_UNARY &&
                                         arg->as.unary.op == WASMICC_CUNOP_DEREF)
                    ? arg->as.unary.operand
                    : make_addr_of(p, arg, t->span);
                if (at != NULL && cx_type_is_record(at) && cx_type_is_record(pt) &&
                    !wasmicc_cx_type_equal_unqual(at, pt)) {
                    if (cx_is_derived(at, pt)) {
                        uint32_t off = compute_base_offset(at, pt);
                        addr = adjust_ptr_offset(p, addr, wasmicc_cx_type_ptr(p->arena, pt), (int32_t)off, t->span);
                    } else if (cx_is_derived(pt, at)) {
                        uint32_t off = compute_base_offset(pt, at);
                        addr = adjust_ptr_offset(p, addr, wasmicc_cx_type_ptr(p->arena, pt), -(int32_t)off, t->span);
                    }
                }
                b = make_cast(p, wasmicc_cx_type_ptr(p->arena, pt), addr, t->span);
            } else {
                b = bind_ref_arg(p, ty, arg, t->span);
            }
            wasmicc_cx_expr *d = alloc_expr(p, WASMICC_CXEXPR_UNARY, t->span);
            d->as.unary.op = WASMICC_CUNOP_DEREF;
            d->as.unary.operand = make_cast(p, wasmicc_cx_type_ptr(p->arena, ty->pointee), b, t->span);
            d->type = ty->pointee;
            if (ty->kind == WASMICC_CX_RREF) d->is_xvalue = 1;
            return d;
        }
        return make_cast(p, ty, cx_decay(p, arg), t->span);
    }
    if (is_simple_type_kw(t)) {
        cx_decl_specs ds;
        wasmicc_cx_expr *arg;
        parse_decl_specs(p, &ds);
        expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '(' after type name", "insert '('");
        if (match_punct(p, WASMICC_CPPPUNCT_RPAREN)) {
            arg = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
            arg->as.int_lit.val = 0;
            arg->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
        } else {
            arg = parse_expr(p);
            expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
        }
        return make_cast(p, ds.type, cx_decay(p, arg), t->span);
    }
    if (match_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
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
                (void)find_pack_len_in_range(p, pat_start, pat_end, &n);
            } else if (is_unary_right) {
                pat_start = expr_start; pat_end = ell_pos - 1u; fold_right = 1;
                (void)find_pack_len_in_range(p, pat_start, pat_end, &n);
            } else {
                if (find_pack_len_in_range(p, expr_start, ell_pos - 1u, &n)) {
                    fold_right = 1;
                    pat_start = expr_start; pat_end = ell_pos - 1u;
                    init_start = ell_pos + 2u;
                } else {
                    fold_right = 0;
                    init_start = expr_start;
                    pat_start = ell_pos + 2u; pat_end = rparen_pos;
                    (void)find_pack_len_in_range(p, pat_start, pat_end, &n);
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
                    res = parse_assign(p);
                    p->count = sc;
                } else {
                    res = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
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
                    acc = parse_assign(p);
                    p->count = sc;
                }
                if (fold_right) {
                    for (ei = n; ei > 0u; --ei) {
                        wasmicc_cx_expr *elem;
                        p->pack_elem_cursor = (int)(ei - 1u);
                        p->pos = pat_start;
                        p->count = pat_end;
                        elem = parse_assign(p);
                        p->count = sc;
                        acc = (acc == NULL) ? elem : build_bin_node(p, fop, elem, acc, t->span);
                    }
                } else {
                    for (ei = 0u; ei < n; ++ei) {
                        wasmicc_cx_expr *elem;
                        p->pack_elem_cursor = (int)ei;
                        p->pos = pat_start;
                        p->count = pat_end;
                        elem = parse_assign(p);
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
            expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            return e;
        }
    }
    if (at_punct(p, WASMICC_CPPPUNCT_COLONCOLON) ||
        (t->kind == WASMICC_TOK_IDENT && peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
         peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_COLONCOLON)) {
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
        if (resolve_qualified_mut_ex(p, p->pos, &qend, &qgt, &qsym, &qet, &qev, &qiev,
                                     &qns, &qftd, &qea, &qecnt)) {
            p->pos = qend;
            p->pending_gt = qgt;
            if (qiev) {
                wasmicc_cx_expr *e = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
                e->as.int_lit.val = qev;
                e->type = qet;
                return e;
            }
            if (qsym != NULL && qsym->kind == WASMICC_CXSYM_TYPEDEF &&
                (at_punct(p, WASMICC_CPPPUNCT_LPAREN) || at_punct(p, WASMICC_CPPPUNCT_LBRACE))) {
                return parse_temp_or_cast(p, qsym->type, t->span);
            }
            if (qsym != NULL && qsym->kind == WASMICC_CXSYM_ENUM_CONST && !qsym->is_tparam_nontype) {
                wasmicc_cx_expr *e = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
                e->as.int_lit.val = qsym->enum_val;
                e->type = qsym->type;
                return e;
            }
            if ((qsym != NULL && qsym->kind == WASMICC_CXSYM_FUNC) || qftd != NULL) {
                const char *fn_name = qftd != NULL ? qftd->name : qsym->name;
                wasmicc_cx_sym **cands = NULL;
                size_t cnt = 0u, cap = 0u;
                wasmicc_cx_expr *oe = alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, t->span);
                if (qns != NULL && qns->scope != NULL && fn_name != NULL) {
                    collect_scope_cands_rec(qns->scope, fn_name, &cands, &cnt, &cap, p->arena, 0);
                }
                if (cnt == 0u && qsym != NULL && qsym->kind == WASMICC_CXSYM_FUNC) {
                    add_cand_sym(&cands, &cnt, &cap, p->arena, qsym);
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
                wasmicc_cx_expr *e = alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                e->as.ident.sym = qsym;
                e->type = qsym->type;
                if (qsym->type != NULL && wasmicc_cx_type_is_ref(qsym->type)) {
                    wasmicc_cx_expr *d = alloc_expr(p, WASMICC_CXEXPR_UNARY, t->span);
                    d->as.unary.op = WASMICC_CUNOP_DEREF;
                    d->as.unary.operand = e;
                    d->type = qsym->type->pointee;
                    return d;
                }
                return e;
            }
        } else if (t->kind == WASMICC_TOK_IDENT && p->cur_class != NULL) {
            const wasmicc_cx_type *rec = lookup_tag(p, t->text);
            if (rec != NULL && rec->cls != NULL && cx_is_derived(p->cur_class, rec) &&
                (peek_n(p, 2u)->kind == WASMICC_TOK_IDENT ||
                 (peek_n(p, 2u)->kind == WASMICC_TOK_KEYWORD &&
                  peek_n(p, 2u)->subkind == WASMICC_CPPKW_OPERATOR))) {
                const char *mname;
                const wasmicc_cx_type *owner = NULL;
                wasmicc_cx_access comb_acc = WASMICC_CXACC_PUBLIC;
                const wasmicc_cx_member *cm;
                advance(p); /* Base */
                advance(p); /* :: */
                mname = match_kw(p, WASMICC_CPPKW_OPERATOR) ? parse_operator_name(p) : advance(p)->text;
                cm = find_member_in_hierarchy(rec, mname, -1, &owner, &comb_acc);
                if (cm != NULL) {
                    check_member_access_combined(p, owner, cm, comb_acc, t->span);
                    if (cm->kind == WASMICC_CXMEM_FIELD && p->cur_this_sym != NULL) {
                        wasmicc_cx_expr *th = alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                        wasmicc_cx_expr *base_obj;
                        wasmicc_cx_expr *me = alloc_expr(p, WASMICC_CXEXPR_MEMBER, t->span);
                        int same_cls;
                        th->as.ident.sym = p->cur_this_sym;
                        th->type = p->cur_this_sym->type;
                        base_obj = step_to_owner_expr(p, th, 1, p->cur_class, owner, t->span);
                        same_cls = (base_obj == th);
                        me->as.member.base = base_obj;
                        me->as.member.field_name = cm->name;
                        me->as.member.field = wasmicc_c_type_find_field(owner->c_type, cm->name);
                        me->as.member.is_arrow = same_cls ? 1 : 0;
                        me->type = cm->type;
                        return me;
                    }
                    if (cm->kind == WASMICC_CXMEM_STATIC_VAR && cm->sym != NULL) {
                        wasmicc_cx_expr *e = alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                        e->as.ident.sym = cm->sym;
                        e->type = cm->sym->type;
                        return e;
                    }
                    if (cm->kind == WASMICC_CXMEM_METHOD && cm->sym != NULL) {
                        wasmicc_cx_sym **mc = NULL;
                        size_t mcnt = 0u, mcap = 0u;
                        collect_hierarchy_methods(rec, mname, &mc, &mcnt, &mcap, p->arena);
                        if (mcnt > 0u) {
                            wasmicc_cx_expr *th = NULL;
                            wasmicc_cx_expr *oe = alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, t->span);
                            if (p->cur_this_sym != NULL && !cm->is_static) {
                                uint32_t off = compute_base_offset(p->cur_class, rec);
                                th = alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                                th->as.ident.sym = p->cur_this_sym;
                                th->type = p->cur_this_sym->type;
                                if (off != 0u) {
                                    th = adjust_ptr_offset(p, th, wasmicc_cx_type_ptr(p->arena, rec), (int32_t)off, t->span);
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
            wasmicc_cx_expr *e = alloc_expr(p, WASMICC_CXEXPR_VA_START, t->span);
            advance(p);
            expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
            e->as.va_op.ap = parse_assign(p);
            expect_punct(p, WASMICC_CPPPUNCT_COMMA, "expected ','", "insert ','");
            e->as.va_op.arg2 = parse_assign(p);
            expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            e->type = wasmicc_cx_type_prim(WASMICC_CX_VOID);
            return e;
        }
        if (strcmp(t->text, "__builtin_va_arg") == 0) {
            wasmicc_cx_expr *e = alloc_expr(p, WASMICC_CXEXPR_VA_ARG, t->span);
            advance(p);
            expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
            e->as.va_op.ap = parse_assign(p);
            expect_punct(p, WASMICC_CPPPUNCT_COMMA, "expected ','", "insert ','");
            e->as.va_op.arg_type = parse_typename(p);
            expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            e->type = e->as.va_op.arg_type;
            return e;
        }
        if (strcmp(t->text, "__builtin_va_end") == 0) {
            wasmicc_cx_expr *e = alloc_expr(p, WASMICC_CXEXPR_VA_END, t->span);
            advance(p);
            expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
            e->as.va_op.ap = parse_assign(p);
            expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            e->type = wasmicc_cx_type_prim(WASMICC_CX_VOID);
            return e;
        }
        if (strcmp(t->text, "__builtin_va_copy") == 0) {
            wasmicc_cx_expr *e = alloc_expr(p, WASMICC_CXEXPR_VA_COPY, t->span);
            advance(p);
            expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
            e->as.va_op.ap = parse_assign(p);
            expect_punct(p, WASMICC_CPPPUNCT_COMMA, "expected ','", "insert ','");
            e->as.va_op.arg2 = parse_assign(p);
            expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            e->type = wasmicc_cx_type_prim(WASMICC_CX_VOID);
            return e;
        }
        if (strcmp(t->text, "__builtin_trap") == 0) {
            wasmicc_cx_expr *e = alloc_expr(p, WASMICC_CXEXPR_BUILTIN_TRAP, t->span);
            advance(p);
            expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
            expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            e->type = wasmicc_cx_type_prim(WASMICC_CX_VOID);
            return e;
        }
        if (strcmp(t->text, "__builtin_huge_val") == 0 || strcmp(t->text, "__builtin_inf") == 0) {
            wasmicc_cx_expr *e = alloc_expr(p, WASMICC_CXEXPR_FLOAT_LIT, t->span);
            advance(p);
            expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
            expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            e->as.float_lit.val = bits_to_double(0x7ff0000000000000ULL);
            e->type = wasmicc_cx_type_prim(WASMICC_CX_DOUBLE);
            return e;
        }
        if (strcmp(t->text, "__builtin_huge_valf") == 0 || strcmp(t->text, "__builtin_inff") == 0) {
            wasmicc_cx_expr *e = alloc_expr(p, WASMICC_CXEXPR_FLOAT_LIT, t->span);
            advance(p);
            expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
            expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            e->as.float_lit.val = bits_to_double(0x7ff0000000000000ULL);
            e->type = wasmicc_cx_type_prim(WASMICC_CX_FLOAT);
            return e;
        }
        if (strcmp(t->text, "__builtin_nanf") == 0 || strcmp(t->text, "__builtin_nan") == 0) {
            int is_f = strcmp(t->text, "__builtin_nanf") == 0;
            wasmicc_cx_expr *e = alloc_expr(p, WASMICC_CXEXPR_FLOAT_LIT, t->span);
            advance(p);
            expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
            if (!at_punct(p, WASMICC_CPPPUNCT_RPAREN)) (void)parse_expr(p);
            expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            e->as.float_lit.val = bits_to_double(0x7ff8000000000000ULL);
            e->type = wasmicc_cx_type_prim(is_f ? WASMICC_CX_FLOAT : WASMICC_CX_DOUBLE);
            return e;
        }
        if (strcmp(t->text, "__builtin_offsetof") == 0) {
            const wasmicc_cx_type *ty;
            uint64_t off = 0u;
            wasmicc_cx_expr *e = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
            advance(p);
            expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
            ty = parse_typename(p);
            expect_punct(p, WASMICC_CPPPUNCT_COMMA, "expected ','", "insert ','");
            while (peek(p)->kind == WASMICC_TOK_IDENT) {
                const char *fn = advance(p)->text;
                const wasmicc_c_field *cf = ty != NULL ? wasmicc_c_type_find_field(ty->c_type, fn) : NULL;
                if (cf != NULL) {
                    off += cf->offset;
                    ty = wasmicc_cx_find_field_type(ty, fn);
                }
                if (!match_punct(p, WASMICC_CPPPUNCT_DOT)) break;
            }
            expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            e->as.int_lit.val = (int64_t)off;
            e->type = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
            return e;
        }
        if (strcmp(t->text, "__is_same") == 0 || strcmp(t->text, "__is_base_of") == 0 ||
            strcmp(t->text, "__is_convertible") == 0 || strcmp(t->text, "__is_convertible_to") == 0) {
            int kind = strcmp(t->text, "__is_same") == 0 ? 0
                : (strcmp(t->text, "__is_base_of") == 0 ? 1 : 2);
            const wasmicc_cx_type *t1, *t2;
            wasmicc_cx_expr *e = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
            int res = 0;
            advance(p);
            expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
            t1 = parse_typename(p);
            expect_punct(p, WASMICC_CPPPUNCT_COMMA, "expected ','", "insert ','");
            t2 = parse_typename(p);
            expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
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
            wasmicc_cx_expr *e = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
            int res = 0;
            advance(p);
            expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
            ty1 = parse_typename(p);
            expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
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

        advance(p);
        {
            cx_template_def *top_td = lookup_template(p, t->text);
            if (top_td != NULL && top_td->kind == CXTMPL_VAR && at_punct(p, WASMICC_CPPPUNCT_LT)) {
                wasmicc_cx_targ_desc *vargs = NULL;
                size_t vacnt = 0u;
                if (parse_tmpl_arg_list(p, top_td, &vargs, &vacnt, t->span)) {
                    wasmicc_cx_sym *vsym = instantiate_var_template(p, top_td, vargs, vacnt, t->span);
                    if (vsym != NULL) {
                        wasmicc_cx_expr *e = alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                        e->as.ident.sym = vsym;
                        e->type = vsym->type;
                        return e;
                    }
                }
            }
            if (top_td != NULL && (top_td->kind == CXTMPL_CLASS || top_td->kind == CXTMPL_ALIAS) &&
                at_punct(p, WASMICC_CPPPUNCT_LT)) {
                const wasmicc_cx_type *tty = parse_and_instantiate_tmpl_type(p, top_td, t->span);
                while (tty != NULL && match_punct(p, WASMICC_CPPPUNCT_COLONCOLON)) {
                    if (peek(p)->kind != WASMICC_TOK_IDENT) break;
                    {
                        const char *mname = advance(p)->text;
                        if (tty->kind == WASMICC_CX_ENUM) {
                            size_t ek;
                            for (ek = 0u; ek < tty->enum_count; ++ek) {
                                if (strcmp(tty->enum_names[ek], mname) == 0) {
                                    wasmicc_cx_expr *ev = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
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
                            const wasmicc_cx_member *cm = find_member_in_hierarchy(tty, mname, -1, &owner, &comb_acc);
                            if (cm != NULL) {
                                check_member_access_combined(p, owner, cm, comb_acc, t->span);
                                if (cm->kind == WASMICC_CXMEM_TYPEDEF && cm->type != NULL) {
                                    tty = cm->type;
                                    continue;
                                }
                                if (cm->kind == WASMICC_CXMEM_STATIC_VAR && cm->sym != NULL) {
                                    wasmicc_cx_expr *e = alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                                    e->as.ident.sym = cm->sym;
                                    e->type = cm->sym->type;
                                    if (cm->sym->type != NULL && wasmicc_cx_type_is_ref(cm->sym->type)) {
                                        wasmicc_cx_expr *d = alloc_expr(p, WASMICC_CXEXPR_UNARY, t->span);
                                        d->as.unary.op = WASMICC_CUNOP_DEREF;
                                        d->as.unary.operand = e;
                                        d->type = cm->sym->type->pointee;
                                        return d;
                                    }
                                    return e;
                                }
                                if (cm->kind == WASMICC_CXMEM_METHOD && cm->sym != NULL) {
                                    wasmicc_cx_sym **ol = (wasmicc_cx_sym **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_sym *));
                                    wasmicc_cx_expr *oe = alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, t->span);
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
                                    wasmicc_cx_expr *oe = alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, t->span);
                                    if (at_punct(p, WASMICC_CPPPUNCT_LT)) {
                                        parse_tmpl_arg_list(p, mtd->next_overload == NULL ? mtd : NULL, &ea, &ecnt, t->span);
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
                if (tty != NULL && (at_punct(p, WASMICC_CPPPUNCT_LPAREN) || at_punct(p, WASMICC_CPPPUNCT_LBRACE))) {
                    return parse_temp_or_cast(p, tty, t->span);
                }
            }
            if (top_td == NULL && p->cur_class != NULL) {
                cx_template_def *mtd = find_class_member_template(p->cur_class, t->text);
                if (mtd != NULL) top_td = mtd;
            }
            if (top_td != NULL && top_td->kind == CXTMPL_FUNC && at_punct(p, WASMICC_CPPPUNCT_LT)) {
                wasmicc_cx_targ_desc *ea = NULL;
                size_t ecnt = 0u;
                wasmicc_cx_expr *oe = alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, t->span);
                parse_tmpl_arg_list(p, top_td->next_overload == NULL ? top_td : NULL, &ea, &ecnt, t->span);
                oe->as.overload_set.tmpl_cands = top_td;
                oe->as.overload_set.explicit_targs = ea;
                oe->as.overload_set.explicit_targ_count = ecnt;
                oe->as.overload_set.fn_name = t->text;
                if (top_td->enclosing_class != NULL && p->cur_this_sym != NULL) {
                    wasmicc_cx_expr *th = alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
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
                sym = lookup_local_above_class(p, t->text);
                if (sym == NULL) {
                    const wasmicc_cx_type *owner = NULL;
                    wasmicc_cx_access comb_acc = WASMICC_CXACC_PUBLIC;
                    const wasmicc_cx_member *cm = find_member_in_hierarchy(
                        p->cur_class, t->text, -1, &owner, &comb_acc);
                    if (cm != NULL) {
                        if (cm->kind == WASMICC_CXMEM_FIELD && p->cur_this_sym != NULL) {
                            wasmicc_cx_expr *th = alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                            wasmicc_cx_expr *base_obj;
                            wasmicc_cx_expr *me = alloc_expr(p, WASMICC_CXEXPR_MEMBER, t->span);
                            int same_cls;
                            check_member_access_combined(p, owner, cm, comb_acc, t->span);
                            th->as.ident.sym = p->cur_this_sym;
                            th->type = p->cur_this_sym->type;
                            base_obj = step_to_owner_expr(p, th, 1, p->cur_class, owner, t->span);
                            same_cls = (base_obj == th);
                            me->as.member.base = base_obj;
                            me->as.member.field_name = cm->name;
                            me->as.member.field = wasmicc_c_type_find_field(owner->c_type, cm->name);
                            me->as.member.is_arrow = same_cls ? 1 : 0;
                            me->type = cm->type;
                            if (wasmicc_cx_type_is_ref(cm->type)) {
                                wasmicc_cx_expr *d = alloc_expr(p, WASMICC_CXEXPR_UNARY, t->span);
                                d->as.unary.op = WASMICC_CUNOP_DEREF;
                                d->as.unary.operand = me;
                                d->type = cm->type->pointee;
                                return d;
                            }
                            return me;
                        }
                        if (cm->kind == WASMICC_CXMEM_STATIC_VAR && cm->sym != NULL) {
                            check_member_access_combined(p, owner, cm, comb_acc, t->span);
                            sym = cm->sym;
                        } else if (cm->kind == WASMICC_CXMEM_METHOD && cm->sym != NULL &&
                                   p->cur_class->cls != NULL && (cm->is_static || p->cur_this_sym != NULL)) {
                            wasmicc_cx_sym **mc = NULL;
                            size_t mcnt = 0u, mcap = 0u;
                            collect_hierarchy_methods(p->cur_class, t->text, &mc, &mcnt, &mcap, p->arena);
                            if (mcnt > 0u) {
                                wasmicc_cx_expr *th = NULL;
                                wasmicc_cx_expr *oe = alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, t->span);
                                if (p->cur_this_sym != NULL) {
                                    th = alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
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
                        const wasmicc_cx_member *tm = find_class_member(p->cur_class, "__this", WASMICC_CXMEM_FIELD);
                        const wasmicc_cx_member *sm = tm != NULL ? NULL : find_class_member(p->cur_class, "__self", WASMICC_CXMEM_FIELD);
                        const wasmicc_cx_type *outer_rec = NULL;
                        wasmicc_cx_expr *outer_ptr = NULL;
                        if (tm != NULL && tm->type != NULL && tm->type->kind == WASMICC_CX_PTR) {
                            outer_rec = tm->type->pointee;
                            wasmicc_cx_expr *th = alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                            wasmicc_cx_expr *me = alloc_expr(p, WASMICC_CXEXPR_MEMBER, t->span);
                            th->as.ident.sym = p->cur_this_sym; th->type = p->cur_this_sym->type;
                            me->as.member.base = th; me->as.member.field_name = tm->name;
                            me->as.member.field = wasmicc_c_type_find_field(p->cur_class->c_type, tm->name);
                            me->as.member.is_arrow = 1; me->type = tm->type;
                            outer_ptr = me;
                        } else if (sm != NULL) {
                            outer_rec = sm->type;
                            wasmicc_cx_expr *th = alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                            wasmicc_cx_expr *me = alloc_expr(p, WASMICC_CXEXPR_MEMBER, t->span);
                            th->as.ident.sym = p->cur_this_sym; th->type = p->cur_this_sym->type;
                            me->as.member.base = th; me->as.member.field_name = sm->name;
                            me->as.member.field = wasmicc_c_type_find_field(p->cur_class->c_type, sm->name);
                            me->as.member.is_arrow = 1; me->type = sm->type;
                            outer_ptr = make_addr_of(p, me, t->span);
                        }
                        if (outer_rec != NULL && outer_ptr != NULL) {
                            const wasmicc_cx_type *o_owner = NULL;
                            const wasmicc_cx_member *om = find_member_in_hierarchy(outer_rec, t->text, -1, &o_owner, NULL);
                            if (om != NULL && om->kind == WASMICC_CXMEM_FIELD) {
                                wasmicc_cx_expr *base_obj = step_to_owner_expr(p, outer_ptr, 1, outer_rec, o_owner, t->span);
                                wasmicc_cx_expr *fme = alloc_expr(p, WASMICC_CXEXPR_MEMBER, t->span);
                                fme->as.member.base = base_obj; fme->as.member.field_name = om->name;
                                fme->as.member.field = wasmicc_c_type_find_field(o_owner->c_type, om->name);
                                fme->as.member.is_arrow = (base_obj == outer_ptr) ? 1 : 0;
                                fme->type = om->type;
                                return fme;
                            }
                            if (om != NULL && om->kind == WASMICC_CXMEM_METHOD) {
                                wasmicc_cx_sym **mc = NULL;
                                size_t mcnt = 0u, mcap = 0u;
                                collect_hierarchy_methods(outer_rec, t->text, &mc, &mcnt, &mcap, p->arena);
                                if (mcnt > 0u) {
                                    wasmicc_cx_expr *oe = alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, t->span);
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
            if (sym == NULL) sym = lookup_sym(p, t->text);
            if ((sym != NULL && sym->kind == WASMICC_CXSYM_FUNC) ||
                (sym == NULL && lookup_template(p, t->text) != NULL)) {
                wasmicc_cx_sym **cands = NULL;
                size_t cnt = 0u, cap = 0u;
                wasmicc_cx_expr *oe = alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, t->span);
                cx_template_def *ftd = lookup_template(p, t->text);
                collect_lexical_cands(p, t->text, &cands, &cnt, &cap);
                if (sym != NULL && sym->kind == WASMICC_CXSYM_FUNC && cnt == 0u) {
                    add_cand_sym(&cands, &cnt, &cap, p->arena, sym);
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
                if (at_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
                    /* Defer undeclared error until ADL is checked in call parsing */
                    wasmicc_cx_expr *oe = alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, t->span);
                    oe->as.overload_set.fn_name = t->text;
                    return oe;
                }
                {
                    const char *sug = find_similar_sym(p, t->text);
                    error_always(p, t->span, "use of undeclared identifier", sug);
                    sym = insert_sym_in(p, p->global_scope, t->text, wasmicc_cx_type_prim(WASMICC_CX_INT),
                                        WASMICC_CXSYM_GLOBAL, t->span);
                }
            }
            if (sym != NULL && sym->kind == WASMICC_CXSYM_TYPEDEF &&
                (at_punct(p, WASMICC_CPPPUNCT_LPAREN) || at_punct(p, WASMICC_CPPPUNCT_LBRACE))) {
                return parse_temp_or_cast(p, sym->type, t->span);
            }
            if (sym != NULL && sym->kind == WASMICC_CXSYM_ENUM_CONST && !sym->is_tparam_nontype) {
                wasmicc_cx_expr *e = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
                e->as.int_lit.val = sym->enum_val;
                e->type = sym->type;
                return e;
            }
            {
                wasmicc_cx_expr *e = alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                e->as.ident.sym = sym;
                e->type = sym != NULL ? sym->type : wasmicc_cx_type_prim(WASMICC_CX_INT);
                if (sym != NULL && sym->type != NULL && wasmicc_cx_type_is_ref(sym->type)) {
                    wasmicc_cx_expr *d = alloc_expr(p, WASMICC_CXEXPR_UNARY, t->span);
                    d->as.unary.op = WASMICC_CUNOP_DEREF;
                    d->as.unary.operand = e;
                    d->type = sym->type->pointee;
                    return d;
                }
                return e;
            }
        }
    }

    if (match_punct(p, WASMICC_CPPPUNCT_LBRACKET)) {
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

        while (!at_eof(p) && !at_punct(p, WASMICC_CPPPUNCT_RBRACKET)) {
            if (match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
                cap_def = 1;
            } else if (match_punct(p, WASMICC_CPPPUNCT_AMP)) {
                if (peek(p)->kind == WASMICC_TOK_IDENT && cap_cnt < 64u) {
                    const char *cn = advance(p)->text;
                    memset(&caps[cap_cnt], 0, sizeof(caps[cap_cnt]));
                    caps[cap_cnt].name = cn;
                    caps[cap_cnt].field_name = cn;
                    caps[cap_cnt].is_ref = 1;
                    if (match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
                        caps[cap_cnt].init_expr = parse_assign(p);
                        if (caps[cap_cnt].init_expr != NULL && caps[cap_cnt].init_expr->type != NULL) {
                            caps[cap_cnt].field_ty = wasmicc_cx_type_strip_ref(caps[cap_cnt].init_expr->type);
                        }
                    } else {
                        caps[cap_cnt].outer_sym = lookup_sym(p, cn);
                        if (caps[cap_cnt].outer_sym != NULL && caps[cap_cnt].outer_sym->type != NULL) {
                            caps[cap_cnt].field_ty = wasmicc_cx_type_strip_ref(caps[cap_cnt].outer_sym->type);
                        }
                    }
                    cap_cnt++;
                } else {
                    cap_def = 2;
                }
            } else if (match_kw(p, WASMICC_CPPKW_THIS)) {
                if (cap_cnt < 64u && p->cur_this_sym != NULL) {
                    memset(&caps[cap_cnt], 0, sizeof(caps[cap_cnt]));
                    caps[cap_cnt].is_this = 1;
                    caps[cap_cnt].name = "__this";
                    caps[cap_cnt].field_name = "__this";
                    caps[cap_cnt].field_ty = p->cur_this_sym->type;
                    cap_cnt++;
                }
            } else if (match_punct(p, WASMICC_CPPPUNCT_STAR) && match_kw(p, WASMICC_CPPKW_THIS)) {
                if (cap_cnt < 64u && p->cur_class != NULL) {
                    memset(&caps[cap_cnt], 0, sizeof(caps[cap_cnt]));
                    caps[cap_cnt].is_star_this = 1;
                    caps[cap_cnt].name = "__self";
                    caps[cap_cnt].field_name = "__self";
                    caps[cap_cnt].field_ty = wasmicc_cx_type_unqual(p->arena, p->cur_class);
                    cap_cnt++;
                }
            } else if (peek(p)->kind == WASMICC_TOK_IDENT && cap_cnt < 64u) {
                const char *cn = advance(p)->text;
                memset(&caps[cap_cnt], 0, sizeof(caps[cap_cnt]));
                caps[cap_cnt].name = cn;
                caps[cap_cnt].field_name = cn;
                if (match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
                    caps[cap_cnt].init_expr = cx_decay(p, parse_assign(p));
                    if (caps[cap_cnt].init_expr != NULL && caps[cap_cnt].init_expr->type != NULL) {
                        caps[cap_cnt].field_ty = wasmicc_cx_type_unqual(p->arena, caps[cap_cnt].init_expr->type);
                    }
                } else {
                    caps[cap_cnt].outer_sym = lookup_sym(p, cn);
                    if (caps[cap_cnt].outer_sym != NULL && caps[cap_cnt].outer_sym->type != NULL) {
                        caps[cap_cnt].field_ty = wasmicc_cx_type_unqual(
                            p->arena, wasmicc_cx_type_strip_ref(caps[cap_cnt].outer_sym->type));
                    }
                }
                cap_cnt++;
            } else {
                advance(p);
            }
            if (!match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
        }
        expect_punct(p, WASMICC_CPPPUNCT_RBRACKET, "expected ']' closing lambda captures", "insert ']'");

        if (at_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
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
                skip_balanced_parens(p);
            } else {
                advance(p); /* '(' */
                while (!at_eof(p) && !at_punct(p, WASMICC_CPPPUNCT_RPAREN)) {
                    cx_decl_specs pds;
                    cx_declarator pdecl;
                    const wasmicc_cx_type *pty;
                    wasmicc_cx_expr *darg = NULL;
                    if (match_punct(p, WASMICC_CPPPUNCT_ELLIPSIS)) { is_var = 1; break; }
                    parse_decl_specs(p, &pds);
                    pty = parse_declarator(p, pds.type, 1, &pdecl);
                    if (pty != NULL && pty->kind == WASMICC_CX_ARRAY) pty = wasmicc_cx_type_ptr(p->arena, pty->elem);
                    else if (pty != NULL && pty->kind == WASMICC_CX_FUNC) pty = wasmicc_cx_type_ptr(p->arena, pty);
                    if (match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) darg = parse_assign(p);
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
                    if (!match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
                }
                expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            }
        }
        is_mutable = match_kw(p, WASMICC_CPPKW_MUTABLE);
        if (match_kw(p, WASMICC_CPPKW_NOEXCEPT)) {
            if (at_punct(p, WASMICC_CPPPUNCT_LPAREN)) skip_balanced_parens(p);
        }
        if (auto_cnt > 0u) {
            while (!at_eof(p) && !at_punct(p, WASMICC_CPPPUNCT_LBRACE)) advance(p);
        } else if (match_punct(p, WASMICC_CPPPUNCT_ARROW)) {
            ret_ty = parse_typename(p);
            has_ret = 1;
        }
        skip_braced_range(p, &bs, &be);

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
                            os = lookup_sym_in(sc_it, bt->text);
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
                                   find_member_in_hierarchy(p->cur_class, bt->text, -1, NULL, NULL) != NULL) {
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

        lam_tag = fmt_temp_name(p, "__lambda_", p->temp_counter++);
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
                wasmicc_cx_member *fm = add_class_member(p, closure_ty->cls);
                if (caps[ci_k].is_ref) ft = wasmicc_cx_type_lref(p->arena, ft);
                c_fields[ci_k].name = caps[ci_k].field_name;
                c_fields[ci_k].type = ft->c_type != NULL ? ft->c_type : wasmicc_c_type_prim(WASMICC_CTYPE_INT);
                f_cx[ci_k] = ft;
                fm->kind = WASMICC_CXMEM_FIELD; fm->access = WASMICC_CXACC_PUBLIC;
                fm->name = caps[ci_k].field_name; fm->type = ft;
            }
        }
        wasmicc_cx_type_layout_record(p->arena, closure_ty, c_fields, f_cx, cap_cnt);
        ensure_implicit_dtor(p, closure_ty, t->span);
        ensure_implicit_ctor(p, closure_ty, t->span);
        ensure_implicit_special_members(p, closure_ty, t->span);
        populate_implicit_dtor_body(p, closure_ty, t->span);

        if (auto_cnt > 0u) {
            cx_template_def *mtd = (cx_template_def *)wasmicc_arena_calloc(p->arena, 1u, sizeof(cx_template_def));
            cx_tparam *tps = (cx_tparam *)wasmicc_arena_calloc(p->arena, auto_cnt, sizeof(cx_tparam));
            size_t ai;
            wasmicc_cx_member *cm;
            for (ai = 0u; ai < auto_cnt; ++ai) {
                tps[ai].kind = CXTP_TYPE;
                tps[ai].name = fmt_temp_name(p, "_T", (uint32_t)ai);
            }
            mtd->kind = CXTMPL_FUNC; mtd->name = "operator()"; mtd->params = tps; mtd->param_count = auto_cnt;
            mtd->def_ns = p->cur_ns; mtd->def_scope = p->scope; mtd->enclosing_class = closure_ty;
            mtd->decl_start = params_lparen; mtd->spec_start = bs; mtd->spec_end = be; mtd->has_body = 1;
            mtd->is_generic_lambda = 1; mtd->lambda_is_const = !is_mutable; mtd->span = t->span;
            cm = add_class_member(p, closure_ty->cls);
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
            cm = add_class_member(p, closure_ty->cls);
            cm->kind = WASMICC_CXMEM_METHOD; cm->access = WASMICC_CXACC_PUBLIC;
            cm->name = "operator()"; cm->type = u_fty; cm->sym = msym;
            cm->is_const_method = is_cm; cm->is_auto_ret = !has_ret;
            cm->body_start = bs; cm->body_end = be;
            cm->param_names = pnames; cm->param_count = pcnt;
            parse_method_body(p, closure_ty, cm);
        }

        {
            wasmicc_cx_sym *lsym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
            wasmicc_cx_stmt *lvd = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, t->span);
            wasmicc_cx_expr *lid = alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
            wasmicc_cx_expr *il = alloc_expr(p, WASMICC_CXEXPR_INIT_LIST, t->span);
            wasmicc_cx_stmt *se_arr[1];
            wasmicc_cx_expr *se;
            lsym->name = fmt_temp_name(p, "_lam", p->temp_counter++);
            lsym->mangled_name = lsym->name; lsym->type = closure_ty; lsym->kind = WASMICC_CXSYM_LOCAL;
            if (cap_cnt > 0u) {
                wasmicc_cx_init_item *items = (wasmicc_cx_init_item *)wasmicc_arena_calloc(
                    p->arena, cap_cnt, sizeof(wasmicc_cx_init_item));
                for (ci_k = 0u; ci_k < cap_cnt; ++ci_k) {
                    wasmicc_cx_expr *val = NULL;
                    if (caps[ci_k].is_this && p->cur_this_sym != NULL) {
                        val = alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                        val->as.ident.sym = p->cur_this_sym; val->type = p->cur_this_sym->type;
                    } else if (caps[ci_k].is_star_this && p->cur_this_sym != NULL) {
                        wasmicc_cx_expr *th = alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                        th->as.ident.sym = p->cur_this_sym; th->type = p->cur_this_sym->type;
                        val = alloc_expr(p, WASMICC_CXEXPR_UNARY, t->span);
                        val->as.unary.op = WASMICC_CUNOP_DEREF; val->as.unary.operand = th;
                        val->type = caps[ci_k].field_ty;
                    } else if (caps[ci_k].init_expr != NULL) {
                        val = caps[ci_k].is_ref
                            ? bind_ref_arg(p, f_cx[ci_k], caps[ci_k].init_expr, t->span)
                            : caps[ci_k].init_expr;
                    } else if (caps[ci_k].outer_sym != NULL) {
                        wasmicc_cx_expr *oid = alloc_expr(p, WASMICC_CXEXPR_IDENT, t->span);
                        oid->as.ident.sym = caps[ci_k].outer_sym;
                        oid->type = caps[ci_k].outer_sym->type;
                        if (caps[ci_k].outer_sym->type != NULL && wasmicc_cx_type_is_ref(caps[ci_k].outer_sym->type)) {
                            wasmicc_cx_expr *d = alloc_expr(p, WASMICC_CXEXPR_UNARY, t->span);
                            d->as.unary.op = WASMICC_CUNOP_DEREF; d->as.unary.operand = oid;
                            d->type = caps[ci_k].outer_sym->type->pointee;
                            oid = d;
                        }
                        val = caps[ci_k].is_ref ? bind_ref_arg(p, f_cx[ci_k], oid, t->span) : oid;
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
            se = alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, t->span);
            se->as.stmt_expr.stmts = (wasmicc_cx_stmt **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_stmt *));
            se->as.stmt_expr.stmts[0] = se_arr[0];
            se->as.stmt_expr.count = 1u;
            se->as.stmt_expr.value = lid;
            se->type = closure_ty;
            return se;
        }
    }

    error_at(p, t->span, "expected expression", NULL);
    return alloc_expr(p, WASMICC_CXEXPR_INT_LIT, t->span);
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
    th_sym->name = fmt_temp_name(p, "_mthis", p->temp_counter++);
    th_sym->mangled_name = th_sym->name;
    th_sym->type = this_pt;
    th_sym->kind = WASMICC_CXSYM_LOCAL;
    vd_th = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
    vd_th->as.var_decl.sym = th_sym;
    vd_th->as.var_decl.init = make_cast(p, this_pt, obj_ptr, sp);

    mp_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    mp_sym->name = fmt_temp_name(p, "_mpf", p->temp_counter++);
    mp_sym->mangled_name = mp_sym->name;
    mp_sym->type = ul;
    mp_sym->kind = WASMICC_CXSYM_LOCAL;
    vd_mp = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
    vd_mp->as.var_decl.sym = mp_sym;
    vd_mp->as.var_decl.init = make_cast(p, ul, memptr_expr, sp);

    th_id = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    th_id->as.ident.sym = th_sym; th_id->type = this_pt;
    mp_id = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    mp_id->as.ident.sym = mp_sym; mp_id->type = ul;
    one = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
    one->as.int_lit.val = 1; one->type = ul;
    is_virt = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
    is_virt->as.binary.op = WASMICC_CBIN_BITAND; is_virt->as.binary.lhs = mp_id; is_virt->as.binary.rhs = one;
    is_virt->type = ul;
    vslot_e = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
    vslot_e->as.binary.op = WASMICC_CBIN_SHR; vslot_e->as.binary.lhs = mp_id; vslot_e->as.binary.rhs = one;
    vslot_e->type = ul;
    vptr_d = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
    vptr_d->as.unary.op = WASMICC_CUNOP_DEREF;
    vptr_d->as.unary.operand = make_cast(p, vppp, th_id, sp);
    vptr_d->type = vpp;
    vfn_raw = alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
    vfn_raw->as.index_op.base = vptr_d; vfn_raw->as.index_op.index = vslot_e; vfn_raw->type = vp;
    vfn = alloc_expr(p, WASMICC_CXEXPR_CAST, sp);
    vfn->as.cast.target_type = c_fpt; vfn->as.cast.expr = vfn_raw; vfn->type = c_fpt;
    nfn = alloc_expr(p, WASMICC_CXEXPR_CAST, sp);
    nfn->as.cast.target_type = c_fpt; nfn->as.cast.expr = vslot_e; nfn->type = c_fpt;
    fn_sel = alloc_expr(p, WASMICC_CXEXPR_TERNARY, sp);
    fn_sel->as.ternary.cond = is_virt; fn_sel->as.ternary.then_expr = vfn; fn_sel->as.ternary.else_expr = nfn;
    fn_sel->type = c_fpt;

    cargs = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, (acnt + 1u) * sizeof(wasmicc_cx_expr *));
    cargs[0] = th_id;
    for (k = 0u; k < acnt; ++k) {
        const wasmicc_cx_type *pt = (fty != NULL && fty->kind == WASMICC_CX_FUNC && k < fty->param_count)
            ? fty->params[k] : NULL;
        if (pt != NULL && wasmicc_cx_type_is_ref(pt)) {
            cargs[k + 1u] = bind_ref_arg(p, pt, raw_args[k], raw_args[k]->span);
        } else {
            wasmicc_cx_expr *a = pt != NULL ? coerce_for_target(p, pt, raw_args[k], raw_args[k]->span) : raw_args[k];
            cargs[k + 1u] = cx_decay(p, a);
        }
    }
    call = alloc_expr(p, WASMICC_CXEXPR_CALL, sp);
    call->as.call.callee = fn_sel;
    call->as.call.args = cargs;
    call->as.call.arg_count = acnt + 1u;
    call->type = c_fty->ret;

    bstmts = (wasmicc_cx_stmt **)wasmicc_arena_alloc(p->arena, 2u * sizeof(wasmicc_cx_stmt *));
    bstmts[0] = vd_th;
    bstmts[1] = vd_mp;
    se = alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
    se->as.stmt_expr.stmts = bstmts; se->as.stmt_expr.count = 2u; se->as.stmt_expr.value = call;
    se->type = call->type;
    if (se->type != NULL && wasmicc_cx_type_is_ref(se->type)) {
        wasmicc_cx_expr *d = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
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
    while (!at_eof(p) && !at_punct(p, close_p)) {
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
            if (find_pack_len_in_range(p, arg_start, a_ell_pos, &n)) {
                for (ei = 0u; ei < n; ++ei) {
                    wasmicc_cx_expr *er;
                    p->pos = arg_start;
                    p->count = a_ell_pos;
                    p->pack_elem_cursor = (int)ei;
                    er = parse_assign(p);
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
                if (!match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
                continue;
            }
        }
        if (match_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
            wasmicc_cx_expr **elems = NULL;
            size_t ecnt = 0u, ecap = 0u;
            wasmicc_span bsp = peek_n(p, -1)->span;
            while (!at_eof(p) && !at_punct(p, WASMICC_CPPPUNCT_RBRACE)) {
                wasmicc_cx_expr *el = parse_assign(p);
                if (ecnt == ecap) {
                    size_t nc = ecap == 0u ? 4u : ecap * 2u;
                    wasmicc_cx_expr **ne = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_expr *));
                    if (ecnt > 0u) memcpy(ne, elems, ecnt * sizeof(wasmicc_cx_expr *));
                    elems = ne; ecap = nc;
                }
                elems[ecnt++] = el;
                if (!match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
            }
            expect_punct(p, WASMICC_CPPPUNCT_RBRACE, "expected '}'", "insert '}'");
            ra = alloc_expr(p, WASMICC_CXEXPR_BRACED_INIT, bsp);
            ra->as.braced_init.elems = elems;
            ra->as.braced_init.elem_count = ecnt;
        } else {
            ra = parse_assign(p);
        }
        if (acnt == acap) {
            size_t nc = acap == 0u ? 8u : acap * 2u;
            wasmicc_cx_expr **na = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_expr *));
            if (acnt > 0u) memcpy(na, raw_args, acnt * sizeof(wasmicc_cx_expr *));
            raw_args = na; acap = nc;
        }
        raw_args[acnt++] = ra;
        if (!match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
    }
    expect_punct(p, close_p,
                 close_p == WASMICC_CPPPUNCT_RBRACE ? "expected '}'" : "expected ')'",
                 close_p == WASMICC_CPPPUNCT_RBRACE ? "insert '}'" : "insert ')'");
    *out_args = raw_args;
    *out_cnt = acnt;
}

static wasmicc_cx_expr *parse_postfix(cx_parser *p)
{
    wasmicc_cx_expr *e = parse_primary(p);
    for (;;) {
        wasmicc_span sp = peek(p)->span;
        if (match_punct(p, WASMICC_CPPPUNCT_LBRACKET)) {
            wasmicc_cx_expr *idx = parse_expr(p);
            expect_punct(p, WASMICC_CPPPUNCT_RBRACKET, "expected ']'", "insert ']'");
            if (e->type != NULL && (e->type->kind == WASMICC_CX_STRUCT || e->type->kind == WASMICC_CX_UNION)) {
                wasmicc_cx_expr *op_args[2] = { e, idx };
                wasmicc_cx_expr *res = try_overloaded_op(p, "operator[]", op_args, 2u, sp);
                if (res != NULL) { e = res; continue; }
            }
            {
                wasmicc_cx_expr *n = alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
                const wasmicc_cx_type *bt = wasmicc_cx_type_decay(p->arena, e->type);
                n->as.index_op.base = e;
                n->as.index_op.index = idx;
                n->type = (bt != NULL && bt->kind == WASMICC_CX_PTR && bt->pointee != NULL)
                    ? bt->pointee : wasmicc_cx_type_prim(WASMICC_CX_INT);
                e = n;
            }
        } else if (match_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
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
                            collect_adl_cands_for_type(p, raw_args[k]->type, e->as.overload_set.fn_name, &cands, &cnt, &cap);
                        }
                    }
                    if (cnt == 0u && e->as.overload_set.tmpl_cands == NULL) {
                        const char *sug = find_similar_sym(p, e->as.overload_set.fn_name);
                        error_always(p, e->span, "use of undeclared identifier", sug);
                        e = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                        continue;
                    }
                    e = resolve_and_build_call_tmpl(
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
                    wasmicc_cx_expr *res = try_overloaded_op(p, "operator()", op_args, acnt + 1u, sp);
                    if (res != NULL) { e = res; continue; }
                }
            }

            {
                const wasmicc_cx_type *fty = e->type;
                wasmicc_cx_expr *n = alloc_expr(p, WASMICC_CXEXPR_CALL, sp);
                wasmicc_cx_expr **args = acnt > 0u
                    ? (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, acnt * sizeof(wasmicc_cx_expr *)) : NULL;
                size_t k;
                if (fty != NULL && fty->kind == WASMICC_CX_PTR) fty = fty->pointee;
                for (k = 0u; k < acnt; ++k) {
                    if (fty != NULL && fty->kind == WASMICC_CX_FUNC && k < fty->param_count &&
                        fty->params[k] != NULL && wasmicc_cx_type_is_ref(fty->params[k])) {
                        args[k] = bind_ref_arg(p, fty->params[k], raw_args[k], raw_args[k]->span);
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
                    wasmicc_cx_expr *d = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
                    d->as.unary.op = WASMICC_CUNOP_DEREF;
                    d->as.unary.operand = n;
                    d->type = n->type->pointee;
                    if (n->type->kind == WASMICC_CX_RREF) d->is_xvalue = 1;
                    e = d;
                } else {
                    e = n;
                }
            }
        } else if (match_punct(p, WASMICC_CPPPUNCT_DOT) || match_punct(p, WASMICC_CPPPUNCT_ARROW)) {
            int is_arrow = (peek_n(p, -1)->subkind == WASMICC_CPPPUNCT_ARROW);
            const wasmicc_tok *mt;
            const wasmicc_cx_type *rec, *urec = NULL, *qual_rec = NULL;
            const wasmicc_cx_type *ft = NULL;
            const wasmicc_c_field *cf = NULL;
            const wasmicc_cx_member *cm = NULL;
            int is_qual = 0;
            wasmicc_cx_expr *n = alloc_expr(p, WASMICC_CXEXPR_MEMBER, sp);
            if (is_arrow && e->type != NULL &&
                (e->type->kind == WASMICC_CX_STRUCT || e->type->kind == WASMICC_CX_UNION)) {
                wasmicc_cx_expr *res = try_overloaded_op(p, "operator->", &e, 1u, sp);
                if (res != NULL) e = res;
            }
            rec = e->type;
            if (is_arrow && rec != NULL) {
                rec = wasmicc_cx_type_decay(p->arena, rec);
                if (rec->kind == WASMICC_CX_PTR) rec = rec->pointee;
            }
            if (rec != NULL) urec = (rec->unqual_self != NULL) ? rec->unqual_self : rec;
            if (urec != NULL && urec->cls != NULL &&
                peek(p)->kind == WASMICC_TOK_IDENT &&
                peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_COLONCOLON) {
                const wasmicc_cx_type *bt = lookup_tag(p, peek(p)->text);
                if (bt != NULL && bt->cls != NULL && cx_is_derived(urec, bt)) {
                    is_qual = 1;
                    qual_rec = bt;
                    advance(p); /* Base */
                    advance(p); /* :: */
                }
            }
            mt = peek(p);
            if (match_punct(p, WASMICC_CPPPUNCT_TILDE)) {
                const wasmicc_cx_type *drec = is_qual ? qual_rec : urec;
                wasmicc_cx_expr *this_arg = is_arrow ? cx_decay(p, e) : make_addr_of(p, e, sp);
                if (peek(p)->kind == WASMICC_TOK_IDENT) advance(p);
                expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
                if (at_kw(p, WASMICC_CPPKW_VOID)) advance(p);
                expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
                if (is_qual && drec != NULL && urec != NULL && urec != drec) {
                    uint32_t off = compute_base_offset(urec, drec);
                    if (off != 0u) {
                        this_arg = adjust_ptr_offset(p, this_arg, wasmicc_cx_type_ptr(p->arena, drec), (int32_t)off, sp);
                    }
                }
                if (drec != NULL && drec->cls != NULL && drec->cls->dtor_sym != NULL) {
                    wasmicc_cx_expr **da = (wasmicc_cx_expr **)wasmicc_arena_alloc(
                        p->arena, sizeof(wasmicc_cx_expr *));
                    da[0] = this_arg;
                    if (!is_qual && drec->cls->dtor_sym->is_virtual && drec->cls->dtor_sym->vslot >= 0) {
                        e = emit_virtual_call_expr(
                            p, drec->cls->dtor_sym->vslot, drec->cls->dtor_sym->type, da, 1u, sp);
                    } else {
                        e = make_call_expr(p, drec->cls->dtor_sym, da, 1u, sp);
                    }
                } else {
                    wasmicc_cx_expr *v = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                    v->type = wasmicc_cx_type_prim(WASMICC_CX_VOID);
                    e = v;
                }
                continue;
            }
            if (mt->kind == WASMICC_TOK_KEYWORD && mt->subkind == WASMICC_CPPKW_TEMPLATE) {
                advance(p);
                mt = peek(p);
            }
            if (mt->kind == WASMICC_TOK_IDENT ||
                (mt->kind == WASMICC_TOK_KEYWORD && mt->subkind == WASMICC_CPPKW_OPERATOR)) {
                const char *mname = NULL;
                wasmicc_span msp = mt->span;
                const wasmicc_cx_type *lrec = is_qual ? qual_rec : urec;
                const wasmicc_cx_type *owner = lrec;
                wasmicc_cx_access comb_acc = WASMICC_CXACC_PUBLIC;
                if (match_kw(p, WASMICC_CPPKW_OPERATOR)) {
                    mname = parse_operator_name(p);
                } else {
                    mname = advance(p)->text;
                }
                if (lrec != NULL) {
                    if (lrec->cls != NULL) {
                        cm = find_member_in_hierarchy(lrec, mname, -1, &owner, &comb_acc);
                        if (cm != NULL && cm->kind == WASMICC_CXMEM_TEMPLATE && cm->tmpl_def != NULL) {
                            cx_template_def *mtd = (cx_template_def *)cm->tmpl_def;
                            wasmicc_cx_targ_desc *ea = NULL;
                            size_t ecnt = 0u;
                            wasmicc_cx_expr *oe = alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, msp);
                            wasmicc_cx_expr *bthis = is_arrow ? cx_decay(p, e)
                                : (is_lvalue_expr(e) ? make_addr_of(p, e, sp)
                                   : bind_ref_arg(p, wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_qual(p->arena, urec, 1, 0)), e, sp));
                            check_member_access_combined(p, owner, cm, comb_acc, msp);
                            if (at_punct(p, WASMICC_CPPPUNCT_LT)) {
                                parse_tmpl_arg_list(p, mtd->next_overload == NULL ? mtd : NULL, &ea, &ecnt, msp);
                            }
                            oe->as.overload_set.tmpl_cands = mtd;
                            oe->as.overload_set.explicit_targs = ea;
                            oe->as.overload_set.explicit_targ_count = ecnt;
                            oe->as.overload_set.obj_type = is_qual ? lrec : rec;
                            oe->as.overload_set.obj_is_lval = is_arrow || is_lvalue_expr(e);
                            oe->as.overload_set.is_qualified = is_qual;
                            oe->as.overload_set.bound_this = bthis;
                            oe->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                            e = oe;
                            continue;
                        }
                        if (cm != NULL) {
                            check_member_access_combined(p, owner, cm, comb_acc, msp);
                            if (cm->kind == WASMICC_CXMEM_STATIC_VAR && cm->sym != NULL) {
                                wasmicc_cx_expr *si = alloc_expr(p, WASMICC_CXEXPR_IDENT, msp);
                                si->as.ident.sym = cm->sym;
                                si->type = cm->sym->type;
                                e = si;
                                continue;
                            }
                            if (cm->kind == WASMICC_CXMEM_METHOD && cm->sym != NULL) {
                                wasmicc_cx_sym **mc = NULL;
                                size_t mcnt = 0u, mcap = 0u;
                                collect_hierarchy_methods(lrec, mname, &mc, &mcnt, &mcap, p->arena);
                                if (cm->is_static && mcnt == 1u) {
                                    wasmicc_cx_expr *si = alloc_expr(p, WASMICC_CXEXPR_IDENT, msp);
                                    si->as.ident.sym = cm->sym;
                                    si->type = cm->sym->type;
                                    e = si;
                                    continue;
                                }
                                {
                                    wasmicc_cx_expr *oe = alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, msp);
                                    wasmicc_cx_expr *bthis = cm->is_static ? NULL
                                        : (is_arrow ? cx_decay(p, e)
                                           : (is_lvalue_expr(e) ? make_addr_of(p, e, sp)
                                              : bind_ref_arg(p, wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_qual(p->arena, urec, 1, 0)), e, sp)));
                                    if (is_qual && bthis != NULL && urec != lrec) {
                                        uint32_t off = compute_base_offset(urec, lrec);
                                        if (off != 0u) {
                                            bthis = adjust_ptr_offset(p, bthis, wasmicc_cx_type_ptr(p->arena, lrec), (int32_t)off, sp);
                                        }
                                    }
                                    oe->as.overload_set.syms = mc;
                                    oe->as.overload_set.count = mcnt;
                                    oe->as.overload_set.obj_type = is_qual ? lrec : rec;
                                    oe->as.overload_set.obj_is_lval = is_arrow || is_lvalue_expr(e);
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
                        wasmicc_cx_expr *stepped = step_to_owner_expr(p, e, is_arrow, rec, owner, msp);
                        int still_arrow = (stepped == e) ? is_arrow : 0;
                        cf = wasmicc_c_type_find_field(owner->c_type, mname);
                        ft = wasmicc_cx_find_field_type(owner, mname);
                        if (ft == NULL) error_always(p, msp, "no member with that name", NULL);
                        n->as.member.field_name = mname;
                        n->as.member.base = stepped;
                        n->as.member.field = cf;
                        n->as.member.is_arrow = still_arrow;
                        n->type = ft != NULL ? ft : wasmicc_cx_type_prim(WASMICC_CX_INT);
                        if (wasmicc_cx_type_is_ref(n->type)) {
                            wasmicc_cx_expr *d = alloc_expr(p, WASMICC_CXEXPR_UNARY, msp);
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
                if (ft == NULL) error_always(p, msp, "no member with that name", NULL);
                n->as.member.field_name = mname;
            } else {
                error_at(p, mt->span, "expected member name", NULL);
            }
            n->as.member.base = e;
            n->as.member.field = cf;
            n->as.member.is_arrow = is_arrow;
            n->type = ft != NULL ? ft : wasmicc_cx_type_prim(WASMICC_CX_INT);
            if (wasmicc_cx_type_is_ref(n->type)) {
                wasmicc_cx_expr *d = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
                d->as.unary.op = WASMICC_CUNOP_DEREF;
                d->as.unary.operand = n;
                d->type = n->type->pointee;
                e = d;
            } else {
                e = n;
            }
        } else if (match_punct(p, WASMICC_CPPPUNCT_INC) || match_punct(p, WASMICC_CPPPUNCT_DEC)) {
            int is_inc = (peek_n(p, -1)->subkind == WASMICC_CPPPUNCT_INC);
            if (e->type != NULL && (e->type->kind == WASMICC_CX_STRUCT || e->type->kind == WASMICC_CX_UNION)) {
                wasmicc_cx_expr *dummy = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                wasmicc_cx_expr *op_args[2];
                wasmicc_cx_expr *res;
                dummy->as.int_lit.val = 0;
                dummy->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                op_args[0] = e;
                op_args[1] = dummy;
                res = try_overloaded_op(p, is_inc ? "operator++" : "operator--", op_args, 2u, sp);
                if (res != NULL) { e = res; continue; }
            }
            {
                wasmicc_cx_expr *n = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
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

static wasmicc_cx_expr *parse_cast(cx_parser *p);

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

    if (at_punct(p, WASMICC_CPPPUNCT_LPAREN) && !is_type_start_at(p, 1u)) {
        advance(p);
        place = cx_decay(p, parse_expr(p));
        expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')' after placement argument", "insert ')'");
    }
    if (match_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
        ety = parse_typename(p);
        expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
    } else {
        parse_decl_specs(p, &nds);
        ety = nds.type;
        while (match_punct(p, WASMICC_CPPPUNCT_STAR)) {
            ety = wasmicc_cx_type_ptr(p->arena, ety);
        }
    }
    ptr_ty = wasmicc_cx_type_ptr(p->arena, ety);
    esz = (ety != NULL && ety->c_type != NULL && ety->c_type->size > 0u) ? ety->c_type->size : 1u;
    if (ety != NULL && ety->cls != NULL && ety->cls->is_abstract) {
        error_always(p, sp, "cannot allocate object of abstract class type", NULL);
    }

    if (match_punct(p, WASMICC_CPPPUNCT_LBRACKET)) {
        is_arr = 1;
        cnt_e = parse_expr(p);
        expect_punct(p, WASMICC_CPPPUNCT_RBRACKET, "expected ']'", "insert ']'");
        if (match_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
            has_init = 1;
            expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
        } else if (match_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
            has_init = 1;
            parse_arg_list_with_packs(p, WASMICC_CPPPUNCT_RBRACE, &args, &acnt);
        }
    } else if (at_punct(p, WASMICC_CPPPUNCT_LPAREN) || at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        wasmicc_cpp_punct_id cp = match_punct(p, WASMICC_CPPPUNCT_LBRACE)
            ? WASMICC_CPPPUNCT_RBRACE : (advance(p), WASMICC_CPPPUNCT_RPAREN);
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
        nc_sym->name = fmt_temp_name(p, "_nc", p->temp_counter++);
        nc_sym->mangled_name = nc_sym->name; nc_sym->type = ulong_ty; nc_sym->kind = WASMICC_CXSYM_LOCAL;
        raw_sym->name = fmt_temp_name(p, "_raw", p->temp_counter++);
        raw_sym->mangled_name = raw_sym->name; raw_sym->type = void_pt; raw_sym->kind = WASMICC_CXSYM_LOCAL;
        np_sym->name = fmt_temp_name(p, "_np", p->temp_counter++);
        np_sym->mangled_name = np_sym->name; np_sym->type = ptr_ty; np_sym->kind = WASMICC_CXSYM_LOCAL;

        vd_n = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
        vd_n->as.var_decl.sym = nc_sym;
        vd_n->as.var_decl.init = make_cast(p, ulong_ty, cx_decay(p, cnt_e), sp);
        append_stmt(p, &stmts, &scnt, &scap, vd_n);

        n_id = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        n_id->as.ident.sym = nc_sym; n_id->type = ulong_ty;
        esz_lit = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        esz_lit->as.int_lit.val = (int64_t)esz; esz_lit->type = ulong_ty;
        bsz = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
        bsz->as.binary.op = WASMICC_CBIN_MUL; bsz->as.binary.lhs = n_id; bsz->as.binary.rhs = esz_lit; bsz->type = ulong_ty;
        if (has_d) {
            wasmicc_cx_expr *hdr = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
            wasmicc_cx_expr *add = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            hdr->as.int_lit.val = 8; hdr->type = ulong_ty;
            add->as.binary.op = WASMICC_CBIN_ADD; add->as.binary.lhs = bsz; add->as.binary.rhs = hdr; add->type = ulong_ty;
            bsz = add;
        }
        if (place != NULL) {
            alloc_e = make_cast(p, void_pt, place, sp);
        } else {
            wasmicc_cx_expr **aa = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_expr *));
            aa[0] = bsz;
            alloc_e = make_call_expr(p, get_rt_alloc(p, 1), aa, 1u, sp);
        }
        vd_r = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
        vd_r->as.var_decl.sym = raw_sym;
        vd_r->as.var_decl.init = alloc_e;
        append_stmt(p, &stmts, &scnt, &scap, vd_r);

        raw_id = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        raw_id->as.ident.sym = raw_sym; raw_id->type = void_pt;
        if (has_d) {
            const wasmicc_cx_type *char_pt = wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_CHAR));
            const wasmicc_cx_type *ul_pt = wasmicc_cx_type_ptr(p->arena, ulong_ty);
            wasmicc_cx_expr *deref_c = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            wasmicc_cx_expr *st_c = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            wasmicc_cx_stmt *st_s = alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
            wasmicc_cx_expr *eight = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
            wasmicc_cx_expr *cadd = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            deref_c->as.unary.op = WASMICC_CUNOP_DEREF;
            deref_c->as.unary.operand = make_cast(p, ul_pt, raw_id, sp);
            deref_c->type = ulong_ty;
            st_c->as.binary.op = WASMICC_CBIN_ASSIGN; st_c->as.binary.lhs = deref_c; st_c->as.binary.rhs = n_id; st_c->type = ulong_ty;
            st_s->as.expr_stmt.expr = st_c;
            append_stmt(p, &stmts, &scnt, &scap, st_s);
            eight->as.int_lit.val = 8; eight->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
            cadd->as.binary.op = WASMICC_CBIN_ADD;
            cadd->as.binary.lhs = make_cast(p, char_pt, raw_id, sp);
            cadd->as.binary.rhs = eight;
            cadd->type = char_pt;
            p_init = make_cast(p, ptr_ty, cadd, sp);
        } else {
            p_init = make_cast(p, ptr_ty, raw_id, sp);
        }
        vd_p = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
        vd_p->as.var_decl.sym = np_sym;
        vd_p->as.var_decl.init = p_init;
        append_stmt(p, &stmts, &scnt, &scap, vd_p);
        np_id = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        np_id->as.ident.sym = np_sym; np_id->type = ptr_ty;

        if (acnt > 0u && ety != NULL) {
            size_t ak;
            for (ak = 0u; ak < acnt; ++ak) {
                wasmicc_cx_expr *idx_e = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                wasmicc_cx_expr *elem = alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
                idx_e->as.int_lit.val = (int64_t)ak;
                idx_e->type = ulong_ty;
                elem->as.index_op.base = np_id;
                elem->as.index_op.index = idx_e;
                elem->type = ety;
                if ((ety->kind == WASMICC_CX_STRUCT || ety->kind == WASMICC_CX_UNION) &&
                    ety->cls != NULL && (ety->cls->has_user_ctor || ety->cls->def_ctor_sym != NULL)) {
                    wasmicc_cx_stmt *is = emit_object_init_stmts(p, make_addr_of(p, elem, sp), ety, &args[ak], 1u, sp);
                    if (is != NULL) append_stmt(p, &stmts, &scnt, &scap, is);
                } else {
                    wasmicc_cx_expr *asn = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
                    wasmicc_cx_stmt *es = alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
                    asn->as.binary.op = WASMICC_CBIN_ASSIGN;
                    asn->as.binary.lhs = elem;
                    asn->as.binary.rhs = coerce_for_target(p, ety, args[ak], args[ak]->span);
                    asn->type = ety;
                    es->as.expr_stmt.expr = asn;
                    append_stmt(p, &stmts, &scnt, &scap, es);
                }
            }
        }
        if (ety != NULL && (ety->kind == WASMICC_CX_STRUCT || ety->kind == WASMICC_CX_UNION) &&
            ety->cls != NULL && (ety->cls->has_user_ctor || ety->cls->def_ctor_sym != NULL)) {
            wasmicc_cx_sym *ni_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
            wasmicc_cx_stmt *for_s = alloc_stmt(p, WASMICC_CXSTMT_FOR, sp);
            wasmicc_cx_stmt *ivd = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
            wasmicc_cx_expr *zero = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
            wasmicc_cx_expr *ni_id = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
            wasmicc_cx_expr *cond = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            wasmicc_cx_expr *step = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            wasmicc_cx_expr *elem = alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
            ni_sym->name = fmt_temp_name(p, "_ni", p->temp_counter++);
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
            for_s->as.for_stmt.body = emit_object_init_stmts(p, make_addr_of(p, elem, sp), ety, NULL, 0u, sp);
            if (for_s->as.for_stmt.body != NULL) append_stmt(p, &stmts, &scnt, &scap, for_s);
        } else if (has_init && ety != NULL && ety->kind != WASMICC_CX_STRUCT && ety->kind != WASMICC_CX_UNION) {
            wasmicc_cx_sym *ni_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
            wasmicc_cx_stmt *for_s = alloc_stmt(p, WASMICC_CXSTMT_FOR, sp);
            wasmicc_cx_stmt *ivd = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
            wasmicc_cx_expr *zero = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
            wasmicc_cx_expr *ni_id = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
            wasmicc_cx_expr *cond = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            wasmicc_cx_expr *step = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            wasmicc_cx_expr *elem = alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
            wasmicc_cx_expr *zv = make_cast(p, ety, alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp), sp);
            wasmicc_cx_expr *asn = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            wasmicc_cx_stmt *es = alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
            ni_sym->name = fmt_temp_name(p, "_ni", p->temp_counter++);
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
            append_stmt(p, &stmts, &scnt, &scap, for_s);
        }
        se = alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
        se->as.stmt_expr.stmts = stmts; se->as.stmt_expr.count = scnt;
        se->as.stmt_expr.value = np_id; se->type = ptr_ty;
        return se;
    }

    {
        wasmicc_cx_sym *np_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        wasmicc_cx_stmt *vd = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
        wasmicc_cx_expr *alloc_e, *np_id, *se;
        np_sym->name = fmt_temp_name(p, "_np", p->temp_counter++);
        np_sym->mangled_name = np_sym->name; np_sym->type = ptr_ty; np_sym->kind = WASMICC_CXSYM_LOCAL;
        if (place != NULL) {
            alloc_e = make_cast(p, ptr_ty, place, sp);
        } else {
            wasmicc_cx_expr **aa = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_expr *));
            aa[0] = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
            aa[0]->as.int_lit.val = (int64_t)esz; aa[0]->type = ulong_ty;
            alloc_e = make_cast(p, ptr_ty, make_call_expr(p, get_rt_alloc(p, 0), aa, 1u, sp), sp);
        }
        vd->as.var_decl.sym = np_sym;
        vd->as.var_decl.init = alloc_e;
        append_stmt(p, &stmts, &scnt, &scap, vd);
        np_id = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        np_id->as.ident.sym = np_sym; np_id->type = ptr_ty;

        if (ety != NULL && (ety->kind == WASMICC_CX_STRUCT || ety->kind == WASMICC_CX_UNION) &&
            ety->cls != NULL && (ety->cls->has_user_ctor || ety->cls->def_ctor_sym != NULL)) {
            wasmicc_cx_stmt *is = emit_object_init_stmts(p, np_id, ety, args, acnt, sp);
            if (is != NULL) append_stmt(p, &stmts, &scnt, &scap, is);
        } else if (has_init && acnt >= 1u) {
            wasmicc_cx_expr *dr = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            wasmicc_cx_expr *asn = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
            wasmicc_cx_stmt *es = alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
            dr->as.unary.op = WASMICC_CUNOP_DEREF; dr->as.unary.operand = np_id; dr->type = ety;
            asn->as.binary.op = WASMICC_CBIN_ASSIGN; asn->as.binary.lhs = dr; asn->as.binary.rhs = cx_decay(p, args[0]); asn->type = ety;
            es->as.expr_stmt.expr = asn;
            append_stmt(p, &stmts, &scnt, &scap, es);
        }
        se = alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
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

    if (match_punct(p, WASMICC_CPPPUNCT_LBRACKET)) {
        is_arr = 1;
        expect_punct(p, WASMICC_CPPPUNCT_RBRACKET, "expected ']'", "insert ']'");
    }
    ptr_e = cx_decay(p, parse_cast(p));
    ptr_ty = ptr_e->type != NULL ? ptr_e->type : void_pt;
    elem_ty = (ptr_ty->kind == WASMICC_CX_PTR && ptr_ty->pointee != NULL)
        ? ptr_ty->pointee : wasmicc_cx_type_prim(WASMICC_CX_VOID);

    dp_sym->name = fmt_temp_name(p, "_dp", p->temp_counter++);
    dp_sym->mangled_name = dp_sym->name; dp_sym->type = ptr_ty; dp_sym->kind = WASMICC_CXSYM_LOCAL;
    vd = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
    vd->as.var_decl.sym = dp_sym; vd->as.var_decl.init = ptr_e;
    append_stmt(p, &stmts, &scnt, &scap, vd);

    dp_id = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
    dp_id->as.ident.sym = dp_sym; dp_id->type = ptr_ty;
    null_c = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
    null_c->as.int_lit.val = 0; null_c->type = ptr_ty;
    cond = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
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
        wasmicc_cx_expr *eight = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        wasmicc_cx_expr *rsub = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
        wasmicc_cx_expr *raw_id, *ldr, *cnt_id, *one, *idx_init, *idx_id, *zero, *fcond, *step, *elem, **fa;
        raw_s->name = fmt_temp_name(p, "_draw", p->temp_counter++);
        raw_s->mangled_name = raw_s->name; raw_s->type = char_pt; raw_s->kind = WASMICC_CXSYM_LOCAL;
        cnt_s->name = fmt_temp_name(p, "_dc", p->temp_counter++);
        cnt_s->mangled_name = cnt_s->name; cnt_s->type = ul_ty; cnt_s->kind = WASMICC_CXSYM_LOCAL;
        idx_s->name = fmt_temp_name(p, "_di", p->temp_counter++);
        idx_s->mangled_name = idx_s->name; idx_s->type = long_ty; idx_s->kind = WASMICC_CXSYM_LOCAL;
        eight->as.int_lit.val = 8; eight->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
        rsub->as.binary.op = WASMICC_CBIN_SUB; rsub->as.binary.lhs = make_cast(p, char_pt, dp_id, sp); rsub->as.binary.rhs = eight; rsub->type = char_pt;
        vd_raw = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
        vd_raw->as.var_decl.sym = raw_s; vd_raw->as.var_decl.init = rsub;
        append_stmt(p, &if_stmts, &icnt, &icap, vd_raw);

        raw_id = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        raw_id->as.ident.sym = raw_s; raw_id->type = char_pt;
        ldr = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
        ldr->as.unary.op = WASMICC_CUNOP_DEREF;
        ldr->as.unary.operand = make_cast(p, wasmicc_cx_type_ptr(p->arena, ul_ty), raw_id, sp);
        ldr->type = ul_ty;
        vd_cnt = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
        vd_cnt->as.var_decl.sym = cnt_s; vd_cnt->as.var_decl.init = ldr;
        append_stmt(p, &if_stmts, &icnt, &icap, vd_cnt);

        cnt_id = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        cnt_id->as.ident.sym = cnt_s; cnt_id->type = ul_ty;
        one = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        one->as.int_lit.val = 1; one->type = long_ty;
        idx_init = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
        idx_init->as.binary.op = WASMICC_CBIN_SUB; idx_init->as.binary.lhs = make_cast(p, long_ty, cnt_id, sp); idx_init->as.binary.rhs = one; idx_init->type = long_ty;
        ivd = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
        ivd->as.var_decl.sym = idx_s; ivd->as.var_decl.init = idx_init;
        idx_id = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
        idx_id->as.ident.sym = idx_s; idx_id->type = long_ty;
        zero = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
        zero->as.int_lit.val = 0; zero->type = long_ty;
        fcond = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
        fcond->as.binary.op = WASMICC_CBIN_GE; fcond->as.binary.lhs = idx_id; fcond->as.binary.rhs = zero;
        fcond->type = wasmicc_cx_type_prim(WASMICC_CX_BOOL);
        step = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
        step->as.unary.op = WASMICC_CUNOP_POST_DEC; step->as.unary.operand = idx_id; step->type = long_ty;
        elem = alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
        elem->as.index_op.base = dp_id; elem->as.index_op.index = idx_id; elem->type = elem_ty;
        for_s = alloc_stmt(p, WASMICC_CXSTMT_FOR, sp);
        for_s->as.for_stmt.init = ivd; for_s->as.for_stmt.cond = fcond; for_s->as.for_stmt.step = step;
        for_s->as.for_stmt.body = emit_dtor_call_stmt(p, make_addr_of(p, elem, sp), elem_ty, sp);
        append_stmt(p, &if_stmts, &icnt, &icap, for_s);

        fa = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_expr *));
        fa[0] = make_cast(p, void_pt, raw_id, sp);
        free_s = alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
        free_s->as.expr_stmt.expr = make_call_expr(p, get_rt_free(p, 1), fa, 1u, sp);
        append_stmt(p, &if_stmts, &icnt, &icap, free_s);
    } else {
        wasmicc_cx_expr **fa = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_expr *));
        wasmicc_cx_stmt *free_s;
        if (!is_arr && wasmicc_cx_type_has_dtor(elem_ty)) {
            const wasmicc_cx_type *uelem = (elem_ty->unqual_self != NULL) ? elem_ty->unqual_self : elem_ty;
            if (uelem->cls != NULL && uelem->cls->dtor_sym != NULL &&
                uelem->cls->dtor_sym->is_virtual && uelem->cls->dtor_sym->vslot >= 0) {
                wasmicc_cx_expr **va = (wasmicc_cx_expr **)wasmicc_arena_alloc(
                    p->arena, sizeof(wasmicc_cx_expr *));
                wasmicc_cx_stmt *vs = alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
                va[0] = dp_id;
                vs->as.expr_stmt.expr = emit_virtual_call_expr(
                    p, uelem->cls->dtor_sym->vslot, uelem->cls->dtor_sym->type, va, 1u, sp);
                append_stmt(p, &if_stmts, &icnt, &icap, vs);
            } else {
                wasmicc_cx_stmt *ds = emit_dtor_call_stmt(p, dp_id, elem_ty, sp);
                if (ds != NULL) append_stmt(p, &if_stmts, &icnt, &icap, ds);
            }
        }
        fa[0] = make_cast(p, void_pt, dp_id, sp);
        free_s = alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
        free_s->as.expr_stmt.expr = make_call_expr(p, get_rt_free(p, is_arr), fa, 1u, sp);
        append_stmt(p, &if_stmts, &icnt, &icap, free_s);
    }

    blk = alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
    blk->as.block.stmts = if_stmts; blk->as.block.count = icnt;
    if_s = alloc_stmt(p, WASMICC_CXSTMT_IF, sp);
    if_s->as.if_stmt.cond = cond; if_s->as.if_stmt.then_branch = blk;
    append_stmt(p, &stmts, &scnt, &scap, if_s);

    se = alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
    se->as.stmt_expr.stmts = stmts; se->as.stmt_expr.count = scnt;
    se->as.stmt_expr.value = NULL;
    se->type = wasmicc_cx_type_prim(WASMICC_CX_VOID);
    return se;
}

static wasmicc_cx_expr *parse_unary(cx_parser *p)
{
    const wasmicc_tok *t = peek(p);
    wasmicc_span sp = t->span;
    if (match_kw(p, WASMICC_CPPKW_NEW)) {
        return parse_new_expr(p, sp);
    }
    if (match_kw(p, WASMICC_CPPKW_DELETE)) {
        return parse_delete_expr(p, sp);
    }
    if (match_punct(p, WASMICC_CPPPUNCT_INC) || match_punct(p, WASMICC_CPPPUNCT_DEC)) {
        int is_inc = (t->subkind == WASMICC_CPPPUNCT_INC);
        wasmicc_cx_expr *opnd = parse_unary(p);
        if (opnd->type != NULL && (opnd->type->kind == WASMICC_CX_STRUCT || opnd->type->kind == WASMICC_CX_UNION)) {
            wasmicc_cx_expr *res = try_overloaded_op(p, is_inc ? "operator++" : "operator--", &opnd, 1u, sp);
            if (res != NULL) return res;
        }
        {
            wasmicc_cx_expr *n = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            n->as.unary.operand = opnd;
            n->as.unary.op = is_inc ? WASMICC_CUNOP_PRE_INC : WASMICC_CUNOP_PRE_DEC;
            n->type = opnd->type;
            return n;
        }
    }
    if (match_punct(p, WASMICC_CPPPUNCT_AMP)) {
        if (peek(p)->kind == WASMICC_TOK_IDENT &&
            peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
            peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_COLONCOLON) {
            const wasmicc_cx_type *rec = lookup_tag(p, peek(p)->text);
            if (rec == NULL) {
                wasmicc_cx_sym *ts = lookup_sym(p, peek(p)->text);
                if (ts != NULL && ts->kind == WASMICC_CXSYM_TYPEDEF) rec = ts->type;
            }
            if (rec != NULL && rec->unqual_self != NULL) rec = rec->unqual_self;
            if (rec != NULL && rec->cls != NULL &&
                (peek_n(p, 2u)->kind == WASMICC_TOK_IDENT ||
                 (peek_n(p, 2u)->kind == WASMICC_TOK_KEYWORD &&
                  peek_n(p, 2u)->subkind == WASMICC_CPPKW_OPERATOR))) {
                const char *mname;
                const wasmicc_cx_type *owner = rec;
                wasmicc_cx_access comb = WASMICC_CXACC_PUBLIC;
                const wasmicc_cx_member *cm;
                advance(p); /* Class */
                advance(p); /* :: */
                mname = match_kw(p, WASMICC_CPPKW_OPERATOR) ? parse_operator_name(p) : advance(p)->text;
                cm = find_member_in_hierarchy(rec, mname, -1, &owner, &comb);
                if (cm != NULL) {
                    check_member_access_combined(p, owner, cm, comb, sp);
                    if (cm->kind == WASMICC_CXMEM_FIELD) {
                        uint32_t off = compute_member_offset_in_class(rec, mname);
                        wasmicc_cx_expr *e = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                        e->as.int_lit.val = (int64_t)(off + 1u);
                        e->type = wasmicc_cx_type_memptr(p->arena, rec, cm->type);
                        return e;
                    }
                    if (cm->kind == WASMICC_CXMEM_METHOD && !cm->is_static && cm->sym != NULL) {
                        wasmicc_cx_sym **mc = NULL;
                        size_t mcnt = 0u, mcap = 0u;
                        const wasmicc_cx_type *m_fty = cm->type;
                        wasmicc_cx_expr *oe = alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, sp);
                        collect_hierarchy_methods(rec, mname, &mc, &mcnt, &mcap, p->arena);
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
                        wasmicc_cx_expr *id = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                        wasmicc_cx_expr *n = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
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
                wasmicc_cx_expr *n = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
                n->as.unary.operand = opnd;
                n->as.unary.op = WASMICC_CUNOP_ADDR;
                n->type = wasmicc_cx_type_ptr(p->arena, opnd->type);
                return n;
            }
        }
    }
    if (match_punct(p, WASMICC_CPPPUNCT_STAR)) {
        wasmicc_cx_expr *opnd = parse_cast(p);
        if (opnd->type != NULL && (opnd->type->kind == WASMICC_CX_STRUCT || opnd->type->kind == WASMICC_CX_UNION)) {
            wasmicc_cx_expr *res = try_overloaded_op(p, "operator*", &opnd, 1u, sp);
            if (res != NULL) return res;
        }
        {
            wasmicc_cx_expr *n = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            const wasmicc_cx_type *pt;
            n->as.unary.operand = cx_decay(p, opnd);
            n->as.unary.op = WASMICC_CUNOP_DEREF;
            pt = n->as.unary.operand->type;
            n->type = (pt != NULL && pt->kind == WASMICC_CX_PTR && pt->pointee != NULL)
                ? pt->pointee : wasmicc_cx_type_prim(WASMICC_CX_INT);
            return n;
        }
    }
    if (match_punct(p, WASMICC_CPPPUNCT_PLUS) || match_punct(p, WASMICC_CPPPUNCT_MINUS)) {
        int is_neg = (t->subkind == WASMICC_CPPPUNCT_MINUS);
        wasmicc_cx_expr *opnd = parse_cast(p);
        if (opnd->type != NULL && (opnd->type->kind == WASMICC_CX_STRUCT || opnd->type->kind == WASMICC_CX_UNION)) {
            wasmicc_cx_expr *res = try_overloaded_op(p, is_neg ? "operator-" : "operator+", &opnd, 1u, sp);
            if (res != NULL) return res;
        }
        {
            wasmicc_cx_expr *n = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            n->as.unary.operand = opnd;
            n->as.unary.op = is_neg ? WASMICC_CUNOP_NEG : WASMICC_CUNOP_POS;
            n->type = wasmicc_cx_type_promote(opnd->type);
            return n;
        }
    }
    if (match_punct(p, WASMICC_CPPPUNCT_TILDE) || match_kw(p, WASMICC_CPPKW_ALT_COMPL)) {
        wasmicc_cx_expr *opnd = parse_cast(p);
        if (opnd->type != NULL && (opnd->type->kind == WASMICC_CX_STRUCT || opnd->type->kind == WASMICC_CX_UNION)) {
            wasmicc_cx_expr *res = try_overloaded_op(p, "operator~", &opnd, 1u, sp);
            if (res != NULL) return res;
        }
        {
            wasmicc_cx_expr *n = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            n->as.unary.operand = opnd;
            n->as.unary.op = WASMICC_CUNOP_BITNOT;
            n->type = wasmicc_cx_type_promote(opnd->type);
            return n;
        }
    }
    if (match_punct(p, WASMICC_CPPPUNCT_BANG) || match_kw(p, WASMICC_CPPKW_ALT_NOT)) {
        wasmicc_cx_expr *opnd = parse_cast(p);
        if (opnd->type != NULL && (opnd->type->kind == WASMICC_CX_STRUCT || opnd->type->kind == WASMICC_CX_UNION)) {
            wasmicc_cx_expr *res = try_overloaded_op(p, "operator!", &opnd, 1u, sp);
            if (res != NULL) return res;
            opnd = coerce_contextual_bool(p, opnd, sp);
        }
        {
            wasmicc_cx_expr *n = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            n->as.unary.operand = cx_decay(p, opnd);
            n->as.unary.op = WASMICC_CUNOP_NOT;
            n->type = wasmicc_cx_type_prim(WASMICC_CX_BOOL);
            return n;
        }
    }
    if (match_kw(p, WASMICC_CPPKW_SIZEOF)) {
        if (match_punct(p, WASMICC_CPPPUNCT_ELLIPSIS)) {
            const char *pname;
            size_t n = 0u;
            wasmicc_cx_expr *lit = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
            expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '(' after 'sizeof...'", "insert '('");
            pname = (peek(p)->kind == WASMICC_TOK_IDENT) ? advance(p)->text : NULL;
            expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            (void)find_pack_len(p, pname, &n);
            lit->as.int_lit.val = (int64_t)n;
            lit->type = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
            return lit;
        }
        if (at_punct(p, WASMICC_CPPPUNCT_LPAREN) && is_type_start_at(p, 1u)) {
            wasmicc_cx_expr *n = alloc_expr(p, WASMICC_CXEXPR_SIZEOF_TYPE, sp);
            advance(p);
            n->as.sizeof_op.target_type = parse_typename(p);
            expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
            n->type = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
            return n;
        } else {
            wasmicc_cx_expr *n = alloc_expr(p, WASMICC_CXEXPR_SIZEOF_EXPR, sp);
            n->as.sizeof_op.expr = parse_unary(p);
            n->type = wasmicc_cx_type_prim(WASMICC_CX_ULONG);
            return n;
        }
    }
    return parse_postfix(p);
}

static wasmicc_cx_expr *parse_cast(cx_parser *p)
{
    if (at_punct(p, WASMICC_CPPPUNCT_LPAREN) && is_type_start_at(p, 1u)) {
        wasmicc_span sp = peek(p)->span;
        size_t saved_pos = p->pos;
        int saved_errs = p->error_count;
        int saved_panic = p->panic;
        wasmicc_diag_list *saved_diags = p->diags;
        const wasmicc_cx_type *ty;
        p->diags = NULL;
        advance(p);
        ty = parse_typename(p);
        if (!p->panic && match_punct(p, WASMICC_CPPPUNCT_RPAREN)) {
            p->diags = saved_diags;
            return make_cast(p, ty, parse_cast(p), sp);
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
    t = peek(p);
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
    const char *opname = binop_to_opname(op);
    if (opname != NULL) {
        wasmicc_cx_expr *op_args[2] = { l, r };
        wasmicc_cx_expr *res = try_overloaded_op(p, opname, op_args, 2u, sp);
        if (res != NULL) return res;
    }
    if (op == WASMICC_CBIN_LOGAND || op == WASMICC_CBIN_LOGOR) {
        l = coerce_contextual_bool(p, l, sp);
        r = coerce_contextual_bool(p, r, sp);
    }
    {
        wasmicc_cx_expr *n = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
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
    while (match_punct(p, WASMICC_CPPPUNCT_DOTSTAR) || match_punct(p, WASMICC_CPPPUNCT_ARROWSTAR)) {
        int is_arrow = (peek_n(p, -1)->subkind == WASMICC_CPPPUNCT_ARROWSTAR);
        wasmicc_span sp = peek_n(p, -1)->span;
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
        base_ptr = is_arrow ? cx_decay(p, lhs) : make_addr_of(p, lhs, sp);
        if (owner != NULL && urec != NULL && urec != owner && cx_is_derived(urec, owner)) {
            uint32_t off = compute_base_offset(urec, owner);
            if (off != 0u) {
                base_ptr = adjust_ptr_offset(p, base_ptr, wasmicc_cx_type_ptr(p->arena, owner), (int32_t)off, sp);
            }
        }
        if (mty != NULL && mty->kind == WASMICC_CX_MEMPTR && mty->pointee != NULL) {
            const wasmicc_cx_type *pt = mty->pointee;
            const wasmicc_cx_type *upt = (pt->unqual_self != NULL) ? pt->unqual_self : pt;
            if (upt->kind == WASMICC_CX_FUNC) {
                wasmicc_cx_expr *oe = alloc_expr(p, WASMICC_CXEXPR_OVERLOAD_SET, sp);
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
                wasmicc_cx_expr *one = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                wasmicc_cx_expr *off_m1 = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
                wasmicc_cx_expr *padd = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
                wasmicc_cx_expr *dr = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
                one->as.int_lit.val = 1; one->type = ul;
                off_m1->as.binary.op = WASMICC_CBIN_SUB;
                off_m1->as.binary.lhs = make_cast(p, ul, rhs, sp);
                off_m1->as.binary.rhs = one;
                off_m1->type = ul;
                padd->as.binary.op = WASMICC_CBIN_ADD;
                padd->as.binary.lhs = make_cast(p, char_pt, base_ptr, sp);
                padd->as.binary.rhs = off_m1;
                padd->type = char_pt;
                dr->as.unary.op = WASMICC_CUNOP_DEREF;
                dr->as.unary.operand = make_cast(p, fld_pt, padd, sp);
                dr->type = pt;
                lhs = dr;
                continue;
            }
        }
        error_always(p, sp, "invalid operands to '.*' / '->*'", NULL);
    }
    return lhs;
}

static wasmicc_cx_expr *parse_bin_prec(cx_parser *p, int min_prec)
{
    wasmicc_cx_expr *lhs = parse_pm(p);
    for (;;) {
        wasmicc_c_binop op;
        int prec;
        wasmicc_span sp = peek(p)->span;
        wasmicc_cx_expr *rhs;
        if (!peek_binop(p, &op, &prec) || prec < min_prec) break;
        advance(p);
        rhs = parse_bin_prec(p, prec + 1);
        lhs = build_bin_node(p, op, lhs, rhs, sp);
    }
    return lhs;
}

static wasmicc_cx_expr *parse_cond(cx_parser *p)
{
    wasmicc_cx_expr *c = parse_bin_prec(p, 1);
    if (match_punct(p, WASMICC_CPPPUNCT_QUESTION)) {
        wasmicc_span sp = peek_n(p, -1)->span;
        wasmicc_cx_expr *th = parse_expr(p);
        wasmicc_cx_expr *el;
        wasmicc_cx_expr *n = alloc_expr(p, WASMICC_CXEXPR_TERNARY, sp);
        expect_punct(p, WASMICC_CPPPUNCT_COLON, "expected ':' in ternary expression", "insert ':'");
        el = parse_cond(p);
        if (is_lvalue_expr(th) && is_lvalue_expr(el) &&
            th->type != NULL && el->type != NULL &&
            !th->type->is_const && !el->type->is_const &&
            wasmicc_cx_type_equal_unqual(th->type, el->type)) {
            const wasmicc_cx_type *pt = wasmicc_cx_type_ptr(p->arena, th->type);
            wasmicc_cx_expr *d = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
            n->as.ternary.cond = cx_decay(p, coerce_contextual_bool(p, c, sp));
            n->as.ternary.then_expr = make_addr_of(p, th, sp);
            n->as.ternary.else_expr = make_addr_of(p, el, sp);
            n->type = pt;
            d->as.unary.op = WASMICC_CUNOP_DEREF;
            d->as.unary.operand = n;
            d->type = th->type;
            return d;
        }
        th = cx_decay(p, th);
        el = cx_decay(p, el);
        n->as.ternary.cond = cx_decay(p, coerce_contextual_bool(p, c, sp));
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
    const wasmicc_tok *t = peek(p);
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

static wasmicc_cx_expr *parse_assign(cx_parser *p)
{
    wasmicc_cx_expr *lhs = parse_cond(p);
    wasmicc_c_binop op;
    if (peek_assignop(p, &op)) {
        wasmicc_span sp = peek(p)->span;
        wasmicc_cx_expr *rhs;
        const char *opname = binop_to_opname(op);
        advance(p);
        rhs = parse_assign(p);
        if (rhs != NULL && rhs->kind == WASMICC_CXEXPR_OVERLOAD_SET) {
            rhs = coerce_overload_for_target(p, rhs, lhs->type);
        }
        if (opname != NULL) {
            wasmicc_cx_expr *op_args[2] = { lhs, rhs };
            wasmicc_cx_expr *res = try_overloaded_op(p, opname, op_args, 2u, sp);
            if (res != NULL) return res;
        }
        rhs = cx_decay(p, coerce_for_target(p, lhs->type, rhs, sp));
        if (op == WASMICC_CBIN_ASSIGN) {
            check_assign_types(p, lhs->type, rhs, sp);
        }
        {
            wasmicc_cx_expr *n = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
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
    wasmicc_cx_expr *e = parse_assign(p);
    while (match_punct(p, WASMICC_CPPPUNCT_COMMA)) {
        wasmicc_span sp = peek_n(p, -1)->span;
        wasmicc_cx_expr *rhs = parse_assign(p);
        wasmicc_cx_expr *op_args[2] = { e, rhs };
        wasmicc_cx_expr *res = try_overloaded_op(p, "operator,", op_args, 2u, sp);
        if (res != NULL) { e = res; continue; }
        {
            wasmicc_cx_expr *n = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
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

static wasmicc_cx_expr *parse_initializer(cx_parser *p, const wasmicc_cx_type **io_type)
{
    const wasmicc_cx_type *ty = *io_type;
    if (match_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        wasmicc_span sp = peek_n(p, -1)->span;
        const wasmicc_cx_type *il_elem = NULL;
        wasmicc_cx_expr *e;
        wasmicc_cx_init_item *items = NULL;
        size_t icnt = 0u, icap = 0u;
        size_t idx = 0u;

        if (cx_is_init_list_type(ty, &il_elem)) {
            wasmicc_cx_expr **elems = NULL;
            size_t ecnt = 0u, ecap = 0u;
            while (!at_eof(p) && !at_punct(p, WASMICC_CPPPUNCT_RBRACE)) {
                wasmicc_cx_expr *v = parse_assign(p);
                if (ecnt == ecap) {
                    size_t nc = ecap == 0u ? 4u : ecap * 2u;
                    wasmicc_cx_expr **ne = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_expr *));
                    if (ecnt > 0u) memcpy(ne, elems, ecnt * sizeof(wasmicc_cx_expr *));
                    elems = ne; ecap = nc;
                }
                elems[ecnt++] = v;
                if (!match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
            }
            expect_punct(p, WASMICC_CPPPUNCT_RBRACE, "expected '}'", "insert '}'");
            return build_initializer_list_expr(p, ty, il_elem, elems, ecnt, sp);
        }

        e = alloc_expr(p, WASMICC_CXEXPR_INIT_LIST, sp);

        while (!at_eof(p) && !at_punct(p, WASMICC_CPPPUNCT_RBRACE)) {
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
                !at_punct(p, WASMICC_CPPPUNCT_LBRACE) && peek(p)->kind != WASMICC_TOK_STR_LIT) {
                uint32_t k;
                uint32_t esz = (elem_ty->elem != NULL && elem_ty->elem->c_type != NULL &&
                                elem_ty->elem->c_type->size > 0u) ? elem_ty->elem->c_type->size : 1u;
                for (k = 0u; k < elem_ty->array_len && !at_eof(p) && !at_punct(p, WASMICC_CPPPUNCT_RBRACE); ++k) {
                    const wasmicc_cx_type *sub_ty = elem_ty->elem;
                    wasmicc_cx_expr *sv = parse_initializer(p, &sub_ty);
                    append_agg_init_item(p, &items, &icnt, &icap, off + k * esz, NULL, sub_ty, sv);
                    if (k + 1u < elem_ty->array_len && !at_punct(p, WASMICC_CPPPUNCT_RBRACE)) {
                        if (!match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
                    }
                }
                idx++;
                if (!match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
                continue;
            }
            val = parse_initializer(p, &elem_ty);
            if (elem_ty != NULL && wasmicc_cx_type_is_ref(elem_ty) && val != NULL) {
                val = bind_ref_arg(p, elem_ty, val, val->span);
            }
            append_agg_init_item(p, &items, &icnt, &icap, off, fld, elem_ty, val);
            idx++;
            if (!match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
        }
        expect_punct(p, WASMICC_CPPPUNCT_RBRACE, "expected '}'", "insert '}'");
        if (ty != NULL && ty->kind == WASMICC_CX_ARRAY && ty->array_len == 0u) {
            ty = wasmicc_cx_type_array(p->arena, ty->elem, (uint32_t)(idx > 0u ? idx : 1u));
            *io_type = ty;
        }
        if (ty != NULL && wasmicc_cx_type_is_scalar(ty)) {
            if (icnt == 0u) return make_cast(p, ty, alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp), sp);
            return items[0].value != NULL ? coerce_for_target(p, ty, items[0].value, sp)
                                          : make_cast(p, ty, alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp), sp);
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
                        val = materialize_braced_arg(p, val, elem_ty);
                    } else if (elem_ty != NULL) {
                        val = coerce_for_target(p, elem_ty, cx_decay(p, val), val->span);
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
        wasmicc_cx_expr *val = parse_assign(p);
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

static void append_stmt(cx_parser *p, wasmicc_cx_stmt ***arr, size_t *cnt, size_t *cap, wasmicc_cx_stmt *s)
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

static int is_static_init_const(const wasmicc_cx_expr *e);

static void parse_top_decl(cx_parser *p, wasmicc_cx_tu *tu, size_t *tu_cap);

static cx_namespace *parse_ns_path(cx_parser *p)
{
    cx_namespace *cur = NULL;
    if (match_punct(p, WASMICC_CPPPUNCT_COLONCOLON)) {
        cur = p->global_ns;
    }
    if (peek(p)->kind != WASMICC_TOK_IDENT) {
        error_at(p, peek(p)->span, "expected namespace name", NULL);
        return NULL;
    }
    {
        const char *seg = advance(p)->text;
        cur = cur == NULL ? lookup_ns_unqual(p, seg) : find_child_ns(cur, seg, 1, 0);
    }
    while (cur != NULL && match_punct(p, WASMICC_CPPPUNCT_COLONCOLON)) {
        if (peek(p)->kind != WASMICC_TOK_IDENT) {
            error_at(p, peek(p)->span, "expected namespace name", NULL);
            return NULL;
        }
        cur = find_child_ns(cur, advance(p)->text, 1, 0);
    }
    if (cur == NULL) {
        error_at(p, peek(p)->span, "unknown namespace", NULL);
    }
    return cur;
}

static void parse_using(cx_parser *p)
{
    wasmicc_span sp = advance(p)->span; /* 'using' */
    if (match_kw(p, WASMICC_CPPKW_NAMESPACE)) {
        cx_namespace *target = parse_ns_path(p);
        if (target != NULL) scope_add_using_ns(p, p->scope, target);
        expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after using-directive", "insert ';'");
        return;
    }
    if (peek(p)->kind == WASMICC_TOK_IDENT && peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
        peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_ASSIGN) {
        const char *aname = advance(p)->text;
        const wasmicc_cx_type *ty;
        advance(p); /* '=' */
        ty = parse_typename(p);
        insert_sym(p, aname, ty, WASMICC_CXSYM_TYPEDEF, sp);
        expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after type alias", "insert ';'");
        return;
    }
    {
        wasmicc_cx_sym *qsym = NULL;
        const wasmicc_cx_type *qet = NULL;
        int64_t qev = 0;
        int qiev = 0;
        size_t qend = 0u;
        if (resolve_qualified_at(p, p->pos, &qend, &qsym, &qet, &qev, &qiev)) {
            p->pos = qend;
            if (qsym != NULL) {
                insert_existing_sym(p, p->scope, qsym);
            } else if (qiev && qend > 0u) {
                const char *ename = p->toks[qend - 1u].text;
                wasmicc_cx_sym *es = insert_sym(p, ename, qet, WASMICC_CXSYM_ENUM_CONST, sp);
                if (es != NULL) {
                    es->enum_val = qev;
                    es->has_const_int = 1;
                    es->const_int_val = qev;
                }
            }
        } else {
            error_always(p, sp, "unresolved name in using-declaration", NULL);
            sync_stmt(p);
            return;
        }
    }
    expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after using-declaration", "insert ';'");
}

static void parse_static_assert(cx_parser *p)
{
    wasmicc_span sp = advance(p)->span; /* 'static_assert' */
    wasmicc_cx_expr *ce;
    const char *msg = NULL;
    int64_t val = 0;
    expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '(' after static_assert", "insert '('");
    ce = parse_cond(p);
    if (match_punct(p, WASMICC_CPPPUNCT_COMMA)) {
        if (peek(p)->kind == WASMICC_TOK_STR_LIT) {
            wasmicc_cx_expr *me = parse_str_lit(p);
            msg = me->as.str_lit.bytes;
        }
    }
    expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
    expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after static_assert", "insert ';'");
    if (!cx_eval_int(ce, &val)) {
        error_always(p, ce->span, "static_assert condition is not a constant expression", NULL);
    } else if (val == 0) {
        error_always(p, sp, (msg != NULL && msg[0] != '\0') ? msg : "static_assert failed", NULL);
    }
}

static wasmicc_cx_stmt *parse_cond_or_decl(cx_parser *p, wasmicc_cx_expr **out_cond)
{
    if (is_type_start(p)) {
        cx_decl_specs ds;
        cx_declarator decl;
        wasmicc_cx_sym *sym;
        wasmicc_cx_stmt *vd;
        wasmicc_cx_expr *init;
        parse_decl_specs(p, &ds);
        parse_declarator(p, ds.type, 0, &decl);
        expect_punct(p, WASMICC_CPPPUNCT_ASSIGN, "expected '=' in condition declaration", "insert '='");
        init = parse_initializer(p, &decl.type);
        if (ds.is_auto) decl.type = deduce_auto_type(p, &ds, decl.type, init);
        if (decl.type != NULL && wasmicc_cx_type_is_ref(decl.type) && init != NULL) {
            init = bind_ref_arg(p, decl.type, init, decl.span);
        }
        sym = insert_sym(p, decl.name, decl.type, WASMICC_CXSYM_LOCAL, decl.span);
        vd = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, decl.span);
        vd->as.var_decl.sym = sym;
        vd->as.var_decl.init = init;
        *out_cond = alloc_expr(p, WASMICC_CXEXPR_IDENT, decl.span);
        (*out_cond)->as.ident.sym = sym;
        (*out_cond)->type = sym->type;
        if (sym != NULL && sym->type != NULL && wasmicc_cx_type_is_ref(sym->type)) {
            wasmicc_cx_expr *d = alloc_expr(p, WASMICC_CXEXPR_UNARY, decl.span);
            d->as.unary.op = WASMICC_CUNOP_DEREF;
            d->as.unary.operand = *out_cond;
            d->type = sym->type->pointee;
            *out_cond = d;
        }
        return vd;
    }
    *out_cond = coerce_contextual_bool(p, parse_expr(p), peek(p)->span);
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
    if (at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        size_t bs = 0u, be = 0u;
        skip_braced_range(p, &bs, &be);
        return;
    }
    while (!at_eof(p)) {
        if (match_kw(p, WASMICC_CPPKW_IF)) {
            if (match_kw(p, WASMICC_CPPKW_CONSTEXPR)) {}
            if (at_punct(p, WASMICC_CPPPUNCT_LPAREN)) skip_balanced_parens(p);
            skip_stmt_balanced(p);
            if (match_kw(p, WASMICC_CPPKW_ELSE)) skip_stmt_balanced(p);
            return;
        }
        if (at_punct(p, WASMICC_CPPPUNCT_LPAREN)) { skip_balanced_parens(p); continue; }
        if (at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
            size_t bs = 0u, be = 0u;
            skip_braced_range(p, &bs, &be);
            return;
        }
        if (match_punct(p, WASMICC_CPPPUNCT_SEMI)) return;
        advance(p);
    }
}

static const wasmicc_cx_type *deduce_return_expr_type(
    cx_parser *p, const wasmicc_cx_expr *re, int mode)
{
    if (re == NULL || re->type == NULL) return wasmicc_cx_type_prim(WASMICC_CX_INT);
    if (mode == 2) {
        if (re->is_xvalue) return wasmicc_cx_type_rref(p->arena, wasmicc_cx_type_strip_ref(re->type));
        if (is_lvalue_expr(re)) return wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_strip_ref(re->type));
    }
    return wasmicc_cx_type_unqual(p->arena, wasmicc_cx_type_decay(p->arena, re->type));
}

static wasmicc_cx_stmt *parse_stmt(cx_parser *p)
{
    const wasmicc_tok *t;
    wasmicc_span sp;
    skip_attributes(p);
    t = peek(p);
    sp = t->span;

    if (at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        return parse_block(p);
    }
    if (match_punct(p, WASMICC_CPPPUNCT_SEMI)) {
        return alloc_stmt(p, WASMICC_CXSTMT_EMPTY, sp);
    }
    if (match_kw(p, WASMICC_CPPKW_TRY)) {
        error_always(p, sp, "C++ exceptions are not supported (-fno-exceptions)", NULL);
        return alloc_stmt(p, WASMICC_CXSTMT_EMPTY, sp);
    }
    if (match_kw(p, WASMICC_CPPKW_RETURN)) {
        size_t mark = p->full_temp_count;
        int need_dtor = has_active_dtors_to_func(p);
        if (!need_dtor) {
            wasmicc_cx_stmt *s = alloc_stmt(p, WASMICC_CXSTMT_RETURN, sp);
            if (p->cur_ret_type == NULL && p->deduce_ret_auto && at_punct(p, WASMICC_CPPPUNCT_SEMI)) {
                p->deduced_ret_type = wasmicc_cx_type_prim(WASMICC_CX_VOID);
                p->cur_ret_type = p->deduced_ret_type;
            }
            if (!at_punct(p, WASMICC_CPPPUNCT_SEMI)) {
                wasmicc_cx_expr *re = (at_punct(p, WASMICC_CPPPUNCT_LBRACE) && p->cur_ret_type != NULL)
                    ? parse_temp_or_cast(p, p->cur_ret_type, sp) : parse_expr(p);
                if (p->cur_ret_type == NULL && p->deduce_ret_auto) {
                    p->deduced_ret_type = deduce_return_expr_type(p, re, p->deduce_ret_auto);
                    p->cur_ret_type = p->deduced_ret_type;
                }
                if (p->cur_ret_type != NULL && wasmicc_cx_type_is_ref(p->cur_ret_type)) {
                    s->as.ret_stmt.expr = bind_ref_arg(p, p->cur_ret_type, re, sp);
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
                    wasmicc_cx_stmt *vd_a = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
                    wasmicc_cx_expr *z = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                    wasmicc_cx_stmt *vd_t = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
                    wasmicc_cx_expr *se = alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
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
                           type_needs_copy_move_ctor(p->cur_ret_type, 1)) {
                    const wasmicc_cx_type *rt = wasmicc_cx_type_unqual(p->arena, p->cur_ret_type);
                    wasmicc_cx_sym *rtmp = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
                    wasmicc_cx_stmt *rvd = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
                    wasmicc_cx_expr *rid = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                    wasmicc_cx_expr *rarg = re->is_xvalue ? re : make_xvalue_wrap(p, re, sp);
                    wasmicc_cx_stmt *rc = emit_object_init_stmts_ex(p, make_addr_of(p, rid, sp), rt, &rarg, 1u, 1, sp);
                    wasmicc_cx_stmt **bstmts_r = (wasmicc_cx_stmt **)wasmicc_arena_alloc(p->arena, 2u * sizeof(wasmicc_cx_stmt *));
                    wasmicc_cx_expr *se = alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
                    rtmp->name = fmt_temp_name(p, "_mret", p->temp_counter++);
                    rtmp->mangled_name = rtmp->name; rtmp->type = rt; rtmp->kind = WASMICC_CXSYM_LOCAL;
                    rvd->as.var_decl.sym = rtmp;
                    rid->as.ident.sym = rtmp; rid->type = rt;
                    bstmts_r[0] = rvd; bstmts_r[1] = rc;
                    se->as.stmt_expr.stmts = bstmts_r; se->as.stmt_expr.count = rc != NULL ? 2u : 1u;
                    se->as.stmt_expr.value = rid; se->type = rt;
                    s->as.ret_stmt.expr = wrap_full_expr_temps(p, se, mark, sp);
                } else {
                    if (p->cur_ret_type != NULL) re = coerce_for_target(p, p->cur_ret_type, re, sp);
                    s->as.ret_stmt.expr = wrap_full_expr_temps(p, cx_decay(p, re), mark, sp);
                    if (p->cur_ret_type != NULL) {
                        check_assign_types(p, p->cur_ret_type, s->as.ret_stmt.expr, sp);
                    }
                }
            }
            expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after return", "insert ';'");
            return s;
        } else {
            wasmicc_cx_stmt **bstmts = NULL;
            size_t bcnt = 0u, bcap = 0u;
            wasmicc_cx_sym *rsym = NULL;
            const wasmicc_cx_sym *skip_sym = NULL;
            wasmicc_cx_stmt *ret_s, *blk;
            if (p->cur_ret_type == NULL && p->deduce_ret_auto && at_punct(p, WASMICC_CPPPUNCT_SEMI)) {
                p->deduced_ret_type = wasmicc_cx_type_prim(WASMICC_CX_VOID);
                p->cur_ret_type = p->deduced_ret_type;
            }
            if (!at_punct(p, WASMICC_CPPPUNCT_SEMI)) {
                wasmicc_cx_expr *rv = NULL;
                wasmicc_cx_expr *re = (at_punct(p, WASMICC_CPPPUNCT_LBRACE) && p->cur_ret_type != NULL)
                    ? parse_temp_or_cast(p, p->cur_ret_type, sp) : parse_expr(p);
                int prvalue_elided = 0;
                if (p->cur_ret_type == NULL && p->deduce_ret_auto) {
                    p->deduced_ret_type = deduce_return_expr_type(p, re, p->deduce_ret_auto);
                    p->cur_ret_type = p->deduced_ret_type;
                }
                if (p->cur_ret_type != NULL && wasmicc_cx_type_is_ref(p->cur_ret_type)) {
                    rv = bind_ref_arg(p, p->cur_ret_type, re, sp);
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
                    wasmicc_cx_stmt *vd_a = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
                    wasmicc_cx_expr *z = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                    wasmicc_cx_stmt *vd_t = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
                    wasmicc_cx_expr *se = alloc_expr(p, WASMICC_CXEXPR_STMT_EXPR, sp);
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
                    rv = wrap_full_expr_temps(p, re, mark, sp);
                } else if (p->cur_ret_type != NULL && cx_type_is_record(p->cur_ret_type) &&
                           re->type != NULL && wasmicc_cx_type_equal_unqual(re->type, p->cur_ret_type) &&
                           (re->is_xvalue || (re->kind == WASMICC_CXEXPR_IDENT && re->as.ident.sym != NULL &&
                                              re->as.ident.sym->kind == WASMICC_CXSYM_PARAM)) &&
                           type_needs_copy_move_ctor(p->cur_ret_type, 1)) {
                    const wasmicc_cx_type *rt = wasmicc_cx_type_unqual(p->arena, p->cur_ret_type);
                    wasmicc_cx_stmt *vd = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
                    wasmicc_cx_expr *rid = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                    wasmicc_cx_expr *rarg = re->is_xvalue ? re : make_xvalue_wrap(p, re, sp);
                    wasmicc_cx_stmt *rc;
                    rsym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
                    rsym->name = fmt_temp_name(p, "_ret", p->temp_counter++);
                    rsym->mangled_name = rsym->name;
                    rsym->type = rt;
                    rsym->kind = WASMICC_CXSYM_LOCAL;
                    vd->as.var_decl.sym = rsym;
                    append_stmt(p, &bstmts, &bcnt, &bcap, vd);
                    rid->as.ident.sym = rsym; rid->type = rt;
                    rc = emit_object_init_stmts_ex(p, make_addr_of(p, rid, sp), rt, &rarg, 1u, 1, sp);
                    if (rc != NULL) append_stmt(p, &bstmts, &bcnt, &bcap, rc);
                    p->full_temp_count = mark;
                    prvalue_elided = 1;
                } else {
                    if (p->cur_ret_type != NULL) re = coerce_for_target(p, p->cur_ret_type, re, sp);
                    rv = wrap_full_expr_temps(p, cx_decay(p, re), mark, sp);
                }
                if (p->cur_ret_type != NULL && p->cur_ret_type->kind == WASMICC_CX_VOID) {
                    if (!prvalue_elided && rv != NULL) {
                        wasmicc_cx_stmt *es = alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
                        es->as.expr_stmt.expr = rv;
                        append_stmt(p, &bstmts, &bcnt, &bcap, es);
                    }
                } else if (rsym == NULL) {
                    wasmicc_cx_stmt *vd = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
                    rsym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
                    rsym->name = fmt_temp_name(p, "_ret", p->temp_counter++);
                    rsym->mangled_name = rsym->name;
                    rsym->type = p->cur_ret_type != NULL ? p->cur_ret_type : rv->type;
                    rsym->kind = WASMICC_CXSYM_LOCAL;
                    vd->as.var_decl.sym = rsym;
                    vd->as.var_decl.init = rv;
                    append_stmt(p, &bstmts, &bcnt, &bcap, vd);
                }
            }
            expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after return", "insert ';'");
            emit_unwind_dtors_skip(p, CXSCOPE_FUNC, skip_sym, &bstmts, &bcnt, &bcap, sp);
            ret_s = alloc_stmt(p, WASMICC_CXSTMT_RETURN, sp);
            if (rsym != NULL) {
                wasmicc_cx_expr *rid = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                rid->as.ident.sym = rsym;
                rid->type = rsym->type;
                ret_s->as.ret_stmt.expr = rid;
            }
            append_stmt(p, &bstmts, &bcnt, &bcap, ret_s);
            blk = alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
            blk->as.block.stmts = bstmts;
            blk->as.block.count = bcnt;
            return blk;
        }
    }
    if (match_kw(p, WASMICC_CPPKW_BREAK)) {
        wasmicc_cx_stmt **bstmts = NULL;
        size_t bcnt = 0u, bcap = 0u;
        expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after break", "insert ';'");
        emit_unwind_dtors(p, (int)CXSCOPE_LOOP | (int)CXSCOPE_SWITCH, &bstmts, &bcnt, &bcap, sp);
        if (bcnt > 0u) {
            wasmicc_cx_stmt *blk = alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
            append_stmt(p, &bstmts, &bcnt, &bcap, alloc_stmt(p, WASMICC_CXSTMT_BREAK, sp));
            blk->as.block.stmts = bstmts; blk->as.block.count = bcnt;
            return blk;
        }
        return alloc_stmt(p, WASMICC_CXSTMT_BREAK, sp);
    }
    if (match_kw(p, WASMICC_CPPKW_CONTINUE)) {
        wasmicc_cx_stmt **bstmts = NULL;
        size_t bcnt = 0u, bcap = 0u;
        expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after continue", "insert ';'");
        emit_unwind_dtors(p, (int)CXSCOPE_LOOP, &bstmts, &bcnt, &bcap, sp);
        if (bcnt > 0u) {
            wasmicc_cx_stmt *blk = alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
            append_stmt(p, &bstmts, &bcnt, &bcap, alloc_stmt(p, WASMICC_CXSTMT_CONTINUE, sp));
            blk->as.block.stmts = bstmts; blk->as.block.count = bcnt;
            return blk;
        }
        return alloc_stmt(p, WASMICC_CXSTMT_CONTINUE, sp);
    }
    if (match_kw(p, WASMICC_CPPKW_GOTO)) {
        wasmicc_cx_stmt *s = alloc_stmt(p, WASMICC_CXSTMT_GOTO, sp);
        wasmicc_cx_stmt **bstmts = NULL;
        size_t bcnt = 0u, bcap = 0u;
        if (peek(p)->kind == WASMICC_TOK_IDENT) s->as.goto_stmt.label = advance(p)->text;
        else error_at(p, peek(p)->span, "expected label after 'goto'", NULL);
        expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after goto", "insert ';'");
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
                    emit_dtor_var_list(p, cur, &bstmts, &bcnt, &bcap, sp);
                    if (cur->kind == CXSCOPE_FUNC) break;
                }
            }
        }
        if (bcnt > 0u) {
            wasmicc_cx_stmt *blk = alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
            append_stmt(p, &bstmts, &bcnt, &bcap, s);
            blk->as.block.stmts = bstmts;
            blk->as.block.count = bcnt;
            return blk;
        }
        return s;
    }
    if (match_kw(p, WASMICC_CPPKW_IF)) {
        int is_cx = match_kw(p, WASMICC_CPPKW_CONSTEXPR);
        wasmicc_cx_stmt **init_stmts = NULL;
        size_t icnt = 0u, icap = 0u;
        wasmicc_cx_expr *cond_e = NULL;
        wasmicc_cx_stmt *cond_d = NULL;
        push_scope(p);
        expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '(' after 'if'", "insert '('");
        if (parens_have_init_semi(p)) {
            if (is_type_start(p)) {
                parse_decl_into(p, &init_stmts, &icnt, &icap);
            } else {
                wasmicc_cx_stmt *es = alloc_stmt(p, WASMICC_CXSTMT_EXPR, peek(p)->span);
                es->as.expr_stmt.expr = parse_full_expr(p);
                expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                append_stmt(p, &init_stmts, &icnt, &icap, es);
            }
        }
        cond_d = parse_cond_or_decl(p, &cond_e);
        expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
        if (is_cx) {
            int64_t cv = 0;
            wasmicc_cx_stmt *res_s = NULL;
            if (!cx_eval_int(cond_e, &cv)) cv = 0;
            if (cv != 0) {
                res_s = parse_stmt(p);
                if (match_kw(p, WASMICC_CPPKW_ELSE)) skip_stmt_balanced(p);
            } else {
                skip_stmt_balanced(p);
                if (match_kw(p, WASMICC_CPPKW_ELSE)) res_s = parse_stmt(p);
                else res_s = alloc_stmt(p, WASMICC_CXSTMT_EMPTY, sp);
            }
            pop_scope(p);
            if (icnt > 0u) {
                wasmicc_cx_stmt *blk = alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
                append_stmt(p, &init_stmts, &icnt, &icap, res_s);
                blk->as.block.stmts = init_stmts;
                blk->as.block.count = icnt;
                return blk;
            }
            return res_s;
        } else {
            wasmicc_cx_stmt *s = alloc_stmt(p, WASMICC_CXSTMT_IF, sp);
            s->as.if_stmt.cond_decl = cond_d;
            s->as.if_stmt.cond = cond_e;
            s->as.if_stmt.then_branch = parse_stmt(p);
            if (match_kw(p, WASMICC_CPPKW_ELSE)) {
                s->as.if_stmt.else_branch = parse_stmt(p);
            }
            pop_scope(p);
            if (icnt > 0u) {
                wasmicc_cx_stmt *blk = alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
                append_stmt(p, &init_stmts, &icnt, &icap, s);
                blk->as.block.stmts = init_stmts;
                blk->as.block.count = icnt;
                return blk;
            }
            return s;
        }
    }
    if (match_kw(p, WASMICC_CPPKW_WHILE)) {
        wasmicc_cx_stmt *s = alloc_stmt(p, WASMICC_CXSTMT_WHILE, sp);
        push_scope_kind(p, CXSCOPE_LOOP);
        expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '(' after 'while'", "insert '('");
        s->as.while_stmt.cond = parse_full_expr(p);
        expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
        s->as.while_stmt.body = parse_stmt(p);
        pop_scope(p);
        return s;
    }
    if (match_kw(p, WASMICC_CPPKW_DO)) {
        wasmicc_cx_stmt *s = alloc_stmt(p, WASMICC_CXSTMT_DO_WHILE, sp);
        push_scope_kind(p, CXSCOPE_LOOP);
        s->as.while_stmt.body = parse_stmt(p);
        if (!match_kw(p, WASMICC_CPPKW_WHILE)) {
            error_at(p, peek(p)->span, "expected 'while' after 'do' body", NULL);
        }
        expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
        s->as.while_stmt.cond = parse_full_expr(p);
        expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
        expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after do-while", "insert ';'");
        pop_scope(p);
        return s;
    }
    if (match_kw(p, WASMICC_CPPKW_FOR)) {
        size_t colon_pos = 0u;
        expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '(' after 'for'", "insert '('");
        if (find_range_for_colon(p, &colon_pos)) {
            size_t decl_start = p->pos;
            size_t body_pos;
            wasmicc_cx_expr *range_e, *item_e = NULL;
            const wasmicc_cx_type *rt, *rvar_ty;
            wasmicc_cx_sym *rsym;
            wasmicc_cx_stmt **outer_stmts = NULL, **body_stmts = NULL;
            size_t ocnt = 0u, ocap = 0u, bcnt = 0u, bcap = 0u;
            wasmicc_cx_stmt *for_s = alloc_stmt(p, WASMICC_CXSTMT_FOR, sp);
            wasmicc_cx_stmt *rvd = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
            wasmicc_cx_expr *rid = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
            wasmicc_cx_stmt *blk;
            cx_decl_specs lds;
            cx_declarator ldecl;
            const wasmicc_cx_type *ul_ty = wasmicc_cx_type_prim(WASMICC_CX_ULONG);

            push_scope_kind(p, CXSCOPE_LOOP);
            p->pos = colon_pos + 1u;
            p->pending_gt = 0;
            range_e = parse_expr(p);
            expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')' after range-for expression", "insert ')'");
            body_pos = p->pos;

            rt = range_e != NULL && range_e->type != NULL
                ? wasmicc_cx_type_strip_ref(range_e->type) : wasmicc_cx_type_prim(WASMICC_CX_INT);
            rvar_ty = (range_e != NULL && is_lvalue_expr(range_e))
                ? (const wasmicc_cx_type *)wasmicc_cx_type_lref(p->arena, rt) : rt;
            rsym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
            rsym->name = fmt_temp_name(p, "_rng", p->temp_counter++);
            rsym->mangled_name = rsym->name; rsym->type = rvar_ty; rsym->kind = WASMICC_CXSYM_LOCAL;
            rvd->as.var_decl.sym = rsym;
            rvd->as.var_decl.init = wasmicc_cx_type_is_ref(rvar_ty)
                ? bind_ref_arg(p, rvar_ty, range_e, sp) : range_e;
            append_stmt(p, &outer_stmts, &ocnt, &ocap, rvd);
            if (!wasmicc_cx_type_is_ref(rvar_ty) && wasmicc_cx_type_has_dtor(rvar_ty)) {
                register_scope_dtor(p, rsym, rvar_ty);
            }
            rid->as.ident.sym = rsym; rid->type = rvar_ty;
            if (wasmicc_cx_type_is_ref(rvar_ty)) {
                wasmicc_cx_expr *dr = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
                dr->as.unary.op = WASMICC_CUNOP_DEREF; dr->as.unary.operand = rid; dr->type = rt;
                rid = dr;
            }

            if (rt->kind == WASMICC_CX_ARRAY) {
                wasmicc_cx_sym *isym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
                wasmicc_cx_stmt *ivd = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
                wasmicc_cx_expr *z = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                wasmicc_cx_expr *iid = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                wasmicc_cx_expr *lim = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
                wasmicc_cx_expr *cond = alloc_expr(p, WASMICC_CXEXPR_BINARY, sp);
                wasmicc_cx_expr *step = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
                isym->name = fmt_temp_name(p, "_ri", p->temp_counter++);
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
                item_e = alloc_expr(p, WASMICC_CXEXPR_INDEX, sp);
                item_e->as.index_op.base = rid; item_e->as.index_op.index = iid;
                item_e->type = rt->elem;
            } else {
                wasmicc_cx_expr *beg_e = NULL, *end_e = NULL;
                const wasmicc_cx_member *mb = (rt->cls != NULL) ? find_member_in_hierarchy(rt, "begin", -1, NULL, NULL) : NULL;
                const wasmicc_cx_member *me = (rt->cls != NULL) ? find_member_in_hierarchy(rt, "end", -1, NULL, NULL) : NULL;
                if (mb != NULL && me != NULL) {
                    wasmicc_cx_sym **bcp = NULL, **ecp = NULL;
                    size_t bn = 0u, bcap_m = 0u, en = 0u, ecap_m = 0u;
                    collect_hierarchy_methods(rt, "begin", &bcp, &bn, &bcap_m, p->arena);
                    collect_hierarchy_methods(rt, "end", &ecp, &en, &ecap_m, p->arena);
                    beg_e = resolve_and_build_call(p, bcp, bn, make_addr_of(p, rid, sp), rt, 1, NULL, 0u, sp);
                    end_e = resolve_and_build_call(p, ecp, en, make_addr_of(p, rid, sp), rt, 1, NULL, 0u, sp);
                } else {
                    wasmicc_cx_sym **bcp = NULL, **ecp = NULL;
                    size_t bn = 0u, bcap_m = 0u, en = 0u, ecap_m = 0u;
                    collect_lexical_cands(p, "begin", &bcp, &bn, &bcap_m);
                    collect_adl_cands_for_type(p, rt, "begin", &bcp, &bn, &bcap_m);
                    collect_lexical_cands(p, "end", &ecp, &en, &ecap_m);
                    collect_adl_cands_for_type(p, rt, "end", &ecp, &en, &ecap_m);
                    beg_e = resolve_and_build_call(p, bcp, bn, NULL, NULL, 0, &rid, 1u, sp);
                    end_e = resolve_and_build_call(p, ecp, en, NULL, NULL, 0, &rid, 1u, sp);
                }
                {
                    const wasmicc_cx_type *it_ty = (beg_e != NULL && beg_e->type != NULL)
                        ? wasmicc_cx_type_unqual(p->arena, beg_e->type) : wasmicc_cx_type_ptr(p->arena, wasmicc_cx_type_prim(WASMICC_CX_INT));
                    const wasmicc_cx_type *et_ty = (end_e != NULL && end_e->type != NULL)
                        ? wasmicc_cx_type_unqual(p->arena, end_e->type) : it_ty;
                    wasmicc_cx_sym *bsym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
                    wasmicc_cx_sym *esym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
                    wasmicc_cx_stmt *bvd = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
                    wasmicc_cx_stmt *evd = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sp);
                    wasmicc_cx_expr *bid = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                    wasmicc_cx_expr *eid = alloc_expr(p, WASMICC_CXEXPR_IDENT, sp);
                    wasmicc_cx_expr *step_op = NULL, *deref_op = NULL;
                    bsym->name = fmt_temp_name(p, "_rb", p->temp_counter++);
                    bsym->mangled_name = bsym->name; bsym->type = it_ty; bsym->kind = WASMICC_CXSYM_LOCAL;
                    esym->name = fmt_temp_name(p, "_re", p->temp_counter++);
                    esym->mangled_name = esym->name; esym->type = et_ty; esym->kind = WASMICC_CXSYM_LOCAL;
                    bvd->as.var_decl.sym = bsym; bvd->as.var_decl.init = beg_e;
                    evd->as.var_decl.sym = esym; evd->as.var_decl.init = end_e;
                    append_stmt(p, &outer_stmts, &ocnt, &ocap, evd);
                    bid->as.ident.sym = bsym; bid->type = it_ty;
                    eid->as.ident.sym = esym; eid->type = et_ty;
                    for_s->as.for_stmt.init = bvd;
                    for_s->as.for_stmt.cond = build_bin_node(p, WASMICC_CBIN_NE, bid, eid, sp);
                    if (it_ty->kind == WASMICC_CX_STRUCT || it_ty->kind == WASMICC_CX_UNION) {
                        step_op = try_overloaded_op(p, "operator++", &bid, 1u, sp);
                        deref_op = try_overloaded_op(p, "operator*", &bid, 1u, sp);
                    }
                    if (step_op == NULL) {
                        step_op = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
                        step_op->as.unary.op = WASMICC_CUNOP_PRE_INC;
                        step_op->as.unary.operand = bid; step_op->type = it_ty;
                    }
                    if (deref_op == NULL) {
                        deref_op = alloc_expr(p, WASMICC_CXEXPR_UNARY, sp);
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
            parse_decl_specs(p, &lds);
            parse_declarator(p, lds.type, 0, &ldecl);
            if (lds.is_auto) ldecl.type = deduce_auto_type(p, &lds, ldecl.type, item_e);
            if (ldecl.type != NULL && wasmicc_cx_type_is_ref(ldecl.type)) {
                item_e = bind_ref_arg(p, ldecl.type, item_e, ldecl.span);
            } else if (ldecl.type != NULL && !cx_type_is_record(ldecl.type)) {
                item_e = coerce_for_target(p, ldecl.type, cx_decay(p, item_e), ldecl.span);
            }
            push_scope(p);
            {
                wasmicc_cx_sym *lsym = insert_sym(p, ldecl.name, ldecl.type, WASMICC_CXSYM_LOCAL, ldecl.span);
                wasmicc_cx_stmt *lvd = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, ldecl.span);
                wasmicc_cx_stmt *b_s;
                lvd->as.var_decl.sym = lsym;
                lvd->as.var_decl.init = item_e;
                append_stmt(p, &body_stmts, &bcnt, &bcap, lvd);
                if (wasmicc_cx_type_has_dtor(ldecl.type)) register_scope_dtor(p, lsym, ldecl.type);
                p->pos = body_pos;
                p->pending_gt = 0;
                b_s = parse_stmt(p);
                append_stmt(p, &body_stmts, &bcnt, &bcap, b_s);
                if (p->scope->dtor_count > 0u) emit_dtor_var_list(p, p->scope, &body_stmts, &bcnt, &bcap, sp);
            }
            pop_scope(p);
            {
                wasmicc_cx_stmt *fb = alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
                fb->as.block.stmts = body_stmts; fb->as.block.count = bcnt;
                for_s->as.for_stmt.body = fb;
            }
            append_stmt(p, &outer_stmts, &ocnt, &ocap, for_s);
            if (p->scope->dtor_count > 0u) emit_dtor_var_list(p, p->scope, &outer_stmts, &ocnt, &ocap, sp);
            pop_scope(p);
            blk = alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
            blk->as.block.stmts = outer_stmts; blk->as.block.count = ocnt;
            return blk;
        }
        {
            wasmicc_cx_stmt *s = alloc_stmt(p, WASMICC_CXSTMT_FOR, sp);
            push_scope_kind(p, CXSCOPE_LOOP);
            if (match_punct(p, WASMICC_CPPPUNCT_SEMI)) {
                s->as.for_stmt.init = NULL;
            } else if (is_type_start(p)) {
            wasmicc_cx_stmt **inits = NULL;
            size_t icnt = 0u, icap = 0u;
            parse_decl_into(p, &inits, &icnt, &icap);
            if (icnt == 1u) {
                s->as.for_stmt.init = inits[0];
            } else if (icnt > 1u) {
                wasmicc_cx_stmt *blk = alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
                blk->as.block.stmts = inits;
                blk->as.block.count = icnt;
                s->as.for_stmt.init = blk;
            }
        } else {
            wasmicc_cx_stmt *es = alloc_stmt(p, WASMICC_CXSTMT_EXPR, peek(p)->span);
            es->as.expr_stmt.expr = parse_full_expr(p);
            expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
            s->as.for_stmt.init = es;
        }
        if (!at_punct(p, WASMICC_CPPPUNCT_SEMI)) s->as.for_stmt.cond = parse_full_expr(p);
        expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
        if (!at_punct(p, WASMICC_CPPPUNCT_RPAREN)) s->as.for_stmt.step = parse_full_expr(p);
        expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
        s->as.for_stmt.body = parse_stmt(p);
        if (p->scope->dtor_count > 0u) {
            wasmicc_cx_stmt **bstmts = NULL;
            size_t bcnt = 0u, bcap = 0u;
            wasmicc_cx_stmt *blk = alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
            append_stmt(p, &bstmts, &bcnt, &bcap, s);
            emit_dtor_var_list(p, p->scope, &bstmts, &bcnt, &bcap, sp);
            blk->as.block.stmts = bstmts; blk->as.block.count = bcnt;
            pop_scope(p);
            return blk;
        }
        pop_scope(p);
        return s;
        }
    }
    if (match_kw(p, WASMICC_CPPKW_SWITCH)) {
        wasmicc_cx_stmt *s = alloc_stmt(p, WASMICC_CXSTMT_SWITCH, sp);
        wasmicc_cx_stmt **init_stmts = NULL;
        size_t icnt = 0u, icap = 0u;
        push_scope_kind(p, CXSCOPE_SWITCH);
        expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '(' after 'switch'", "insert '('");
        if (parens_have_init_semi(p)) {
            if (is_type_start(p)) {
                parse_decl_into(p, &init_stmts, &icnt, &icap);
            } else {
                wasmicc_cx_stmt *es = alloc_stmt(p, WASMICC_CXSTMT_EXPR, peek(p)->span);
                es->as.expr_stmt.expr = parse_full_expr(p);
                expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                append_stmt(p, &init_stmts, &icnt, &icap, es);
            }
        }
        s->as.switch_stmt.expr = parse_full_expr(p);
        expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
        s->as.switch_stmt.body = parse_stmt(p);
        pop_scope(p);
        if (icnt > 0u) {
            wasmicc_cx_stmt *blk = alloc_stmt(p, WASMICC_CXSTMT_BLOCK, sp);
            append_stmt(p, &init_stmts, &icnt, &icap, s);
            blk->as.block.stmts = init_stmts;
            blk->as.block.count = icnt;
            return blk;
        }
        return s;
    }
    if (match_kw(p, WASMICC_CPPKW_CASE)) {
        wasmicc_cx_stmt *s = alloc_stmt(p, WASMICC_CXSTMT_CASE, sp);
        wasmicc_cx_expr *ce = parse_cond(p);
        int64_t cv = 0;
        if (!cx_eval_int(ce, &cv)) error_always(p, ce->span, "case value is not an integer constant", NULL);
        expect_punct(p, WASMICC_CPPPUNCT_COLON, "expected ':' after case", "insert ':'");
        s->as.case_stmt.val = cv;
        s->as.case_stmt.stmt = parse_stmt(p);
        return s;
    }
    if (match_kw(p, WASMICC_CPPKW_DEFAULT)) {
        wasmicc_cx_stmt *s = alloc_stmt(p, WASMICC_CXSTMT_CASE, sp);
        expect_punct(p, WASMICC_CPPPUNCT_COLON, "expected ':' after default", "insert ':'");
        s->as.case_stmt.is_default = 1;
        s->as.case_stmt.stmt = parse_stmt(p);
        return s;
    }
    if (t->kind == WASMICC_TOK_IDENT && peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
        peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_COLON) {
        wasmicc_cx_stmt *s = alloc_stmt(p, WASMICC_CXSTMT_LABEL, sp);
        const char *lname = advance(p)->text;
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
        advance(p); /* ':' */
        s->as.label_stmt.stmt = parse_stmt(p);
        return s;
    }
    {
        wasmicc_cx_stmt *s = alloc_stmt(p, WASMICC_CXSTMT_EXPR, sp);
        s->as.expr_stmt.expr = parse_full_expr(p);
        expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after expression", "insert ';'");
        return s;
    }
}

static void parse_decl_into(cx_parser *p, wasmicc_cx_stmt ***stmts, size_t *cnt, size_t *cap)
{
    cx_decl_specs ds;
    parse_decl_specs(p, &ds);
    if (match_punct(p, WASMICC_CPPPUNCT_SEMI)) return;
    /* Structured binding: [const] auto [&|&&] [a, b, ...] = expr; */
    if (ds.is_auto &&
        (at_punct(p, WASMICC_CPPPUNCT_LBRACKET) ||
         ((at_punct(p, WASMICC_CPPPUNCT_AMP) || at_punct(p, WASMICC_CPPPUNCT_ANDAND)) &&
          peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
          peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LBRACKET))) {
        int sb_ref = match_punct(p, WASMICC_CPPPUNCT_AMP) ? 1 : (match_punct(p, WASMICC_CPPPUNCT_ANDAND) ? 2 : 0);
        wasmicc_span sb_sp = peek(p)->span;
        const char *names[32];
        wasmicc_span nspans[32];
        size_t ncnt = 0u, k;
        wasmicc_cx_expr *init = NULL, *base_e;
        const wasmicc_cx_type *decl_stub = (sb_ref == 1) ? (const wasmicc_cx_type *)wasmicc_cx_type_lref(p->arena, ds.type)
            : (sb_ref == 2 ? (const wasmicc_cx_type *)wasmicc_cx_type_rref(p->arena, ds.type) : NULL);
        const wasmicc_cx_type *sb_ty, *raw_ty;
        wasmicc_cx_sym *sb_sym;
        wasmicc_cx_stmt *sb_vd;

        advance(p); /* '[' */
        while (!at_eof(p) && !at_punct(p, WASMICC_CPPPUNCT_RBRACKET)) {
            if (peek(p)->kind == WASMICC_TOK_IDENT && ncnt < 32u) {
                nspans[ncnt] = peek(p)->span;
                names[ncnt++] = advance(p)->text;
            } else {
                break;
            }
            if (!match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
        }
        expect_punct(p, WASMICC_CPPPUNCT_RBRACKET, "expected ']' in structured binding", "insert ']'");
        if (match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
            init = parse_assign(p);
        } else if (match_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
            init = parse_assign(p);
            expect_punct(p, WASMICC_CPPPUNCT_RBRACE, "expected '}'", "insert '}'");
        }
        if (sb_ref == 0 && init != NULL && init->type != NULL && init->type->kind == WASMICC_CX_ARRAY) {
            sb_ty = init->type;
            raw_ty = sb_ty;
        } else {
            sb_ty = deduce_auto_type(p, &ds, decl_stub, init);
            raw_ty = wasmicc_cx_type_strip_ref(sb_ty);
        }
        int copy_arr = (sb_ref == 0 && raw_ty != NULL && raw_ty->kind == WASMICC_CX_ARRAY &&
                        init != NULL && init->kind != WASMICC_CXEXPR_INIT_LIST);
        if (wasmicc_cx_type_is_ref(sb_ty) && init != NULL) {
            init = bind_ref_arg(p, sb_ty, init, sb_sp);
        }
        sb_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        sb_sym->name = fmt_temp_name(p, "_sb", p->temp_counter++);
        sb_sym->mangled_name = sb_sym->name; sb_sym->type = sb_ty; sb_sym->kind = WASMICC_CXSYM_LOCAL;
        sb_vd = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sb_sp);
        sb_vd->as.var_decl.sym = sb_sym;
        if (copy_arr && raw_ty->elem != NULL && raw_ty->array_len > 0u) {
            const wasmicc_cx_type *pt = wasmicc_cx_type_ptr(p->arena, raw_ty->elem);
            wasmicc_cx_sym *psym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
            wasmicc_cx_stmt *pvd = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, sb_sp);
            wasmicc_cx_expr *pid = alloc_expr(p, WASMICC_CXEXPR_IDENT, sb_sp);
            uint32_t esz = (raw_ty->elem->c_type != NULL && raw_ty->elem->c_type->size > 0u)
                ? raw_ty->elem->c_type->size : 4u;
            wasmicc_cx_expr *ail = alloc_expr(p, WASMICC_CXEXPR_INIT_LIST, sb_sp);
            wasmicc_cx_init_item *ait = (wasmicc_cx_init_item *)wasmicc_arena_calloc(
                p->arena, raw_ty->array_len, sizeof(wasmicc_cx_init_item));
            psym->name = fmt_temp_name(p, "_sbp", p->temp_counter++);
            psym->mangled_name = psym->name; psym->type = pt; psym->kind = WASMICC_CXSYM_LOCAL;
            pvd->as.var_decl.sym = psym; pvd->as.var_decl.init = cx_decay(p, init);
            append_stmt(p, stmts, cnt, cap, pvd);
            pid->as.ident.sym = psym; pid->type = pt;
            for (k = 0u; k < raw_ty->array_len; ++k) {
                wasmicc_cx_expr *ix = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sb_sp);
                wasmicc_cx_expr *ie = alloc_expr(p, WASMICC_CXEXPR_INDEX, sb_sp);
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
        append_stmt(p, stmts, cnt, cap, sb_vd);
        if (!wasmicc_cx_type_is_ref(sb_ty) && wasmicc_cx_type_has_dtor(sb_ty)) {
            register_scope_dtor(p, sb_sym, sb_ty);
        }

        base_e = alloc_expr(p, WASMICC_CXEXPR_IDENT, sb_sp);
        base_e->as.ident.sym = sb_sym; base_e->type = sb_ty;
        if (wasmicc_cx_type_is_ref(sb_ty)) {
            wasmicc_cx_expr *dr = alloc_expr(p, WASMICC_CXEXPR_UNARY, sb_sp);
            dr->as.unary.op = WASMICC_CUNOP_DEREF; dr->as.unary.operand = base_e; dr->type = raw_ty;
            base_e = dr;
        }

        for (k = 0u; k < ncnt; ++k) {
            wasmicc_cx_expr *elem_e = NULL;
            const wasmicc_cx_type *ety = wasmicc_cx_type_prim(WASMICC_CX_INT);
            if (raw_ty != NULL && raw_ty->kind == WASMICC_CX_ARRAY) {
                wasmicc_cx_expr *ix = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, nspans[k]);
                ix->as.int_lit.val = (int64_t)k; ix->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                ety = raw_ty->elem;
                elem_e = alloc_expr(p, WASMICC_CXEXPR_INDEX, nspans[k]);
                elem_e->as.index_op.base = base_e; elem_e->as.index_op.index = ix;
                elem_e->type = ety;
            } else if (raw_ty != NULL && raw_ty->c_type != NULL &&
                       k < raw_ty->c_type->field_count && k < raw_ty->field_count) {
                ety = raw_ty->field_types[k];
                elem_e = alloc_expr(p, WASMICC_CXEXPR_MEMBER, nspans[k]);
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
                    binit = bind_ref_arg(p, bty, elem_e, nspans[k]);
                } else if (ds.auto_const) {
                    bty = wasmicc_cx_type_qual(p->arena, bty, 1, 0);
                }
                bsym = insert_sym(p, names[k], bty, WASMICC_CXSYM_LOCAL, nspans[k]);
                bvd = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, nspans[k]);
                bvd->as.var_decl.sym = bsym; bvd->as.var_decl.init = binit;
                append_stmt(p, stmts, cnt, cap, bvd);
            }
        }
        expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after structured binding", "insert ';'");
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
        parse_declarator(p, ds.type, 0, &decl);
        if (decl.name == NULL) break;
        if (ds.is_typedef) {
            insert_sym(p, decl.name, decl.type, WASMICC_CXSYM_TYPEDEF, decl.span);
        } else {
            int is_cls_ty = (decl.type != NULL &&
                             (decl.type->kind == WASMICC_CX_STRUCT || decl.type->kind == WASMICC_CX_UNION));
            int cls_has_ctor = (is_cls_ty && decl.type->cls != NULL &&
                                (decl.type->cls->has_user_ctor || decl.type->cls->def_ctor_sym != NULL));
            if (is_cls_ty && decl.type->cls != NULL && decl.type->cls->is_abstract) {
                error_always(p, decl.span, "cannot declare variable of abstract class type", NULL);
            }
            if (match_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
                has_paren = 1;
                while (!at_eof(p) && !at_punct(p, WASMICC_CPPPUNCT_RPAREN)) {
                    wasmicc_cx_expr *a = parse_assign(p);
                    if (cacnt == cacap) {
                        size_t nc = cacap == 0u ? 4u : cacap * 2u;
                        wasmicc_cx_expr **na = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_expr *));
                        if (cacnt > 0u) memcpy(na, cargs, cacnt * sizeof(wasmicc_cx_expr *));
                        cargs = na; cacap = nc;
                    }
                    cargs[cacnt++] = a;
                    if (!match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
                }
                expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
                if (ds.ctad_td != NULL) {
                    const wasmicc_cx_type *ct = deduce_ctad_class(p, ds.ctad_td, cargs, cacnt, decl.span);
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
                       match_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                has_paren = 1;
                while (!at_eof(p) && !at_punct(p, WASMICC_CPPPUNCT_RBRACE)) {
                    wasmicc_cx_expr *a = parse_assign(p);
                    if (cacnt == cacap) {
                        size_t nc = cacap == 0u ? 4u : cacap * 2u;
                        wasmicc_cx_expr **na = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_expr *));
                        if (cacnt > 0u) memcpy(na, cargs, cacnt * sizeof(wasmicc_cx_expr *));
                        cargs = na; cacap = nc;
                    }
                    cargs[cacnt++] = a;
                    if (!match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
                }
                expect_punct(p, WASMICC_CPPPUNCT_RBRACE, "expected '}'", "insert '}'");
                if (ds.ctad_td != NULL) {
                    const wasmicc_cx_type *ct = deduce_ctad_class(p, ds.ctad_td, cargs, cacnt, decl.span);
                    if (ct != NULL) {
                        decl.type = ct; is_cls_ty = 1;
                        cls_has_ctor = (ct->cls != NULL && (ct->cls->has_user_ctor || ct->cls->def_ctor_sym != NULL));
                    }
                }
            } else if (match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
                init = parse_initializer(p, &decl.type);
                if (ds.ctad_td != NULL && init != NULL && init->type != NULL) {
                    decl.type = init->type;
                    is_cls_ty = (decl.type->kind == WASMICC_CX_STRUCT || decl.type->kind == WASMICC_CX_UNION);
                    cls_has_ctor = (is_cls_ty && decl.type->cls != NULL &&
                                    (decl.type->cls->has_user_ctor || decl.type->cls->def_ctor_sym != NULL));
                }
            } else if (at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                has_brace = 1;
                init = parse_initializer(p, &decl.type);
            } else if (cls_has_ctor) {
                has_paren = 1;
            }
            if (ds.is_auto) {
                decl.type = deduce_auto_type(p, &ds, decl.type, init);
            } else if (init != NULL && decl.type != NULL && !wasmicc_cx_type_is_ref(decl.type)) {
                if (!(is_cls_ty && !has_paren && !has_brace && decl.type->cls != NULL &&
                      init->kind != WASMICC_CXEXPR_INIT_LIST)) {
                    init = cx_decay(p, coerce_for_target(p, decl.type, init, decl.span));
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
                    wasmicc_cx_stmt *vd_a = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, decl.span);
                    wasmicc_cx_expr *z = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, decl.span);
                    wasmicc_cx_stmt *vd_t = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, decl.span);
                    z->as.int_lit.val = 0;
                    z->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                    vd_a->as.var_decl.sym = it->active_sym;
                    vd_a->as.var_decl.init = z;
                    append_stmt(p, stmts, cnt, cap, vd_a);
                    vd_t->as.var_decl.sym = it->sym;
                    append_stmt(p, stmts, cnt, cap, vd_t);
                    register_scope_dtor(p, it->sym, it->ty);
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
                        wasmicc_cx_stmt *vd_a = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, decl.span);
                        wasmicc_cx_expr *z = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, decl.span);
                        wasmicc_cx_stmt *vd_t = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, decl.span);
                        z->as.int_lit.val = 0;
                        z->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                        vd_a->as.var_decl.sym = it->active_sym;
                        vd_a->as.var_decl.init = z;
                        vd_t->as.var_decl.sym = it->sym;
                        append_stmt(p, stmts, cnt, cap, vd_a);
                        append_stmt(p, stmts, cnt, cap, vd_t);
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
                    init = wrap_full_expr_temps(p, init, mark, decl.span);
                }
            }
            if (decl.type != NULL && wasmicc_cx_type_is_ref(decl.type) && init != NULL) {
                init = bind_ref_arg(p, decl.type, init, decl.span);
            }
            sym = insert_sym(p, decl.name, decl.type, WASMICC_CXSYM_LOCAL, decl.span);
            if (sym != NULL) {
                sym->is_static = ds.is_static;
                sym->is_extern = ds.is_extern;
                sym->is_constexpr = ds.is_constexpr;
                if (decl.type != NULL && decl.type->is_const && init != NULL &&
                    cx_eval_int(init, &sym->const_int_val)) {
                    sym->has_const_int = 1;
                    if (ds.is_constexpr && init->kind != WASMICC_CXEXPR_INT_LIT &&
                        !wasmicc_cx_type_is_ref(decl.type) && !is_cls_ty) {
                        wasmicc_cx_expr *lit = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, decl.span);
                        lit->as.int_lit.val = sym->const_int_val;
                        lit->type = wasmicc_cx_type_unqual(p->arena, decl.type);
                        init = lit;
                    }
                }
            }
            if (ds.is_static && (has_paren || (is_cls_ty && wasmicc_cx_type_has_dtor(decl.type)) ||
                                 (init != NULL && ((is_cls_ty && !has_brace) || !is_static_init_const(init))))) {
                wasmicc_cx_decl *gd = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
                wasmicc_cx_sym *gsym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
                wasmicc_cx_stmt *vd_g = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, decl.span);
                wasmicc_cx_expr *zero = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, decl.span);
                wasmicc_cx_expr *gid = alloc_expr(p, WASMICC_CXEXPR_IDENT, decl.span);
                wasmicc_cx_expr *not_g = alloc_expr(p, WASMICC_CXEXPR_UNARY, decl.span);
                wasmicc_cx_stmt **if_body = NULL;
                size_t ibcnt = 0u, ibcap = 0u;
                wasmicc_cx_stmt *set_g = alloc_stmt(p, WASMICC_CXSTMT_EXPR, decl.span);
                wasmicc_cx_expr *asn_g = alloc_expr(p, WASMICC_CXEXPR_BINARY, decl.span);
                wasmicc_cx_expr *one = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, decl.span);
                wasmicc_cx_stmt *if_s = alloc_stmt(p, WASMICC_CXSTMT_IF, decl.span);
                wasmicc_cx_stmt *blk = alloc_stmt(p, WASMICC_CXSTMT_BLOCK, decl.span);
                const wasmicc_cx_type *char_ty = wasmicc_cx_type_prim(WASMICC_CX_CHAR);

                if (sym != NULL) {
                    sym->kind = WASMICC_CXSYM_GLOBAL;
                    sym->is_static = 1;
                    sym->mangled_name = fmt_temp_name(p, "__wasmicc_lstat_", p->temp_counter++);
                }
                gd->kind = WASMICC_CXDECL_GLOBAL_VAR;
                gd->sym = sym;
                gd->span = decl.span;
                gd->init = NULL;
                if (p->cur_tu != NULL && p->cur_tu_cap != NULL) {
                    append_tu_decl(p, p->cur_tu, gd, p->cur_tu_cap);
                }

                gsym->name = fmt_temp_name(p, "_guard_", p->temp_counter++);
                gsym->mangled_name = gsym->name;
                gsym->type = char_ty;
                gsym->kind = WASMICC_CXSYM_LOCAL;
                gsym->is_static = 1;
                zero->as.int_lit.val = 0; zero->type = char_ty;
                vd_g->as.var_decl.sym = gsym;
                vd_g->as.var_decl.init = zero;
                append_stmt(p, stmts, cnt, cap, vd_g);

                gid->as.ident.sym = gsym; gid->type = char_ty;
                one->as.int_lit.val = 1; one->type = char_ty;
                asn_g->as.binary.op = WASMICC_CBIN_ASSIGN; asn_g->as.binary.lhs = gid; asn_g->as.binary.rhs = one; asn_g->type = char_ty;
                set_g->as.expr_stmt.expr = asn_g;
                append_stmt(p, &if_body, &ibcnt, &ibcap, set_g);

                if (has_paren && cls_has_ctor) {
                    wasmicc_cx_expr *sid = alloc_expr(p, WASMICC_CXEXPR_IDENT, decl.span);
                    wasmicc_cx_stmt *cs;
                    sid->as.ident.sym = sym; sid->type = decl.type;
                    cs = emit_object_init_stmts(p, make_addr_of(p, sid, decl.span), decl.type, cargs, cacnt, decl.span);
                    if (cs != NULL) append_stmt(p, &if_body, &ibcnt, &ibcap, cs);
                } else if (init != NULL) {
                    wasmicc_cx_expr *sid = alloc_expr(p, WASMICC_CXEXPR_IDENT, decl.span);
                    wasmicc_cx_expr *asn = alloc_expr(p, WASMICC_CXEXPR_BINARY, decl.span);
                    wasmicc_cx_stmt *es = alloc_stmt(p, WASMICC_CXSTMT_EXPR, decl.span);
                    sid->as.ident.sym = sym; sid->type = decl.type;
                    asn->as.binary.op = WASMICC_CBIN_ASSIGN; asn->as.binary.lhs = sid; asn->as.binary.rhs = init; asn->type = decl.type;
                    es->as.expr_stmt.expr = asn;
                    append_stmt(p, &if_body, &ibcnt, &ibcap, es);
                }
                if (wasmicc_cx_type_has_dtor(decl.type)) {
                    wasmicc_cx_sym *dsym = synth_global_dtor_fn(p, sym, decl.type, decl.span);
                    wasmicc_cx_expr **aa = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_expr *));
                    wasmicc_cx_expr *did = alloc_expr(p, WASMICC_CXEXPR_IDENT, decl.span);
                    wasmicc_cx_stmt *ae = alloc_stmt(p, WASMICC_CXSTMT_EXPR, decl.span);
                    did->as.ident.sym = dsym; did->type = dsym->type;
                    aa[0] = make_addr_of(p, did, decl.span);
                    ae->as.expr_stmt.expr = make_call_expr(p, get_rt_atexit(p), aa, 1u, decl.span);
                    append_stmt(p, &if_body, &ibcnt, &ibcap, ae);
                }
                blk->as.block.stmts = if_body; blk->as.block.count = ibcnt;
                not_g->as.unary.op = WASMICC_CUNOP_NOT; not_g->as.unary.operand = gid; not_g->type = wasmicc_cx_type_prim(WASMICC_CX_BOOL);
                if_s->as.if_stmt.cond = not_g; if_s->as.if_stmt.then_branch = blk;
                append_stmt(p, stmts, cnt, cap, if_s);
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
                    } else if ((is_lvalue_expr(init) || init->is_xvalue) &&
                               (type_needs_copy_move_ctor(decl.type, init->is_xvalue) ||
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
                            it->value != NULL && (is_lvalue_expr(it->value) || it->value->is_xvalue) &&
                            type_needs_copy_move_ctor(it->target_type, it->value->is_xvalue)) {
                            brace_lval_init = 1;
                            break;
                        }
                    }
                }
                wasmicc_cx_stmt *vd = alloc_stmt(p, WASMICC_CXSTMT_VAR_DECL, decl.span);
                vd->as.var_decl.sym = sym;
                vd->as.var_decl.init = (has_paren || arr_ctor_init || copy_init_arg != NULL || brace_lval_init) ? NULL : init;
                append_stmt(p, stmts, cnt, cap, vd);
                if (ds.is_constexpr && sym != NULL && is_cls_ty && !has_paren &&
                    init != NULL && init->kind == WASMICC_CXEXPR_INIT_LIST) {
                    ce_eval_const_struct(p->arena, sym, decl.type, NULL, init);
                }
                if (has_paren && cls_has_ctor) {
                    wasmicc_cx_expr *sid = alloc_expr(p, WASMICC_CXEXPR_IDENT, decl.span);
                    wasmicc_cx_stmt *cs;
                    sid->as.ident.sym = sym; sid->type = decl.type;
                    cs = emit_object_init_stmts(p, make_addr_of(p, sid, decl.span), decl.type, cargs, cacnt, decl.span);
                    if (ds.is_constexpr && cs != NULL) ce_eval_const_struct(p->arena, sym, decl.type, cs, NULL);
                    if (cs != NULL) append_stmt(p, stmts, cnt, cap, cs);
                } else if (copy_init_arg != NULL) {
                    wasmicc_cx_expr *sid = alloc_expr(p, WASMICC_CXEXPR_IDENT, decl.span);
                    wasmicc_cx_stmt *cs;
                    sid->as.ident.sym = sym; sid->type = decl.type;
                    cs = emit_object_init_stmts_ex(
                        p, make_addr_of(p, sid, decl.span), decl.type, &copy_init_arg, 1u, 0, decl.span);
                    if (cs != NULL) append_stmt(p, stmts, cnt, cap, cs);
                } else if (brace_lval_init) {
                    size_t bi;
                    for (bi = 0u; bi < init->as.init_list.item_count; ++bi) {
                        const wasmicc_cx_init_item *it = &init->as.init_list.items[bi];
                        wasmicc_cx_expr *sid = alloc_expr(p, WASMICC_CXEXPR_IDENT, decl.span);
                        wasmicc_cx_expr *mem = alloc_expr(p, WASMICC_CXEXPR_MEMBER, decl.span);
                        sid->as.ident.sym = sym; sid->type = decl.type;
                        if (it->field != NULL && it->field->name != NULL) {
                            mem->as.member.base = sid;
                            mem->as.member.field_name = it->field->name;
                            mem->as.member.field = it->field;
                            mem->type = it->target_type;
                            if (it->target_type != NULL && cx_type_is_record(it->target_type) &&
                                it->value != NULL && type_needs_copy_move_ctor(it->target_type, it->value->is_xvalue)) {
                                wasmicc_cx_expr *iv = it->value;
                                wasmicc_cx_stmt *cs = emit_object_init_stmts_ex(
                                    p, make_addr_of(p, mem, decl.span), it->target_type, &iv, 1u, 0, decl.span);
                                if (cs != NULL) append_stmt(p, stmts, cnt, cap, cs);
                            } else if (it->value != NULL) {
                                wasmicc_cx_expr *asn = alloc_expr(p, WASMICC_CXEXPR_BINARY, decl.span);
                                wasmicc_cx_stmt *es = alloc_stmt(p, WASMICC_CXSTMT_EXPR, decl.span);
                                asn->as.binary.op = WASMICC_CBIN_ASSIGN; asn->as.binary.lhs = mem; asn->as.binary.rhs = it->value;
                                asn->type = it->target_type; es->as.expr_stmt.expr = asn;
                                append_stmt(p, stmts, cnt, cap, es);
                            }
                        }
                    }
                } else if (arr_ctor_init) {
                    uint32_t k;
                    for (k = 0u; k < decl.type->array_len; ++k) {
                        wasmicc_cx_expr *sid = alloc_expr(p, WASMICC_CXEXPR_IDENT, decl.span);
                        wasmicc_cx_expr *idx = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, decl.span);
                        wasmicc_cx_expr *el = alloc_expr(p, WASMICC_CXEXPR_INDEX, decl.span);
                        wasmicc_cx_expr *iv = (k < init->as.init_list.item_count)
                            ? init->as.init_list.items[k].value : NULL;
                        wasmicc_cx_stmt *cs;
                        sid->as.ident.sym = sym; sid->type = decl.type;
                        idx->as.int_lit.val = (int64_t)k; idx->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                        el->as.index_op.base = sid; el->as.index_op.index = idx; el->type = decl.type->elem;
                        cs = emit_object_init_stmts(
                            p, make_addr_of(p, el, decl.span), decl.type->elem,
                            iv != NULL ? &iv : NULL, iv != NULL ? 1u : 0u, decl.span);
                        if (cs != NULL) append_stmt(p, stmts, cnt, cap, cs);
                    }
                } else if (!has_brace && init == NULL && decl.type != NULL &&
                           decl.type->kind == WASMICC_CX_ARRAY && decl.type->array_len > 0u &&
                           decl.type->elem != NULL &&
                           (decl.type->elem->kind == WASMICC_CX_STRUCT || decl.type->elem->kind == WASMICC_CX_UNION) &&
                           decl.type->elem->cls != NULL &&
                           (decl.type->elem->cls->has_user_ctor || decl.type->elem->cls->def_ctor_sym != NULL)) {
                    uint32_t k;
                    for (k = 0u; k < decl.type->array_len; ++k) {
                        wasmicc_cx_expr *sid = alloc_expr(p, WASMICC_CXEXPR_IDENT, decl.span);
                        wasmicc_cx_expr *idx = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, decl.span);
                        wasmicc_cx_expr *el = alloc_expr(p, WASMICC_CXEXPR_INDEX, decl.span);
                        wasmicc_cx_stmt *cs;
                        sid->as.ident.sym = sym; sid->type = decl.type;
                        idx->as.int_lit.val = (int64_t)k; idx->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                        el->as.index_op.base = sid; el->as.index_op.index = idx; el->type = decl.type->elem;
                        cs = emit_object_init_stmts(
                            p, make_addr_of(p, el, decl.span), decl.type->elem, NULL, 0u, decl.span);
                        if (cs != NULL) append_stmt(p, stmts, cnt, cap, cs);
                    }
                }
                if (!ds.is_static && wasmicc_cx_type_has_dtor(decl.type)) {
                    register_scope_dtor(p, sym, decl.type);
                }
                if (decl_temp_cnt > 0u) {
                    size_t ti;
                    for (ti = decl_temp_cnt; ti > 0u; --ti) {
                        const cx_temp_item *it = &decl_temps[ti - 1u];
                        wasmicc_cx_expr *a_id, *t_id;
                        wasmicc_cx_stmt *d_s, *if_s;
                        if (decl_temp_elided != NULL && decl_temp_elided[ti - 1u]) continue;
                        a_id = alloc_expr(p, WASMICC_CXEXPR_IDENT, decl.span);
                        t_id = alloc_expr(p, WASMICC_CXEXPR_IDENT, decl.span);
                        a_id->as.ident.sym = it->active_sym;
                        a_id->type = wasmicc_cx_type_prim(WASMICC_CX_INT);
                        t_id->as.ident.sym = it->sym;
                        t_id->type = it->ty;
                        d_s = emit_dtor_call_stmt(p, make_addr_of(p, t_id, decl.span), it->ty, decl.span);
                        if (d_s != NULL) {
                            if_s = alloc_stmt(p, WASMICC_CXSTMT_IF, decl.span);
                            if_s->as.if_stmt.cond = a_id;
                            if_s->as.if_stmt.then_branch = d_s;
                            append_stmt(p, stmts, cnt, cap, if_s);
                        }
                    }
                }
            }
        }
        if (!match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
    }
    expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after declaration", "insert ';'");
}

static wasmicc_cx_stmt *parse_block(cx_parser *p)
{
    wasmicc_cx_stmt *blk = alloc_stmt(p, WASMICC_CXSTMT_BLOCK, peek(p)->span);
    wasmicc_cx_stmt **stmts = NULL;
    size_t cnt = 0u, cap = 0u;

    expect_punct(p, WASMICC_CPPPUNCT_LBRACE, "expected '{'", "insert '{'");
    push_scope(p);
    while (!at_eof(p) && !at_punct(p, WASMICC_CPPPUNCT_RBRACE)) {
        size_t loop_start = p->pos;
        skip_attributes(p);
        if (at_punct(p, WASMICC_CPPPUNCT_RBRACE)) break;
        if (at_kw(p, WASMICC_CPPKW_USING)) {
            parse_using(p);
        } else if (at_kw(p, WASMICC_CPPKW_STATIC_ASSERT)) {
            parse_static_assert(p);
        } else if (is_type_start(p)) {
            parse_decl_into(p, &stmts, &cnt, &cap);
        } else {
            append_stmt(p, &stmts, &cnt, &cap, parse_stmt(p));
        }
        if (p->panic) sync_stmt(p);
        if (p->pos == loop_start && !at_eof(p)) advance(p);
    }
    expect_punct(p, WASMICC_CPPPUNCT_RBRACE, "expected '}'", "insert '}'");
    if (p->scope != NULL && p->scope->dtor_count > 0u) {
        int last_jumps = (cnt > 0u &&
                          (stmts[cnt - 1u]->kind == WASMICC_CXSTMT_RETURN ||
                           stmts[cnt - 1u]->kind == WASMICC_CXSTMT_BREAK ||
                           stmts[cnt - 1u]->kind == WASMICC_CXSTMT_CONTINUE ||
                           stmts[cnt - 1u]->kind == WASMICC_CXSTMT_GOTO));
        if (!last_jumps) {
            emit_dtor_var_list(p, p->scope, &stmts, &cnt, &cap, peek_n(p, -1)->span);
        }
    }
    pop_scope(p);
    blk->as.block.stmts = stmts;
    blk->as.block.count = cnt;
    return blk;
}

/* ---------- Top-Level Declarations ---------- */

static void append_tu_decl(cx_parser *p, wasmicc_cx_tu *tu, wasmicc_cx_decl *d, size_t *cap)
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

static int is_static_init_const(const wasmicc_cx_expr *e)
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
        return is_static_init_const(e->as.cast.expr);
    case WASMICC_CXEXPR_UNARY:
        return e->as.unary.op == WASMICC_CUNOP_ADDR && e->as.unary.operand != NULL &&
               e->as.unary.operand->kind == WASMICC_CXEXPR_IDENT;
    case WASMICC_CXEXPR_INIT_LIST:
        for (i = 0u; i < e->as.init_list.item_count; ++i) {
            if (!is_static_init_const(e->as.init_list.items[i].value)) return 0;
        }
        return 1;
    default:
        return 0;
    }
}

static wasmicc_cx_member *match_class_ctor_decl(const wasmicc_cx_type *rec, const wasmicc_cx_type *fty)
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

static wasmicc_cx_member *match_class_method_decl(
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

static wasmicc_cx_sym *lookup_func_by_mangled(const cx_scope *s, const char *mname)
{
    size_t i;
    if (s == NULL || mname == NULL) return NULL;
    for (i = s->sym_count; i > 0u; --i) {
        wasmicc_cx_sym *sym = s->syms[i - 1u];
        if (sym->kind == WASMICC_CXSYM_FUNC && sym->mangled_name != NULL &&
            strcmp(sym->mangled_name, mname) == 0) {
            return sym;
        }
    }
    return NULL;
}

static void parse_top_decl(cx_parser *p, wasmicc_cx_tu *tu, size_t *tu_cap)
{
    skip_attributes(p);
    if (match_punct(p, WASMICC_CPPPUNCT_SEMI)) return;

    if (at_kw(p, WASMICC_CPPKW_USING)) {
        parse_using(p);
        return;
    }
    if (at_kw(p, WASMICC_CPPKW_STATIC_ASSERT)) {
        parse_static_assert(p);
        return;
    }
    if (at_kw(p, WASMICC_CPPKW_TEMPLATE)) {
        parse_template_decl(p, tu, tu_cap);
        return;
    }

    /* Out-of-class constructor C::C(...) or destructor C::~C() */
    if (peek(p)->kind == WASMICC_TOK_IDENT && peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
        peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_COLONCOLON) {
        wasmicc_cx_type *rec = lookup_tag(p, peek(p)->text);
        if (rec != NULL && rec->cls != NULL &&
            ((peek_n(p, 2u)->kind == WASMICC_TOK_PUNCT && peek_n(p, 2u)->subkind == WASMICC_CPPPUNCT_TILDE) ||
             (peek_n(p, 2u)->kind == WASMICC_TOK_IDENT && rec->tag != NULL &&
              strcmp(peek_n(p, 2u)->text, rec->tag) == 0))) {
            advance(p); /* C */
            advance(p); /* :: */
            if (match_punct(p, WASMICC_CPPPUNCT_TILDE)) {
                wasmicc_cx_member *dm = find_class_member(rec, rec->tag, WASMICC_CXMEM_DTOR);
                if (peek(p)->kind == WASMICC_TOK_IDENT) advance(p);
                expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
                if (at_kw(p, WASMICC_CPPKW_VOID)) advance(p);
                expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
                if (dm != NULL && at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                    skip_braced_range(p, &dm->body_start, &dm->body_end);
                    parse_method_body(p, rec, dm);
                } else {
                    expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                }
                return;
            } else {
                cx_declarator cdecl;
                wasmicc_cx_member *cm;
                parse_declarator(p, wasmicc_cx_type_prim(WASMICC_CX_VOID), 0, &cdecl);
                cm = match_class_ctor_decl(rec, cdecl.type);
                if (cm != NULL) {
                    cm->param_names = cdecl.param_names;
                    cm->param_count = cdecl.param_count;
                    if (match_punct(p, WASMICC_CPPPUNCT_COLON)) {
                        cm->init_start = p->pos;
                        while (!at_eof(p) && !at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                            if (peek(p)->kind == WASMICC_TOK_IDENT) advance(p);
                            if (at_punct(p, WASMICC_CPPPUNCT_LPAREN)) skip_balanced_any_parens(p, WASMICC_CPPPUNCT_LPAREN, WASMICC_CPPPUNCT_RPAREN);
                            else if (at_punct(p, WASMICC_CPPPUNCT_LBRACE)) skip_balanced_any_parens(p, WASMICC_CPPPUNCT_LBRACE, WASMICC_CPPPUNCT_RBRACE);
                            else advance(p);
                            match_punct(p, WASMICC_CPPPUNCT_COMMA);
                        }
                        cm->init_end = p->pos;
                    }
                    if (at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                        skip_braced_range(p, &cm->body_start, &cm->body_end);
                        parse_method_body(p, rec, cm);
                    } else {
                        expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                    }
                    return;
                }
            }
        }
    }

    if (at_kw(p, WASMICC_CPPKW_NAMESPACE) ||
        (at_kw(p, WASMICC_CPPKW_INLINE) && peek_n(p, 1u)->kind == WASMICC_TOK_KEYWORD &&
         peek_n(p, 1u)->subkind == WASMICC_CPPKW_NAMESPACE)) {
        int is_inline_ns = match_kw(p, WASMICC_CPPKW_INLINE);
        cx_namespace *saved_ns = p->cur_ns;
        cx_scope *saved_scope = p->scope;
        cx_namespace *cur = p->cur_ns;
        advance(p); /* namespace */
        if (!is_inline_ns && at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
            cur = get_or_create_ns(p, cur, NULL, 0, 1);
        } else if (!is_inline_ns && peek(p)->kind == WASMICC_TOK_IDENT &&
                   peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                   peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_ASSIGN) {
            const char *aname = advance(p)->text;
            cx_namespace *target;
            advance(p); /* '=' */
            target = parse_ns_path(p);
            if (target != NULL) scope_add_alias(p, p->scope, aname, target);
            expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after namespace alias", "insert ';'");
            return;
        } else {
            do {
                const char *seg;
                int more;
                if (peek(p)->kind != WASMICC_TOK_IDENT) {
                    error_at(p, peek(p)->span, "expected namespace name", NULL);
                    sync_stmt(p);
                    return;
                }
                seg = advance(p)->text;
                more = at_punct(p, WASMICC_CPPPUNCT_COLONCOLON);
                cur = get_or_create_ns(p, cur, seg, (!more && is_inline_ns) ? 1 : 0, 0);
            } while (match_punct(p, WASMICC_CPPPUNCT_COLONCOLON));
        }
        p->cur_ns = cur;
        p->scope = cur->scope;
        expect_punct(p, WASMICC_CPPPUNCT_LBRACE, "expected '{' after namespace", "insert '{'");
        while (!at_eof(p) && !at_punct(p, WASMICC_CPPPUNCT_RBRACE)) {
            size_t loop_start = p->pos;
            parse_top_decl(p, tu, tu_cap);
            if (p->panic) sync_stmt(p);
            if (p->pos == loop_start && !at_eof(p)) advance(p);
        }
        expect_punct(p, WASMICC_CPPPUNCT_RBRACE, "expected '}' after namespace", "insert '}'");
        p->cur_ns = saved_ns;
        p->scope = saved_scope;
        return;
    }

    if (at_kw(p, WASMICC_CPPKW_EXTERN) && peek_n(p, 1u)->kind == WASMICC_TOK_STR_LIT) {
        advance(p); /* extern */
        advance(p); /* "C" */
        if (match_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
            int saved = p->in_extern_c;
            p->in_extern_c = 1;
            while (!at_eof(p) && !at_punct(p, WASMICC_CPPPUNCT_RBRACE)) {
                size_t loop_start = p->pos;
                parse_top_decl(p, tu, tu_cap);
                if (p->panic) sync_stmt(p);
                if (p->pos == loop_start && !at_eof(p)) advance(p);
            }
            p->in_extern_c = saved;
            expect_punct(p, WASMICC_CPPPUNCT_RBRACE, "expected '}'", "insert '}'");
        } else {
            int saved = p->in_extern_c;
            p->in_extern_c = 1;
            parse_top_decl(p, tu, tu_cap);
            p->in_extern_c = saved;
        }
        return;
    }

    {
        cx_decl_specs ds;
        const char *ns_parts[16];
        size_t ns_cnt = 0u;
        int in_anon = ns_has_anon_ancestor(p->cur_ns);
        collect_ns_parts(p->cur_ns, ns_parts, &ns_cnt);
        parse_decl_specs(p, &ds);
        if (match_punct(p, WASMICC_CPPPUNCT_SEMI)) return;

        /* Out-of-class method or static data definition: T C::m(...) / T C<...>::var = ... */
        if (peek(p)->kind == WASMICC_TOK_IDENT &&
            ((peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT && peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_COLONCOLON) ||
             (peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT && peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LT))) {
            wasmicc_cx_type *rec = NULL;
            size_t rec_save = p->pos;
            int rec_save_pg = p->pending_gt;
            int is_tmpl_oom = 0;
            if (peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LT) {
                cx_template_def *otd = lookup_template(p, peek(p)->text);
                if (otd != NULL && otd->kind == CXTMPL_CLASS) {
                    wasmicc_span osp = advance(p)->span;
                    rec = parse_and_instantiate_tmpl_type(p, otd, osp);
                    if (rec == NULL || !match_punct(p, WASMICC_CPPPUNCT_COLONCOLON)) {
                        p->pos = rec_save;
                        p->pending_gt = rec_save_pg;
                        rec = NULL;
                    } else {
                        is_tmpl_oom = 1;
                    }
                }
            } else {
                rec = lookup_tag(p, peek(p)->text);
                if (rec != NULL) {
                    advance(p); /* C */
                    advance(p); /* :: */
                }
            }
            if (rec != NULL && rec->cls != NULL &&
                (peek(p)->kind == WASMICC_TOK_IDENT ||
                 (peek(p)->kind == WASMICC_TOK_KEYWORD &&
                  peek(p)->subkind == WASMICC_CPPKW_OPERATOR))) {
                const char *mname = peek(p)->kind == WASMICC_TOK_IDENT ? peek(p)->text : NULL;
                wasmicc_cx_member *cm = mname != NULL ? find_class_member(rec, mname, -1) : NULL;
                int is_op = (peek(p)->kind == WASMICC_TOK_KEYWORD &&
                             peek(p)->subkind == WASMICC_CPPKW_OPERATOR);
                if (cm != NULL || is_op) {
                    if ((cm != NULL && cm->kind == WASMICC_CXMEM_METHOD) || is_op) {
                        cx_declarator mdecl;
                        int is_const_m = 0, rq = 0, is_conv = 0;
                        wasmicc_cx_member *matched = NULL;
                        if (is_op && !(peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT ||
                                       (peek_n(p, 1u)->kind == WASMICC_TOK_KEYWORD &&
                                        (peek_n(p, 1u)->subkind == WASMICC_CPPKW_NEW ||
                                         peek_n(p, 1u)->subkind == WASMICC_CPPKW_DELETE ||
                                         (peek_n(p, 1u)->subkind >= WASMICC_CPPKW_ALT_AND &&
                                          peek_n(p, 1u)->subkind <= WASMICC_CPPKW_ALT_XOR_EQ))))) {
                            const wasmicc_cx_type *conv_ty;
                            advance(p); /* operator */
                            conv_ty = parse_typename(p);
                            expect_punct(p, WASMICC_CPPPUNCT_LPAREN, "expected '('", "insert '('");
                            expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
                            is_conv = 1;
                            mdecl.type = wasmicc_cx_type_func(p->arena, conv_ty, NULL, 0u, 0);
                            mdecl.param_names = NULL;
                            mdecl.param_count = 0u;
                            mdecl.name = "operator";
                        } else {
                            parse_declarator(p, ds.type, 0, &mdecl);
                        }
                        if (match_kw(p, WASMICC_CPPKW_CONST)) is_const_m = 1;
                        if (match_punct(p, WASMICC_CPPPUNCT_ANDAND)) rq = 2;
                        else if (match_punct(p, WASMICC_CPPPUNCT_AMP)) rq = 1;
                        matched = match_class_method_decl(rec, mdecl.name, mdecl.type, is_const_m, rq, is_conv);
                        if (matched != NULL) cm = matched;
                        if (cm != NULL && cm->kind == WASMICC_CXMEM_METHOD) {
                            cm->param_names = mdecl.param_names;
                            cm->param_count = mdecl.param_count;
                            if (at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                                skip_braced_range(p, &cm->body_start, &cm->body_end);
                                parse_method_body(p, rec, cm);
                            } else {
                                expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                            }
                            return;
                        }
                    }
                    if (cm->kind == WASMICC_CXMEM_STATIC_VAR) {
                        for (;;) {
                            cx_declarator vdecl;
                            wasmicc_cx_expr *init = NULL;
                            wasmicc_cx_decl *d;
                            parse_declarator(p, ds.type, 0, &vdecl);
                            if (cm->sym != NULL) {
                                cm->sym->type = vdecl.type;
                                if (is_tmpl_oom) cm->sym->is_inline = 1;
                            }
                            if (match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
                                init = parse_initializer(p, &vdecl.type);
                                if (vdecl.type != NULL && wasmicc_cx_type_is_ref(vdecl.type) && init != NULL) {
                                    init = bind_ref_arg(p, vdecl.type, init, vdecl.span);
                                }
                                if (cm->sym != NULL) cm->sym->type = vdecl.type;
                            }
                            d = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
                            d->kind = WASMICC_CXDECL_GLOBAL_VAR;
                            d->sym = cm->sym;
                            d->span = vdecl.span;
                            d->init = is_static_init_const(init) ? init : NULL;
                            append_tu_decl(p, tu, d, tu_cap);
                            if (init != NULL && !is_static_init_const(init)) {
                                wasmicc_cx_expr *sid = alloc_expr(p, WASMICC_CXEXPR_IDENT, vdecl.span);
                                wasmicc_cx_expr *asn = alloc_expr(p, WASMICC_CXEXPR_BINARY, vdecl.span);
                                wasmicc_cx_stmt *es = alloc_stmt(p, WASMICC_CXSTMT_EXPR, vdecl.span);
                                sid->as.ident.sym = cm->sym; sid->type = cm->sym->type;
                                asn->as.binary.op = WASMICC_CBIN_ASSIGN; asn->as.binary.lhs = sid; asn->as.binary.rhs = init; asn->type = cm->sym->type;
                                es->as.expr_stmt.expr = asn;
                                add_init_stmt(p, es);
                            }
                            if (!match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
                            if (peek(p)->kind == WASMICC_TOK_IDENT &&
                                peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                                peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_COLONCOLON) {
                                wasmicc_cx_type *nrec = lookup_tag(p, peek(p)->text);
                                wasmicc_cx_member *ncm = (nrec != NULL && peek_n(p, 2u)->kind == WASMICC_TOK_IDENT)
                                    ? find_class_member(nrec, peek_n(p, 2u)->text, -1) : NULL;
                                if (ncm != NULL && ncm->kind == WASMICC_CXMEM_STATIC_VAR) {
                                    advance(p);
                                    advance(p);
                                    cm = ncm;
                                }
                            }
                        }
                        expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                        return;
                    }
                }
            }
        }

        for (;;) {
            cx_declarator decl;
            parse_declarator(p, ds.type, 0, &decl);
            if (decl.name == NULL) {
                error_at(p, peek(p)->span, "expected identifier in declaration", NULL);
                sync_stmt(p);
                return;
            }
            if (ds.is_typedef) {
                insert_sym(p, decl.name, decl.type, WASMICC_CXSYM_TYPEDEF, decl.span);
            } else if (decl.type != NULL && decl.type->kind == WASMICC_CX_FUNC) {
                int true_ec = p->in_extern_c || (ns_cnt == 0u && !in_anon && strcmp(decl.name, "main") == 0);
                const char *mname = true_ec
                    ? decl.name
                    : wasmicc_cx_mangle_func(p->arena, ns_parts, ns_cnt, decl.name, decl.type);
                wasmicc_cx_sym *sym = lookup_func_by_mangled(p->scope, mname);
                wasmicc_cx_decl *d;
                if (sym == NULL) {
                    sym = insert_sym(p, decl.name, decl.type, WASMICC_CXSYM_FUNC, decl.span);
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
                if (at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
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
                    push_scope_kind(p, CXSCOPE_FUNC);
                    for (k = 0u; k < decl.param_count; ++k) {
                        const char *pn = decl.param_names != NULL ? decl.param_names[k] : NULL;
                        wasmicc_span psp = decl.param_spans != NULL ? decl.param_spans[k] : decl.span;
                        wasmicc_cx_sym *ps;
                        if (pn == NULL) pn = fmt_temp_name(p, "_arg", p->temp_counter++);
                        ps = insert_sym(p, pn, decl.type->params[k], WASMICC_CXSYM_PARAM, psp);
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
                    d->body = parse_block(p);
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
                    pop_scope(p);
                    p->cur_func_name = saved_fn;
                    append_tu_decl(p, tu, d, tu_cap);
                    return;
                }
                append_tu_decl(p, tu, d, tu_cap);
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

                if (match_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
                    has_paren = 1;
                    while (!at_eof(p) && !at_punct(p, WASMICC_CPPPUNCT_RPAREN)) {
                        wasmicc_cx_expr *a = parse_assign(p);
                        if (cacnt == cacap) {
                            size_t nc = cacap == 0u ? 4u : cacap * 2u;
                            wasmicc_cx_expr **na = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_expr *));
                            if (cacnt > 0u) memcpy(na, cargs, cacnt * sizeof(wasmicc_cx_expr *));
                            cargs = na; cacap = nc;
                        }
                        cargs[cacnt++] = a;
                        if (!match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
                    }
                    expect_punct(p, WASMICC_CPPPUNCT_RPAREN, "expected ')'", "insert ')'");
                    if (!is_cls_ty && cacnt >= 1u) {
                        init = cx_decay(p, cargs[0]);
                        has_paren = 0;
                    }
                } else if (is_cls_ty && decl.type->cls != NULL && decl.type->cls->has_user_ctor && match_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                    has_paren = 1;
                    while (!at_eof(p) && !at_punct(p, WASMICC_CPPPUNCT_RBRACE)) {
                        wasmicc_cx_expr *a = parse_assign(p);
                        if (cacnt == cacap) {
                            size_t nc = cacap == 0u ? 4u : cacap * 2u;
                            wasmicc_cx_expr **na = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_expr *));
                            if (cacnt > 0u) memcpy(na, cargs, cacnt * sizeof(wasmicc_cx_expr *));
                            cargs = na; cacap = nc;
                        }
                        cargs[cacnt++] = a;
                        if (!match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
                    }
                    expect_punct(p, WASMICC_CPPPUNCT_RBRACE, "expected '}'", "insert '}'");
                } else if (match_punct(p, WASMICC_CPPPUNCT_ASSIGN) || at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                    init = parse_initializer(p, &decl.type);
                } else if (cls_has_ctor && !ds.is_extern) {
                    has_paren = 1;
                }
                if (ds.is_auto) {
                    decl.type = deduce_auto_type(p, &ds, decl.type, init);
                }
                if (decl.type != NULL && wasmicc_cx_type_is_ref(decl.type) && init != NULL) {
                    init = bind_ref_arg(p, decl.type, init, decl.span);
                }
                sym = lookup_sym_in(p->scope, decl.name);
                if (sym == NULL) {
                    sym = insert_sym(p, decl.name, decl.type, WASMICC_CXSYM_GLOBAL, decl.span);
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
                            wasmicc_cx_expr *lit = alloc_expr(p, WASMICC_CXEXPR_INT_LIT, decl.span);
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
                d->init = (!has_paren && is_static_init_const(init)) ? init : NULL;
                append_tu_decl(p, tu, d, tu_cap);

                if (ds.is_constexpr && sym != NULL && is_cls_ty && !has_paren &&
                    init != NULL && init->kind == WASMICC_CXEXPR_INIT_LIST) {
                    ce_eval_const_struct(p->arena, sym, decl.type, NULL, init);
                }
                if (!ds.is_extern) {
                    if (has_paren && cls_has_ctor) {
                        wasmicc_cx_expr *sid = alloc_expr(p, WASMICC_CXEXPR_IDENT, decl.span);
                        wasmicc_cx_stmt *cs;
                        sid->as.ident.sym = sym; sid->type = decl.type;
                        cs = emit_object_init_stmts(
                            p, make_addr_of(p, sid, decl.span), decl.type, cargs, cacnt, decl.span);
                        if (ds.is_constexpr && cs != NULL) ce_eval_const_struct(p->arena, sym, decl.type, cs, NULL);
                        add_init_stmt(p, cs);
                    } else if (init != NULL && !is_static_init_const(init)) {
                        wasmicc_cx_expr *sid = alloc_expr(p, WASMICC_CXEXPR_IDENT, decl.span);
                        wasmicc_cx_expr *asn = alloc_expr(p, WASMICC_CXEXPR_BINARY, decl.span);
                        wasmicc_cx_stmt *es = alloc_stmt(p, WASMICC_CXSTMT_EXPR, decl.span);
                        sid->as.ident.sym = sym; sid->type = decl.type;
                        asn->as.binary.op = WASMICC_CBIN_ASSIGN; asn->as.binary.lhs = sid; asn->as.binary.rhs = init; asn->type = decl.type;
                        es->as.expr_stmt.expr = asn;
                        add_init_stmt(p, es);
                    }
                    if (wasmicc_cx_type_has_dtor(decl.type)) {
                        wasmicc_cx_sym *dsym = synth_global_dtor_fn(p, sym, decl.type, decl.span);
                        wasmicc_cx_expr **aa = (wasmicc_cx_expr **)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_expr *));
                        wasmicc_cx_expr *did = alloc_expr(p, WASMICC_CXEXPR_IDENT, decl.span);
                        wasmicc_cx_stmt *ae = alloc_stmt(p, WASMICC_CXSTMT_EXPR, decl.span);
                        did->as.ident.sym = dsym; did->type = dsym->type;
                        aa[0] = make_addr_of(p, did, decl.span);
                        ae->as.expr_stmt.expr = make_call_expr(p, get_rt_atexit(p), aa, 1u, decl.span);
                        add_init_stmt(p, ae);
                    }
                }
            }
            if (!match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
        }
        expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after declaration", "insert ';'");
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
    push_scope(&p);
    p.global_scope = p.scope;
    p.global_ns = (cx_namespace *)wasmicc_arena_calloc(arena, 1u, sizeof(cx_namespace));
    p.global_ns->scope = p.global_scope;
    p.cur_ns = p.global_ns;

    memset(out_tu, 0, sizeof(*out_tu));
    out_tu->arena = arena;
    p.cur_tu = out_tu;
    p.cur_tu_cap = &cap;

    while (!at_eof(&p)) {
        size_t loop_start = p.pos;
        parse_top_decl(&p, out_tu, &cap);
        if (p.panic) sync_stmt(&p);
        if (p.pos == loop_start && !at_eof(&p)) advance(&p);
    }

    if (p.init_stmt_count > 0u) {
        wasmicc_span sp = {0u, 0u, 0u};
        const char *iname = "__wasmicc_tu_init";
        const wasmicc_cx_type *vty = wasmicc_cx_type_func(
            arena, wasmicc_cx_type_prim(WASMICC_CX_VOID), NULL, 0u, 0);
        wasmicc_cx_sym *isym = insert_sym_in(&p, p.global_scope, iname, vty, WASMICC_CXSYM_FUNC, sp);
        wasmicc_cx_decl *d = (wasmicc_cx_decl *)wasmicc_arena_calloc(arena, 1u, sizeof(wasmicc_cx_decl));
        wasmicc_cx_stmt *blk = alloc_stmt(&p, WASMICC_CXSTMT_BLOCK, sp);
        isym->is_static = 1;
        isym->mangled_name = iname;
        blk->as.block.stmts = p.init_stmts;
        blk->as.block.count = p.init_stmt_count;
        d->kind = WASMICC_CXDECL_FUNC;
        d->sym = isym;
        d->span = sp;
        d->body = blk;
        d->is_init = 1;
        append_tu_decl(&p, out_tu, d, &cap);
    }

    return diags == NULL || wasmicc_diag_error_count(diags) == 0u;
}
