/* C++ name lookup: scopes, namespaces, tags, templates, members and argument-dependent lookup. */
#include "cpp_internal.h"

#include <string.h>

void cx_push_scope_kind(cx_parser *p, cx_scope_kind kind)
{
    cx_scope *s = (cx_scope *)wasmicc_arena_calloc(p->arena, 1u, sizeof(cx_scope));
    if (s != NULL) {
        s->kind = kind;
        s->parent = p->scope;
        p->scope = s;
    }
}

void cx_push_scope(cx_parser *p)
{
    cx_push_scope_kind(p, CXSCOPE_BLOCK);
}

void cx_pop_scope(cx_parser *p)
{
    if (p->scope != NULL && p->scope->parent != NULL) {
        p->scope = p->scope->parent;
    }
}

/* ---------- The names of a scope ---------- */

#define CX_SHORT_LIST 8u /* a list up to this long is searched without an index */

static size_t name_count(const cx_scope *s, cx_name_list list)
{
    return list == CXNAMES_SYMS ? s->sym_count : list == CXNAMES_TAGS ? s->tag_count : s->template_count;
}

/* The name of entry n, which counts from 1. */
static const char *entry_name(const cx_scope *s, cx_name_list list, size_t n)
{
    return list == CXNAMES_SYMS ? s->syms[n - 1u]->name : list == CXNAMES_TAGS ? s->tags[n - 1u].name : s->templates[n - 1u]->name;
}

/* The slot that holds name or is free for it. */
static uint32_t *slot_of(const cx_scope *s, cx_name_list list, const char *name)
{
    const cx_name_index *ix = s->index[list];
    const char *c;
    uint32_t hash = 2166136261u;
    size_t at;
    for (c = name; *c != '\0'; ++c) hash = (hash ^ (uint8_t)*c) * 16777619u;
    for (at = hash; ; ++at) {
        uint32_t *slot = &ix->slots[at & (ix->slot_count - 1u)];
        if (*slot == 0u || strcmp(entry_name(s, list, *slot), name) == 0) return slot;
    }
}

/* The newest entry below limit with this name, or 0. */
static size_t entry_below(const cx_scope *s, cx_name_list list, const char *name, size_t limit)
{
    size_t n;
    if (s->index[list] != NULL) {
        if (limit <= name_count(s, list)) return s->index[list]->before[limit - 1u];
        return *slot_of(s, list, name);
    }
    for (n = limit - 1u; n > 0u; --n) {
        if (entry_name(s, list, n) != NULL && strcmp(entry_name(s, list, n), name) == 0) return n;
    }
    return 0u;
}

/* The newest entry with this name, or 0; entry_below(..., it) gives the one before it. */
static size_t newest_entry(const cx_scope *s, cx_name_list list, const char *name)
{
    return entry_below(s, list, name, name_count(s, list) + 1u);
}

/* Takes the entry that was just added into the index, which a list gets when it becomes long. */
static void index_newest(cx_parser *p, cx_scope *s, cx_name_list list)
{
    const size_t cnt = name_count(s, list);
    cx_name_index *ix = s->index[list];
    size_t n = cnt;
    if (cnt <= CX_SHORT_LIST) return;
    if (ix == NULL || cnt > ix->before_cap) {
        if (ix == NULL) ix = (cx_name_index *)wasmicc_arena_calloc(p->arena, 1u, sizeof(*ix));
        ix->before_cap = cnt * 2u;
        ix->before = (uint32_t *)wasmicc_arena_calloc(p->arena, ix->before_cap, sizeof(uint32_t));
        for (ix->slot_count = 32u; ix->slot_count < ix->before_cap * 2u; ix->slot_count *= 2u) {}
        ix->slots = (uint32_t *)wasmicc_arena_calloc(p->arena, ix->slot_count, sizeof(uint32_t));
        s->index[list] = ix;
        n = 1u;
    }
    for (; n <= cnt; ++n) {
        const char *name = entry_name(s, list, n);
        uint32_t *slot;
        if (name == NULL) continue;
        slot = slot_of(s, list, name);
        ix->before[n - 1u] = *slot;
        *slot = (uint32_t)n;
    }
}

wasmicc_cx_sym *cx_lookup_sym_in(const cx_scope *s, const char *name)
{
    const size_t n = s != NULL && name != NULL ? newest_entry(s, CXNAMES_SYMS, name) : 0u;
    return n != 0u ? s->syms[n - 1u] : NULL;
}

static wasmicc_cx_sym *lookup_sym_in_scope_rec(const cx_scope *s, const char *name, int depth)
{
    size_t i;
    wasmicc_cx_sym *found;
    if (s == NULL || name == NULL || depth > 16) return NULL;
    found = cx_lookup_sym_in(s, name);
    if (found != NULL) return found;
    for (i = 0u; i < s->using_ns_count; ++i) {
        if (s->using_ns[i] != NULL && s->using_ns[i]->scope != NULL) {
            found = lookup_sym_in_scope_rec(s->using_ns[i]->scope, name, depth + 1);
            if (found != NULL) return found;
        }
    }
    return NULL;
}

void cx_scope_bind_tpack(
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

void cx_scope_bind_ppack(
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

const cx_tpack_binding *cx_lookup_tpack(const cx_parser *p, const char *name)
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

/* Finds the parameter pack that name means here, or NULL. */
const cx_ppack_binding *cx_lookup_ppack(const cx_parser *p, const char *name)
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

int cx_find_pack_len(const cx_parser *p, const char *name, size_t *out_len)
{
    const cx_ppack_binding *pp = cx_lookup_ppack(p, name);
    const cx_tpack_binding *tp;
    if (pp != NULL) { *out_len = pp->count; return 1; }
    tp = cx_lookup_tpack(p, name);
    if (tp != NULL) { *out_len = tp->count; return 1; }
    return 0;
}

/* Says whether the pack named at k is already expanded before end, as in f(x...) or sizeof...(x). */
int cx_is_expanded_inside(const cx_parser *p, size_t k, size_t end)
{
    int depth = 0, level = 0, past_comma = 0;
    if (k >= 3u && p->toks[k - 2u].kind == WASMICC_TOK_PUNCT && p->toks[k - 2u].subkind == WASMICC_CPPPUNCT_ELLIPSIS &&
        p->toks[k - 3u].kind == WASMICC_TOK_KEYWORD && p->toks[k - 3u].subkind == WASMICC_CPPKW_SIZEOF) {
        return 1;
    }
    for (++k; k < end && k < p->count; ++k) {
        if (p->toks[k].kind != WASMICC_TOK_PUNCT) continue;
        switch ((wasmicc_cpp_punct_id)p->toks[k].subkind) {
        case WASMICC_CPPPUNCT_LPAREN:
        case WASMICC_CPPPUNCT_LBRACKET:
        case WASMICC_CPPPUNCT_LBRACE:
            depth++;
            break;
        case WASMICC_CPPPUNCT_RPAREN:
        case WASMICC_CPPPUNCT_RBRACKET:
        case WASMICC_CPPPUNCT_RBRACE:
            if (--depth < level) {
                level = depth;
                past_comma = 0;
            }
            break;
        case WASMICC_CPPPUNCT_COMMA:
            if (depth == level) past_comma = 1;
            break;
        case WASMICC_CPPPUNCT_ELLIPSIS:
            if (depth == level && !past_comma) return 1;
            break;
        default:
            break;
        }
    }
    return 0;
}

/* Gives the length of the first pack that the pattern from start to end leaves to be expanded. */
int cx_find_pack_len_in_range(const cx_parser *p, size_t start, size_t end, size_t *out_len)
{
    size_t k;
    for (k = start; k < end && k < p->count; ++k) {
        if (p->toks[k].kind == WASMICC_TOK_IDENT && !cx_is_expanded_inside(p, k, end)) {
            if (cx_find_pack_len(p, p->toks[k].text, out_len)) return 1;
        }
    }
    return 0;
}

/* Finds the base class of rec whose own name is name; a template class goes by the template's name. */
const wasmicc_cx_type *cx_base_named(const wasmicc_cx_type *rec, const char *name)
{
    const wasmicc_cx_type *b = rec != NULL && rec->cls != NULL ? rec->cls->base_class : NULL;
    while (b != NULL) {
        const char *own;
        if (b->unqual_self != NULL) b = b->unqual_self;
        own = b->tmpl_def != NULL ? ((const cx_template_def *)b->tmpl_def)->name : b->tag;
        if (own != NULL && strcmp(own, name) == 0) return b;
        b = b->cls != NULL ? b->cls->base_class : NULL;
    }
    return NULL;
}

/* The base class in which plain names used in rec are looked up, or NULL. */
static const wasmicc_cx_type *searched_base(const wasmicc_cx_type *rec)
{
    if (rec != NULL && rec->unqual_self != NULL) rec = rec->unqual_self;
    return rec != NULL && rec->cls != NULL && !rec->cls->has_dependent_base ? rec->cls->base_class : NULL;
}

/* Says whether a token from start to end names a template argument. */
int cx_range_names_tparam(const cx_parser *p, size_t start, size_t end)
{
    size_t k, i;
    for (k = start; k < end; ++k) {
        const char *name = p->toks[k].text;
        const cx_scope *s = p->toks[k].kind == WASMICC_TOK_IDENT ? p->scope : NULL;
        for (; s != NULL; s = s->parent) {
            int found = cx_lookup_sym_in(s, name) != NULL;
            for (i = 0u; !found && i < s->template_count; ++i) {
                found = s->templates[i]->name != NULL && strcmp(s->templates[i]->name, name) == 0;
            }
            for (i = 0u; !found && i < s->tpack_count; ++i) found = strcmp(s->tpacks[i].name, name) == 0;
            if (found && s->is_tparams) return 1;
            if (found) break;
        }
    }
    return 0;
}

/* Finds a type or enumerator called name in the base classes of rec, or a base class of that name. */
static wasmicc_cx_sym *lookup_base_name(const cx_parser *p, const wasmicc_cx_type *rec, const char *name)
{
    const wasmicc_cx_type *b = name != NULL ? searched_base(rec) : NULL;
    wasmicc_cx_sym *sym;
    for (; b != NULL; b = b->cls->base_class) {
        if (b->unqual_self != NULL) b = b->unqual_self;
        if (b->cls == NULL) break;
        sym = cx_lookup_sym_in((const cx_scope *)b->cls->scope, name);
        if (sym != NULL && (sym->kind == WASMICC_CXSYM_TYPEDEF || sym->kind == WASMICC_CXSYM_ENUM_CONST)) return sym;
        if (sym != NULL || cx_find_class_member(b, name, -1) != NULL) return NULL;
    }
    b = name != NULL && searched_base(rec) != NULL ? cx_base_named(rec, name) : NULL;
    if (b == NULL) return NULL;
    sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    sym->name = name;
    sym->kind = WASMICC_CXSYM_TYPEDEF;
    sym->type = b;
    return sym;
}

wasmicc_cx_sym *cx_lookup_sym(const cx_parser *p, const char *name)
{
    const cx_scope *s;
    if (p->pack_elem_cursor >= 0 && name != NULL) {
        const cx_ppack_binding *pp = cx_lookup_ppack(p, name);
        const cx_tpack_binding *tp;
        if (pp != NULL && (size_t)p->pack_elem_cursor < pp->count) {
            return pp->syms[p->pack_elem_cursor];
        }
        tp = cx_lookup_tpack(p, name);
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
                    if (el->tparam_idx >= 0 || el->dependent) {
                        tmp->is_tparam_nontype = 1;
                        tmp->tparam_idx = el->tparam_idx;
                    }
                }
                return tmp;
            }
        }
    }
    for (s = p->scope; s != NULL; s = s->parent) {
        wasmicc_cx_sym *found = lookup_sym_in_scope_rec(s, name, 0);
        if (found == NULL) found = lookup_base_name(p, s->class_scope, name);
        if (found != NULL) return found;
    }
    return NULL;
}

void cx_scope_add_using_ns(cx_parser *p, cx_scope *s, cx_namespace *ns)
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

void cx_scope_add_alias(cx_parser *p, cx_scope *s, const char *name, cx_namespace *target)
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

cx_namespace *cx_find_child_ns(const cx_namespace *ns, const char *name, int check_inline, int depth)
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
                cx_namespace *sub = cx_find_child_ns(ns->children[i], name, 1, depth + 1);
                if (sub != NULL) return sub;
            }
        }
    }
    return NULL;
}

cx_namespace *cx_lookup_ns_unqual(const cx_parser *p, const char *name)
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
        cx_namespace *found = cx_find_child_ns(ns, name, 1, 0);
        if (found != NULL) return found;
    }
    return NULL;
}

cx_namespace *cx_get_or_create_ns(cx_parser *p, cx_namespace *parent, const char *name, int is_inline, int is_anon)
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
                    cx_scope_add_using_ns(p, parent->scope, parent->children[i]);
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
        cx_scope_add_using_ns(p, parent->scope, ns);
    }
    return ns;
}

int cx_ns_has_anon_ancestor(const cx_namespace *ns)
{
    while (ns != NULL) {
        if (ns->is_anon) return 1;
        ns = ns->parent;
    }
    return 0;
}

const char **cx_collect_ns_parts(cx_parser *p, const cx_namespace *ns, size_t *out_cnt)
{
    const cx_namespace *at;
    const char **parts;
    size_t n = 0u;
    for (at = ns; at != NULL && at->parent != NULL; at = at->parent) n += at->is_anon || at->name != NULL;
    *out_cnt = n;
    if (n == 0u) return NULL;
    parts = (const char **)wasmicc_arena_alloc(p->arena, n * sizeof(const char *));
    for (at = ns; n > 0u; at = at->parent) {
        if (at->is_anon || at->name != NULL) parts[--n] = at->is_anon ? "_GLOBAL__N_1" : at->name;
    }
    return parts;
}

/* Finds the enumerator of an unscoped enum declared in rec or one of its bases. */
const wasmicc_cx_sym *cx_find_class_enumerator(const wasmicc_cx_type *rec, const char *name)
{
    while (rec != NULL) {
        const wasmicc_cx_sym *s;
        if (rec->unqual_self != NULL) rec = rec->unqual_self;
        if (rec->cls == NULL) return NULL;
        s = cx_lookup_sym_in((const cx_scope *)rec->cls->scope, name);
        if (s != NULL) return s->kind == WASMICC_CXSYM_ENUM_CONST ? s : NULL;
        rec = rec->cls->base_class;
    }
    return NULL;
}

/* Resolves the rest of a qualified name inside rec, without making anything from templates. */
static int resolve_in_class_at(
    const cx_parser *p, const wasmicc_cx_type *rec, size_t start_pos, size_t pos, size_t *out_end_pos,
    wasmicc_cx_sym **out_sym, const wasmicc_cx_type **out_enum_ty,
    int64_t *out_enum_val, int *out_is_enum_val)
{
    while (pos < p->count && p->toks[pos].kind == WASMICC_TOK_IDENT) {
        const char *name = p->toks[pos].text;
        const wasmicc_cx_sym *es;
        const wasmicc_cx_member *m;
        size_t k;
        for (k = 0u; rec->kind == WASMICC_CX_ENUM && k < rec->enum_count; ++k) {
            if (strcmp(rec->enum_names[k], name) != 0) continue;
            *out_is_enum_val = 1;
            *out_enum_ty = rec;
            *out_enum_val = rec->enum_vals[k];
            *out_end_pos = pos + 1u;
            return 1;
        }
        if (!cx_type_is_record(rec) || rec->cls == NULL) return 0;
        cx_complete_class((cx_parser *)p, rec, p->toks[pos].span);
        if (pos + 1u < p->count && p->toks[pos + 1u].kind == WASMICC_TOK_PUNCT &&
            p->toks[pos + 1u].subkind == WASMICC_CPPPUNCT_LT) { /* a member template */
            return cx_resolve_qualified_mut((cx_parser *)p, start_pos, out_end_pos, NULL, out_sym,
                                            out_enum_ty, out_enum_val, out_is_enum_val);
        }
        es = cx_find_class_enumerator(rec, name);
        if (es != NULL) {
            *out_is_enum_val = 1;
            *out_enum_ty = es->type;
            *out_enum_val = es->enum_val;
            *out_end_pos = pos + 1u;
            return 1;
        }
        m = cx_find_member_in_hierarchy(rec, name, -1, NULL, NULL);
        if (m == NULL) return 0;
        if (m->kind == WASMICC_CXMEM_TYPEDEF && m->type != NULL && pos + 2u < p->count &&
            p->toks[pos + 1u].kind == WASMICC_TOK_PUNCT &&
            p->toks[pos + 1u].subkind == WASMICC_CPPPUNCT_COLONCOLON) {
            rec = m->type;
            pos += 2u;
            continue;
        }
        if (m->sym == NULL || (m->kind != WASMICC_CXMEM_STATIC_VAR && m->kind != WASMICC_CXMEM_TYPEDEF &&
                               !(m->kind == WASMICC_CXMEM_METHOD && m->is_static))) {
            return 0;
        }
        *out_sym = m->sym;
        *out_end_pos = pos + 1u;
        return 1;
    }
    return 0;
}

int cx_resolve_qualified_at(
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

    if (cx_decltype_scope_at(p, start_pos, NULL)) {
        return cx_resolve_qualified_mut((cx_parser *)p, start_pos, out_end_pos, NULL, out_sym,
                                        out_enum_ty, out_enum_val, out_is_enum_val);
    }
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
            cx_namespace *next_ns = cur == NULL ? cx_lookup_ns_unqual(p, seg) : cx_find_child_ns(cur, seg, 1, 0);
            if (next_ns != NULL) {
                cur = next_ns;
                pos += 2u;
                continue;
            }
            {
                wasmicc_cx_sym *es = cur == NULL ? cx_lookup_sym(p, seg) : lookup_sym_in_scope_rec(cur->scope, seg, 0);
                if (es != NULL && es->kind == WASMICC_CXSYM_TYPEDEF && es->type != NULL) {
                    return resolve_in_class_at(p, es->type, start_pos, pos + 2u, out_end_pos, out_sym,
                                               out_enum_ty, out_enum_val, out_is_enum_val);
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

wasmicc_cx_sym *cx_insert_sym_in(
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
    sym->declared_at = p->pos;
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
    index_newest(p, s, CXNAMES_SYMS);
    if (kind == WASMICC_CXSYM_LOCAL) cx_note_debug_var(p, sym);
    return sym;
}

wasmicc_cx_sym *cx_insert_sym(
    cx_parser *p, const char *name, const wasmicc_cx_type *ty,
    wasmicc_cx_sym_kind kind, wasmicc_span sp)
{
    if (kind == WASMICC_CXSYM_PARAM) (void)cx_require_class(p, ty, sp);
    return cx_insert_sym_in(p, p->scope, name, ty, kind, sp);
}

void cx_insert_existing_sym(cx_parser *p, cx_scope *s, wasmicc_cx_sym *sym)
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
    index_newest(p, s, CXNAMES_SYMS);
}

/* The class or enum that name means here; a typedef or template parameter in an inner scope hides the outer ones. */
wasmicc_cx_type *cx_lookup_tag(const cx_parser *p, const char *name)
{
    const cx_scope *s;
    const wasmicc_cx_sym *sym;
    size_t i;
    if (name == NULL) return NULL;
    for (s = p->scope; s != NULL; s = s->parent) {
        i = newest_entry(s, CXNAMES_TAGS, name);
        if (i != 0u) return s->tags[i - 1u].type;
        sym = cx_lookup_sym_in(s, name);
        if (sym != NULL && sym->kind == WASMICC_CXSYM_TYPEDEF) {
            if (!cx_type_is_record(sym->type) && (sym->type == NULL || sym->type->kind != WASMICC_CX_ENUM)) return NULL;
            return wasmicc_cx_type_unqual(p->arena, sym->type);
        }
        if (searched_base(s->class_scope) != NULL && lookup_base_name(p, s->class_scope, name) != NULL) return NULL;
    }
    return NULL;
}

void cx_insert_tag(cx_parser *p, const char *name, wasmicc_cx_type *ty, wasmicc_span sp)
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
    index_newest(p, s, CXNAMES_TAGS);
    /* In C++, struct/union/enum tags are directly usable as type names if not shadowed. */
    if (cx_lookup_sym_in(s, name) == NULL) {
        cx_insert_sym(p, name, ty, WASMICC_CXSYM_TYPEDEF, sp);
    }
}

/* Gives the parameters of one declaration the defaults that only the other declaration has. */
static void merge_tmpl_defaults(cx_template_def *to, const cx_template_def *from)
{
    size_t i;
    for (i = 0u; i < to->param_count && i < from->param_count; ++i) {
        const cx_tparam *src = &from->params[i];
        cx_tparam *dst = &to->params[i];
        if (dst->has_default || !src->has_default) continue;
        dst->has_default = 1;
        dst->def_start = src->def_start;
        dst->def_end = src->def_end;
        dst->def_params = src->def_params != NULL ? src->def_params : from->params;
    }
}

/* Finds the template that scope s itself declares, or NULL. */
cx_template_def *cx_lookup_template_in(const cx_scope *s, const char *name)
{
    const size_t n = s != NULL && name != NULL ? newest_entry(s, CXNAMES_TEMPLATES, name) : 0u;
    return n != 0u ? s->templates[n - 1u] : NULL;
}

static void insert_template_in(cx_parser *p, cx_scope *s, cx_template_def *td)
{
    size_t i;
    if (s == NULL || td == NULL || td->name == NULL) return;
    for (i = newest_entry(s, CXNAMES_TEMPLATES, td->name); i > 0u; i = entry_below(s, CXNAMES_TEMPLATES, td->name, i)) {
        cx_template_def *cur = s->templates[i - 1u];
        if (td->kind == CXTMPL_FUNC && cur->kind == CXTMPL_FUNC) {
            td->next_overload = cur;
            s->templates[i - 1u] = td;
            return;
        }
        if (td->kind == CXTMPL_CLASS && cur->kind == CXTMPL_CLASS && !td->has_body) {
            merge_tmpl_defaults(cur, td);
            return;
        }
        if (td->kind == CXTMPL_CLASS && cur->kind == CXTMPL_CLASS && !cur->has_body) {
            merge_tmpl_defaults(td, cur);
            cur->params = td->params;
            cur->param_count = td->param_count;
            cur->is_struct = td->is_struct;
            cur->is_union = td->is_union;
            cur->spec_start = td->spec_start;
            cur->spec_end = td->spec_end;
            cur->decl_start = td->decl_start;
            cur->decl_end = td->decl_end;
            cur->def_scope = td->def_scope;
            cur->has_body = 1;
            return;
        }
        if (td->kind == CXTMPL_VAR && cur->kind == CXTMPL_VAR) {
            if (cx_is_extern_template(p, td) && !td->has_body) return;
            if (cx_is_extern_template(p, cur) && !cur->has_body) {
                merge_tmpl_defaults(td, cur);
                cur->params = td->params;
                cur->param_count = td->param_count;
                cur->spec_start = td->spec_start;
                cur->spec_end = td->spec_end;
                cur->decl_start = td->decl_start;
                cur->decl_end = td->decl_end;
                cur->def_scope = td->def_scope;
                cur->has_body = td->has_body;
                cx_define_waiting_vars(p, cur);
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
    index_newest(p, s, CXNAMES_TEMPLATES);
}

void cx_insert_template(cx_parser *p, cx_template_def *td)
{
    if (!cx_check_template_again(p, p->scope, td)) return;
    insert_template_in(p, p->scope, td);
    if (td->kind == CXTMPL_CLASS) td = cx_lookup_template_in(p->scope, td->name); /* it has the defaults of both */
    if (td->kind != CXTMPL_FUNC && td->has_body != -1) cx_check_tparam_order(p, td->params, td->param_count);
}

/* The definition that owns the instantiations and specialisations of td. */
cx_template_def *cx_tmpl_canon(cx_template_def *td)
{
    return td != NULL && td->canon != NULL ? td->canon : td;
}

/* Adds the function templates of src to *list, skipping ones already there. */
void cx_tmpl_list_add(cx_parser *p, cx_template_def **list, cx_template_def *src)
{
    cx_template_def *td, *it;
    if (src == NULL || src->kind != CXTMPL_FUNC) return;
    if (*list == NULL) {
        *list = src;
        return;
    }
    for (td = src; td != NULL; td = td->next_overload) {
        cx_template_def *copy;
        for (it = *list; it != NULL; it = it->next_overload) {
            if (cx_tmpl_canon(it) == cx_tmpl_canon(td)) break;
        }
        if (it != NULL) continue;
        copy = (cx_template_def *)wasmicc_arena_alloc(p->arena, sizeof(cx_template_def));
        if (copy == NULL) return;
        *copy = *td;
        copy->canon = cx_tmpl_canon(td);
        copy->next_overload = *list;
        *list = copy;
    }
}

/* Says whether the code being read comes before the declaration of td; a class knows all its members, except in
   the declaration of one. */
static int is_declared_later(const cx_parser *p, const cx_template_def *td)
{
    const cx_template_def *own = cx_tmpl_canon((cx_template_def *)td), *sig = p->sig_td;
    if (td->kind != CXTMPL_FUNC) return 0;
    if (own == sig) return 1;
    if (td->enclosing_class == NULL) return td->decl_start > p->pos;
    return sig != NULL && sig->enclosing_class == td->enclosing_class && !sig->is_outside && !own->is_outside &&
           own->decl_start > sig->decl_start;
}

/* Drops the function templates that are declared after the code being read, which a template can come back to. */
cx_template_def *cx_visible_tmpls(cx_parser *p, cx_template_def *list)
{
    cx_template_def *td, *kept = NULL, **end = &kept;
    int hidden = 0;
    for (td = list; td != NULL; td = td->next_overload) {
        hidden |= is_declared_later(p, td);
    }
    if (!hidden) return list;
    for (td = list; td != NULL; td = td->next_overload) {
        cx_template_def *copy;
        if (is_declared_later(p, td)) continue;
        copy = (cx_template_def *)wasmicc_arena_alloc(p->arena, sizeof(cx_template_def));
        *copy = *td;
        copy->canon = cx_tmpl_canon(td);
        copy->next_overload = NULL;
        *end = copy;
        end = &copy->next_overload;
    }
    return kept;
}

/* Brings every meaning of ns::name into the current scope; returns 0 when there is none. */
int cx_import_name(cx_parser *p, const cx_namespace *ns, const char *name)
{
    wasmicc_cx_sym **fns = NULL;
    size_t cnt = 0u, cap = 0u, i, k;
    wasmicc_cx_sym *sym;
    cx_template_def *td;
    int found = 0;
    if (ns == NULL || ns->scope == NULL || name == NULL) return 0;
    sym = lookup_sym_in_scope_rec(ns->scope, name, 0);
    td = cx_lookup_template_in_scope_rec(ns->scope, name, 0);
    if (sym != NULL && sym->kind != WASMICC_CXSYM_FUNC) {
        cx_insert_existing_sym(p, p->scope, sym);
        found = 1;
    }
    cx_collect_scope_cands_rec(ns->scope, name, &fns, &cnt, &cap, p->arena, 0);
    for (i = cnt; i > 0u; --i) {
        for (k = 0u; k < p->scope->sym_count; ++k) {
            if (p->scope->syms[k] == fns[i - 1u]) break;
        }
        if (k == p->scope->sym_count) cx_insert_existing_sym(p, p->scope, fns[i - 1u]);
        found = 1;
    }
    if (td != NULL && td->kind == CXTMPL_FUNC) {
        cx_template_def *own = cx_lookup_template_in(p->scope, name);
        cx_template_def *merged = own != NULL && own->kind == CXTMPL_FUNC ? own : NULL;
        cx_tmpl_list_add(p, &merged, td);
        for (i = 0u; i < p->scope->template_count; ++i) {
            if (own != NULL && p->scope->templates[i] == own) p->scope->templates[i] = merged;
        }
        if (own == NULL) insert_template_in(p, p->scope, merged);
        found = 1;
    } else if (td != NULL) {
        if (cx_lookup_template_in(p->scope, name) != td) insert_template_in(p, p->scope, td);
        found = 1;
    }
    return found;
}

cx_template_def *cx_lookup_template_in_scope_rec(const cx_scope *s, const char *name, int depth)
{
    size_t i;
    cx_template_def *found;
    if (s == NULL || name == NULL || depth > 16) return NULL;
    found = cx_lookup_template_in(s, name);
    if (found != NULL) return found;
    for (i = 0u; i < s->using_ns_count; ++i) {
        if (s->using_ns[i] != NULL && s->using_ns[i]->scope != NULL) {
            found = cx_lookup_template_in_scope_rec(s->using_ns[i]->scope, name, depth + 1);
            if (found != NULL) return found;
        }
    }
    return NULL;
}

/* Says whether scope s itself has a variable or constant called name. */
static int has_value_named(const cx_scope *s, const char *name)
{
    const wasmicc_cx_sym *sym = cx_lookup_sym_in(s, name);
    const wasmicc_cx_type *owner = NULL;
    const wasmicc_cx_member *m;
    if (sym != NULL) return sym->kind != WASMICC_CXSYM_FUNC && sym->kind != WASMICC_CXSYM_TYPEDEF;
    if (s->class_scope == NULL) return 0;
    m = cx_find_member_in_hierarchy(s->class_scope, name, -1, &owner, NULL);
    return m != NULL && (m->kind == WASMICC_CXMEM_FIELD || m->kind == WASMICC_CXMEM_STATIC_VAR);
}

/* Finds the template that a plain name means here, or NULL when something nearer has the name. */
cx_template_def *cx_lookup_template(const cx_parser *p, const char *name)
{
    const cx_scope *s, *near;
    for (s = p->scope; s != NULL; s = s->parent) {
        cx_template_def *found = cx_lookup_template_in_scope_rec(s, name, 0);
        if (found == NULL && searched_base(s->class_scope) != NULL) {
            found = cx_find_class_member_template(searched_base(s->class_scope), name);
            if (found != NULL && found->kind == CXTMPL_FUNC) found = NULL;
        }
        if (found == NULL) continue;
        if (s != p->scope && p->cur_class != NULL && p->cur_class->cls != NULL && p->cur_class->cls->is_lambda &&
            cx_find_class_member(p->cur_class, name, WASMICC_CXMEM_FIELD) != NULL) {
            return NULL; /* a captured variable */
        }
        for (near = p->scope; near != s; near = near->parent) {
            if (has_value_named(near, name)) return NULL;
        }
        return found;
    }
    return NULL;
}

cx_template_def *cx_find_class_member_template(const wasmicc_cx_type *rec, const char *name)
{
    const wasmicc_cx_type *cur = rec;
    int guard = 0;
    while (cur != NULL && cur->cls != NULL && guard++ < 16) {
        size_t i;
        if (cur->unqual_self != NULL) cur = cur->unqual_self;
        for (i = cur->cls->member_count; i > 0u; --i) { /* the newest starts the list of overloads */
            const wasmicc_cx_member *m = &cur->cls->members[i - 1u];
            if (m->kind == WASMICC_CXMEM_TEMPLATE && m->name != NULL &&
                strcmp(m->name, name) == 0 && m->tmpl_def != NULL &&
                !((const cx_template_def *)m->tmpl_def)->is_ctor) { /* constructors have no name */
                return (cx_template_def *)m->tmpl_def;
            }
        }
        if (cur->cls->scope != NULL) { /* class, alias and variable templates */
            cx_template_def *td = cx_lookup_template_in_scope_rec((const cx_scope *)cur->cls->scope, name, 0);
            if (td != NULL && td->kind != CXTMPL_FUNC) return td;
        }
        cur = cur->cls->base_class;
    }
    return NULL;
}

/* Finds what a plain name used in rec means there; a base class that depends on a template argument is not searched. */
const wasmicc_cx_member *cx_find_plain_member(
    const wasmicc_cx_type *rec, const char *name, const wasmicc_cx_type **out_owner, wasmicc_cx_access *out_access)
{
    if (rec != NULL && rec->unqual_self != NULL) rec = rec->unqual_self;
    if (rec != NULL && rec->cls != NULL && rec->cls->has_dependent_base && cx_find_class_member(rec, name, -1) == NULL) {
        return NULL;
    }
    return cx_find_member_in_hierarchy(rec, name, -1, out_owner, out_access);
}

wasmicc_cx_member *cx_find_class_member(const wasmicc_cx_type *rec, const char *name, int kind_filter)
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

wasmicc_cx_member *cx_find_member_in_hierarchy(
    const wasmicc_cx_type *rec, const char *name, int kind_filter,
    const wasmicc_cx_type **out_owner, wasmicc_cx_access *out_comb_acc)
{
    const wasmicc_cx_type *cur = rec;
    wasmicc_cx_access inherit_acc = WASMICC_CXACC_PUBLIC;
    while (cur != NULL) {
        const wasmicc_cx_type *ucur = cur->unqual_self != NULL ? cur->unqual_self : cur;
        wasmicc_cx_member *m = cx_find_class_member(ucur, name, kind_filter);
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

/* Says whether code of class user may use member m of rec. */
static int class_may_access(const wasmicc_cx_type *user, const wasmicc_cx_type *rec, wasmicc_cx_access access)
{
    size_t i;
    if (rec->c_type != NULL && user->c_type == rec->c_type) return 1;
    if (access == WASMICC_CXACC_PROTECTED && wasmicc_cx_is_derived_from(user, rec, NULL, NULL)) return 1;
    if (rec->cls == NULL) return 0;
    for (i = 0u; i < rec->cls->friend_class_count; ++i) {
        const wasmicc_cx_type *fc = rec->cls->friend_classes[i];
        if (fc != NULL && (fc == user || (fc->c_type != NULL && fc->c_type == user->c_type) ||
                           (fc->tag != NULL && user->tag != NULL && strcmp(fc->tag, user->tag) == 0))) {
            return 1;
        }
    }
    for (i = 0u; user->tmpl_def != NULL && i < rec->cls->friend_tmpl_count; ++i) {
        if (cx_tmpl_canon((cx_template_def *)rec->cls->friend_tmpls[i]) ==
            cx_tmpl_canon((cx_template_def *)user->tmpl_def)) {
            return 1;
        }
    }
    return 0;
}

/* Says whether the code being read may use a member of rec; nested classes and lambdas may use what theirs can. */
static int code_may_access(const cx_parser *p, const wasmicc_cx_type *rec, wasmicc_cx_access access)
{
    const cx_scope *s;
    size_t i;
    if (access == WASMICC_CXACC_PUBLIC) return 1;
    if (p->cur_class != NULL && class_may_access(p->cur_class, rec, access)) return 1;
    for (s = p->scope; s != NULL; s = s->parent) {
        if (s->class_scope != NULL && class_may_access(s->class_scope, rec, access)) return 1;
    }
    for (i = 0u; p->cur_func_name != NULL && rec->cls != NULL && i < rec->cls->friend_func_count; ++i) {
        if (rec->cls->friend_funcs[i] != NULL && strcmp(rec->cls->friend_funcs[i], p->cur_func_name) == 0) return 1;
    }
    return 0;
}

static const char *member_text(cx_parser *p, const wasmicc_cx_member *m)
{
    return m->is_conversion ? cx_join(p, "operator ", cx_type_text(p, m->type->ret), "") : m->name;
}

/* Reports a member of rec that the code being read may not use. */
void cx_check_member_access(
    cx_parser *p, const wasmicc_cx_type *rec, const wasmicc_cx_member *m, wasmicc_span sp)
{
    if (rec == NULL || m == NULL || code_may_access(p, rec, m->access)) return;
    if (m->kind == WASMICC_CXMEM_CTOR) {
        cx_error_types(p, sp, m->access == WASMICC_CXACC_PRIVATE ? "this constructor of '%1' is private"
                                                                 : "this constructor of '%1' is protected", NULL, rec, NULL);
        return;
    }
    cx_error_with(p, sp, m->access == WASMICC_CXACC_PRIVATE ? "'%1' is private in '%2'"
                         : m->access == WASMICC_CXACC_PROTECTED ? "'%1' is protected in '%2'" : "'%1' cannot be used outside '%2'",
                  NULL, member_text(p, m), cx_type_text(p, rec), NULL);
}

/* Checks access to function fn of rec or a base class, or to the template td that it was made from; on_object: called on a rec. */
void cx_check_fn_access(
    cx_parser *p, const wasmicc_cx_type *rec, const wasmicc_cx_sym *fn, const cx_template_def *td, int on_object, wasmicc_span sp)
{
    const wasmicc_cx_type *named_in = rec;
    wasmicc_cx_access inherited = WASMICC_CXACC_PUBLIC;
    size_t i;
    for (; rec != NULL; inherited = wasmicc_cx_combine_access(rec->cls->base_access, inherited), rec = rec->cls->base_class) {
        if (rec->unqual_self != NULL) rec = rec->unqual_self;
        if (rec->cls == NULL) return;
        for (i = 0u; i < rec->cls->member_count; ++i) {
            const wasmicc_cx_member *m = &rec->cls->members[i];
            const int is_it = td == NULL ? m->kind == WASMICC_CXMEM_METHOD && m->sym == fn
                : m->kind == WASMICC_CXMEM_TEMPLATE && m->tmpl_def != NULL &&
                  cx_tmpl_canon((cx_template_def *)m->tmpl_def) == td;
            if (!is_it) continue;
            cx_check_member_access_combined(p, named_in, m->owner_class != NULL ? m->owner_class : rec, m,
                wasmicc_cx_combine_access(inherited, m->access), sp);
            if (on_object) cx_check_object_access(p, named_in, m, sp);
            return;
        }
    }
}

static const wasmicc_cx_type *base_of(const wasmicc_cx_type *t)
{
    t = t->cls != NULL ? t->cls->base_class : NULL;
    return t != NULL && t->unqual_self != NULL ? t->unqual_self : t;
}

/* The access that something of base class found has as a member of n; 0 when n cannot name it at all. */
static int access_from(
    const wasmicc_cx_type *n, const wasmicc_cx_type *found, wasmicc_cx_access access, wasmicc_cx_access *out)
{
    if (n == NULL) return 0;
    if (n == found) {
        *out = access;
        return 1;
    }
    if (!access_from(base_of(n), found, access, out) || *out == WASMICC_CXACC_PRIVATE) return 0;
    *out = wasmicc_cx_combine_access(n->cls->base_access, *out);
    return 1;
}

/* Says whether the code being read may use something of base class found through class n. */
static int may_reach(const cx_parser *p, const wasmicc_cx_type *n, const wasmicc_cx_type *found, wasmicc_cx_access access)
{
    for (; n != NULL; n = base_of(n)) {
        wasmicc_cx_access acc;
        if (access_from(n, found, access, &acc) && code_may_access(p, n, acc)) return 1;
        if (n == found || !code_may_access(p, n, n->cls->base_access)) return 0;
    }
    return 1;
}

/* Reports that the first base class on the way from n to found is not public. */
static void report_hidden_base(cx_parser *p, const char *name, const wasmicc_cx_type *n, const wasmicc_cx_type *found, wasmicc_span sp)
{
    while (n != found && n->cls->base_access == WASMICC_CXACC_PUBLIC && base_of(n) != NULL) n = base_of(n);
    if (n == found) return;
    if (name != NULL) {
        cx_error_with(p, sp, n->cls->base_access == WASMICC_CXACC_PRIVATE
                          ? "'%1' cannot be used here, because '%2' inherits '%3' privately"
                          : "'%1' cannot be used here, because '%2' inherits '%3' as protected",
                      NULL, name, cx_type_text(p, n), cx_type_text(p, base_of(n)));
    } else {
        cx_error_types(p, sp, n->cls->base_access == WASMICC_CXACC_PRIVATE ? "'%1' inherits '%2' privately, so it does not convert here"
                                                                           : "'%1' inherits '%2' as protected, so it does not convert here",
                       "write 'public %2'", n, base_of(n));
    }
}

/* Checks a conversion from class from to its base class to. */
void cx_check_base_access(cx_parser *p, const wasmicc_cx_type *from, const wasmicc_cx_type *to, wasmicc_span sp)
{
    if (from->unqual_self != NULL) from = from->unqual_self;
    if (to->unqual_self != NULL) to = to->unqual_self;
    if (from->cls == NULL || from == to || may_reach(p, from, to, WASMICC_CXACC_PUBLIC)) return;
    report_hidden_base(p, NULL, from, to, sp);
}

/* Checks access to member m of owner, found through its derived class named_in, where its access is comb_acc. */
void cx_check_member_access_combined(
    cx_parser *p, const wasmicc_cx_type *named_in, const wasmicc_cx_type *owner, const wasmicc_cx_member *m,
    wasmicc_cx_access comb_acc, wasmicc_span sp)
{
    const wasmicc_cx_type *found;
    if (m == NULL || named_in == NULL) return;
    if (named_in->unqual_self != NULL) named_in = named_in->unqual_self;
    for (found = named_in; found != NULL && found->cls != NULL; found = base_of(found)) {
        if (m >= found->cls->members && m < found->cls->members + found->cls->member_count) break;
    }
    if (found == NULL || found->cls == NULL) {
        if (comb_acc != WASMICC_CXACC_PUBLIC && !code_may_access(p, named_in, comb_acc)) cx_check_member_access(p, owner, m, sp);
        return;
    }
    if (may_reach(p, named_in, found, m->access)) return;
    if (p->holds_access && p->soft_mode == CXSOFT_NONE) {
        cx_held_access *h = (cx_held_access *)wasmicc_arena_calloc(p->arena, 1u, sizeof(cx_held_access));
        h->named_in = named_in;
        h->member = m;
        h->span = sp;
        h->next = p->held;
        p->held = h;
        return;
    }
    if (m->access == WASMICC_CXACC_PUBLIC || code_may_access(p, found, m->access)) {
        report_hidden_base(p, member_text(p, m), named_in, found, sp);
    } else {
        cx_check_member_access(p, found, m, sp);
    }
}

/* Checks each refused access again, now that the function called fn_name and its class are known. */
void cx_check_held_access(cx_parser *p, const char *fn_name)
{
    const cx_held_access *h = p->held;
    const char *saved_fn = p->cur_func_name;
    p->holds_access = 0;
    p->held = NULL;
    if (fn_name != NULL) p->cur_func_name = fn_name;
    for (; h != NULL; h = h->next) {
        cx_check_member_access_combined(p, h->named_in, NULL, h->member, h->member->access, h->span);
    }
    p->cur_func_name = saved_fn;
}

/* Checks access to enumerator es of rec, if it is one. */
void cx_check_enumerator_access(cx_parser *p, const wasmicc_cx_type *rec, const wasmicc_cx_sym *es, wasmicc_span sp)
{
    const wasmicc_cx_type *c = rec->unqual_self != NULL ? rec->unqual_self : rec;
    for (rec = c; c != NULL && c->cls != NULL; c = base_of(c)) {
        wasmicc_cx_member m;
        if (cx_lookup_sym_in((const cx_scope *)c->cls->scope, es->name) != es) continue;
        if (may_reach(p, rec, c, es->access)) return;
        if (es->access == WASMICC_CXACC_PUBLIC || code_may_access(p, c, es->access)) {
            report_hidden_base(p, es->name, rec, c, sp);
            return;
        }
        memset(&m, 0, sizeof(m));
        m.kind = WASMICC_CXMEM_STATIC_VAR;
        m.access = es->access;
        m.name = es->name;
        cx_check_member_access(p, c, &m, sp);
        return;
    }
}

/* Checks access to a type called by its plain name, which a class around this code may have from a base class. */
void cx_check_type_name_access(cx_parser *p, const wasmicc_cx_sym *sym, wasmicc_span sp)
{
    const cx_scope *s;
    for (s = p->scope; s != NULL && sym->name != NULL && cx_lookup_sym_in(s, sym->name) == NULL; s = s->parent) {
        const wasmicc_cx_type *owner = NULL;
        const wasmicc_cx_member *m = s->class_scope == NULL ? NULL
            : cx_find_member_in_hierarchy(s->class_scope, sym->name, WASMICC_CXMEM_TYPEDEF, &owner, NULL);
        if (m == NULL) continue;
        if (m->type == sym->type) cx_check_member_access_combined(p, s->class_scope, owner, m, m->access, sp);
        return;
    }
}

/* A derived class may use a protected member only through objects of its own type; checks that for member m of obj. */
void cx_check_object_access(cx_parser *p, const wasmicc_cx_type *obj, const wasmicc_cx_member *m, wasmicc_span sp)
{
    const wasmicc_cx_type *c = obj;
    if (m->access != WASMICC_CXACC_PROTECTED || m->is_static ||
        (m->kind != WASMICC_CXMEM_FIELD && m->kind != WASMICC_CXMEM_METHOD && m->kind != WASMICC_CXMEM_TEMPLATE)) {
        return;
    }
    if (c->unqual_self != NULL) c = c->unqual_self;
    for (; c != NULL && c->cls != NULL; c = base_of(c)) {
        if (code_may_access(p, c, WASMICC_CXACC_PRIVATE)) return;
        if (m >= c->cls->members && m < c->cls->members + c->cls->member_count) break;
    }
    if (c == NULL || c->cls == NULL) return;
    cx_error_with(p, sp, "'%1' is protected in '%2', so a derived class can only use it on objects of its own type", NULL,
                  member_text(p, m), cx_type_text(p, c), NULL);
}

typedef enum dtor_state { DTOR_USABLE, DTOR_DELETED, DTOR_PRIVATE, DTOR_PROTECTED } dtor_state;

static const wasmicc_cx_type *class_in(const wasmicc_cx_type *t)
{
    while (t != NULL && t->kind == WASMICC_CX_ARRAY) t = t->elem;
    if (t == NULL || !cx_type_is_record(t)) return NULL;
    if (t->unqual_self != NULL) t = t->unqual_self;
    return t->cls != NULL ? t : NULL;
}

/* Says whether the code being read, or class user when it is not NULL, can destroy a rec; *out_part is then the part it cannot. */
static dtor_state dtor_state_of(
    const cx_parser *p, const wasmicc_cx_type *user, const wasmicc_cx_type *rec, int parts_only, const wasmicc_cx_type **out_part)
{
    const wasmicc_cx_class_info *ci = rec->cls;
    const wasmicc_cx_type *part = class_in(ci->base_class);
    dtor_state st = DTOR_USABLE;
    size_t i;
    int known;
    for (i = 0u; !parts_only && i < ci->member_count; ++i) {
        const wasmicc_cx_member *m = &ci->members[i];
        if (m->kind != WASMICC_CXMEM_DTOR) continue;
        *out_part = rec;
        if (m->is_deleted) return DTOR_DELETED;
        if (m->access != WASMICC_CXACC_PUBLIC &&
            !(user != NULL ? class_may_access(user, rec, m->access) : code_may_access(p, rec, m->access))) {
            return m->access == WASMICC_CXACC_PRIVATE ? DTOR_PRIVATE : DTOR_PROTECTED;
        }
        if (!m->is_defaulted) return DTOR_USABLE; /* checked where its body is */
    }
    if (cx_known_fact(rec, CXFACT_PARTS_DIE, &known) && known) return DTOR_USABLE;
    if (part != NULL) st = dtor_state_of(p, rec, part, 0, out_part);
    for (i = 0u; st == DTOR_USABLE && i < ci->member_count; ++i) {
        part = cx_lives_with(rec, &ci->members[i]) ? class_in(ci->members[i].type) : NULL;
        if (part != NULL) st = dtor_state_of(p, rec, part, 0, out_part);
    }
    (void)cx_keep_fact(rec, CXFACT_PARTS_DIE, st == DTOR_USABLE);
    return st;
}

static void check_dtor(cx_parser *p, const wasmicc_cx_type *ty, int parts_only, wasmicc_span sp)
{
    static const char *const own[] = { NULL, "the destructor of '%1' is deleted", "the destructor of '%1' is private",
                                       "the destructor of '%1' is protected" };
    static const char *const inner[] = { NULL, "'%1' cannot be destroyed, because the destructor of '%2' in it is deleted",
                                         "'%1' cannot be destroyed, because the destructor of '%2' in it is private",
                                         "'%1' cannot be destroyed, because the destructor of '%2' in it is protected" };
    const wasmicc_cx_type *rec = class_in(ty), *part = NULL;
    dtor_state st;
    if (rec == NULL || p->in_unevaluated || cx_type_is_dependent(rec)) return;
    st = dtor_state_of(p, NULL, rec, parts_only, &part);
    if (st != DTOR_USABLE) cx_error_types(p, sp, part == rec ? own[st] : inner[st], NULL, rec, part);
}

/* Checks that the code being read can destroy an object of type ty. */
void cx_check_dtor(cx_parser *p, const wasmicc_cx_type *ty, wasmicc_span sp) { check_dtor(p, ty, 0, sp); }

/* Checks that the destructor of rec can destroy its base class and members. */
void cx_check_parts_dtor(cx_parser *p, const wasmicc_cx_type *rec, wasmicc_span sp) { check_dtor(p, rec, 1, sp); }

static int is_punct_at(const cx_parser *p, size_t pos, wasmicc_cpp_punct_id pu)
{
    return pos < p->count && p->toks[pos].kind == WASMICC_TOK_PUNCT && p->toks[pos].subkind == (int)pu;
}

/* Says whether "decltype(...)::" is at pos; after gets the position of the name that follows. */
int cx_decltype_scope_at(const cx_parser *p, size_t pos, size_t *after)
{
    int depth = 0;
    if (pos >= p->count || p->toks[pos].kind != WASMICC_TOK_KEYWORD ||
        p->toks[pos].subkind != WASMICC_CPPKW_DECLTYPE) {
        return 0;
    }
    for (++pos; pos < p->count && p->toks[pos].kind != WASMICC_TOK_EOF; ++pos) {
        if (is_punct_at(p, pos, WASMICC_CPPPUNCT_LPAREN)) depth++;
        else if (is_punct_at(p, pos, WASMICC_CPPPUNCT_RPAREN)) depth--;
        if (depth <= 0) break;
    }
    if (!is_punct_at(p, pos + 1u, WASMICC_CPPPUNCT_COLONCOLON)) return 0;
    if (after != NULL) *after = pos + 2u;
    return 1;
}

/* The type that "decltype(...)" at pos names, without moving the parser. */
const wasmicc_cx_type *cx_decltype_scope(cx_parser *p, size_t pos)
{
    size_t saved_pos = p->pos;
    int saved_pg = p->pending_gt;
    const wasmicc_cx_type *ty;
    p->pos = pos + 1u;
    p->pending_gt = 0;
    ty = cx_parse_decltype(p);
    p->pos = saved_pos;
    p->pending_gt = saved_pg;
    return ty->unqual_self != NULL ? ty->unqual_self : ty;
}

int cx_resolve_qualified_mut_ex(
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
    } else if (cx_decltype_scope_at(p, pos, &pos)) {
        cur_rec = cx_decltype_scope(p, start_pos);
        if (!cx_type_is_record(cur_rec) && cur_rec->kind != WASMICC_CX_ENUM && cur_rec->kind != WASMICC_CX_TPARAM) {
            if (p->soft_mode == CXSOFT_SUBST) p->soft_failed = 1;
            return 0;
        }
    }

    for (;;) {
        if (cur_rec != NULL && pos < p->count) {
            wasmicc_span at = p->toks[pos].span;
            cx_complete_class(p, cur_rec, at);
            if (cur_rec->cls != NULL && cur_rec->cls->is_pending) (void)cx_require_class(p, cur_rec, at);
        }
        if (cur_rec != NULL && pos < p->count && p->toks[pos].kind == WASMICC_TOK_KEYWORD &&
            p->toks[pos].subkind == WASMICC_CPPKW_TEMPLATE) {
            pos++; /* it only says that the next name is a template */
        }
        if (pos + 1u < p->count && p->toks[pos].kind == WASMICC_TOK_IDENT && is_punct_at(p, pos + 1u, WASMICC_CPPPUNCT_LT) &&
            (cur_rec == NULL || cx_type_is_record(cur_rec))) {
            const char *tname = p->toks[pos].text;
            cx_template_def *td = cur_rec != NULL ? cx_find_class_member_template(cur_rec, tname) : cur == NULL
                ? cx_lookup_template(p, tname)
                : cx_lookup_template_in_scope_rec(cur->scope, tname, 0);
            if (td != NULL && td->kind == CXTMPL_VAR) {
                size_t saved_pos = p->pos;
                int saved_pg = p->pending_gt;
                wasmicc_cx_targ_desc *vargs = NULL;
                size_t vacnt = 0u;
                wasmicc_cx_sym *vsym = NULL;
                p->pos = pos + 1u;
                p->pending_gt = 0;
                if (cx_parse_tmpl_arg_list(p, td, &vargs, &vacnt, p->toks[pos].span)) {
                    vsym = cx_instantiate_var_template(p, td, vargs, vacnt, p->toks[pos].span);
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
                ity = cx_parse_and_instantiate_tmpl_type(p, td, p->toks[pos].span);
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
        }
        if (cur_rec != NULL && (cur_rec->kind == WASMICC_CX_STRUCT || cur_rec->kind == WASMICC_CX_UNION) &&
            cur_rec->cls != NULL && pos < p->count && p->toks[pos].kind == WASMICC_TOK_IDENT) {
            const char *mname = p->toks[pos].text;
            const wasmicc_cx_type *owner = NULL;
            const wasmicc_cx_member *cm = cx_find_member_in_hierarchy(cur_rec, mname, -1, &owner, NULL);
            if (cm != NULL && cm->kind == WASMICC_CXMEM_TYPEDEF) {
                cx_check_member_access_combined(p, cur_rec, owner, cm, cm->access, p->toks[pos].span);
            }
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
            {
                const wasmicc_cx_sym *es = cx_find_class_enumerator(cur_rec, mname);
                if (es != NULL) {
                    cx_check_enumerator_access(p, cur_rec, es, p->toks[pos].span);
                    *out_is_enum_val = 1;
                    *out_enum_ty = es->type;
                    *out_enum_val = es->enum_val;
                    *out_end_pos = pos + 1u;
                    if (out_end_gt != NULL) *out_end_gt = end_gt;
                    return 1;
                }
            }
            if (cm != NULL && cm->kind == WASMICC_CXMEM_FIELD && cm->sym != NULL) {
                *out_sym = cm->sym;
                *out_end_pos = pos + 1u;
                if (out_end_gt != NULL) *out_end_gt = end_gt;
                return 1;
            }
            if (p->soft_mode == CXSOFT_SUBST) p->soft_failed = 1;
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
            if (p->soft_mode == CXSOFT_SUBST) p->soft_failed = 1;
            return 0;
        }
        if (cur_rec != NULL && cur_rec->kind == WASMICC_CX_TPARAM &&
            pos < p->count && p->toks[pos].kind == WASMICC_TOK_IDENT) {
            wasmicc_cx_type *dep = wasmicc_cx_type_tparam(p->arena, -1, p->toks[pos].text);
            size_t next = pos + 1u;
            if (is_punct_at(p, next, WASMICC_CPPPUNCT_LT)) (void)cx_skip_tmpl_angles(p, next, &next, &end_gt);
            if (is_punct_at(p, next, WASMICC_CPPPUNCT_COLONCOLON)) {
                cur_rec = dep;
                pos = next + 1u;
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
                *out_end_pos = next;
                if (out_end_gt != NULL) *out_end_gt = end_gt;
                return 1;
            }
        }

        if (pos + 1u >= p->count || p->toks[pos].kind != WASMICC_TOK_IDENT) break;

        if (is_punct_at(p, pos + 1u, WASMICC_CPPPUNCT_LT)) break;

        if (p->toks[pos + 1u].kind != WASMICC_TOK_PUNCT ||
            p->toks[pos + 1u].subkind != WASMICC_CPPPUNCT_COLONCOLON) {
            break;
        }

        {
            const char *seg = p->toks[pos].text;
            cx_namespace *next_ns = cur == NULL ? cx_lookup_ns_unqual(p, seg) : cx_find_child_ns(cur, seg, 1, 0);
            if (next_ns != NULL) {
                cur = next_ns;
                pos += 2u;
                continue;
            }
            {
                wasmicc_cx_sym *es = cur == NULL ? cx_lookup_sym(p, seg) : lookup_sym_in_scope_rec(cur->scope, seg, 0);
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
        cx_template_def *ftd = cx_lookup_template_in_scope_rec(cur->scope, t->text, 0);
        if (ftd != NULL && ftd->kind == CXTMPL_CLASS && *out_sym == NULL &&
            (is_punct_at(p, pos + 1u, WASMICC_CPPPUNCT_LPAREN) || is_punct_at(p, pos + 1u, WASMICC_CPPPUNCT_LBRACE))) {
            *out_ftd = ftd; /* the values that follow give its arguments */
        } else if (ftd != NULL && ftd->kind == CXTMPL_FUNC) {
            *out_ftd = ftd;
            if (pos + 1u < p->count && p->toks[pos + 1u].kind == WASMICC_TOK_PUNCT &&
                p->toks[pos + 1u].subkind == WASMICC_CPPPUNCT_LT &&
                out_ea != NULL && out_ecnt != NULL) {
                size_t saved_pos = p->pos;
                int saved_pg = p->pending_gt;
                p->pos = pos + 1u;
                p->pending_gt = 0;
                if (cx_parse_tmpl_arg_list(p, ftd->next_overload == NULL ? ftd : NULL,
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

int cx_resolve_qualified_mut(
    cx_parser *p, size_t start_pos, size_t *out_end_pos, int *out_end_gt,
    wasmicc_cx_sym **out_sym, const wasmicc_cx_type **out_enum_ty,
    int64_t *out_enum_val, int *out_is_enum_val)
{
    return cx_resolve_qualified_mut_ex(
        p, start_pos, out_end_pos, out_end_gt,
        out_sym, out_enum_ty, out_enum_val, out_is_enum_val,
        NULL, NULL, NULL, NULL);
}

/* Says whether the name at pos ends in "operator", as in std::operator<; op gets the place of that keyword. */
int cx_operator_name_at(const cx_parser *p, size_t pos, size_t *op)
{
    int first = !is_punct_at(p, pos, WASMICC_CPPPUNCT_COLONCOLON);
    if (!first) pos++;
    while (pos < p->count && p->toks[pos].kind == WASMICC_TOK_IDENT) {
        size_t next = pos + 1u;
        if (is_punct_at(p, next, WASMICC_CPPPUNCT_LT)) {
            if (first && cx_lookup_template(p, p->toks[pos].text) == NULL) return 0;
            if (!cx_skip_tmpl_angle_pos(p, next, &next)) return 0;
        }
        if (!is_punct_at(p, next, WASMICC_CPPPUNCT_COLONCOLON)) return 0;
        pos = next + 1u;
        first = 0;
    }
    if (pos >= p->count || p->toks[pos].kind != WASMICC_TOK_KEYWORD ||
        p->toks[pos].subkind != WASMICC_CPPKW_OPERATOR) {
        return 0;
    }
    *op = pos;
    return 1;
}

/* Finds the namespace or class that the names before op stand for; on failure rec may be a dependent or incomplete type. */
int cx_resolve_operator_scope(cx_parser *p, size_t op, cx_namespace **out_ns, const wasmicc_cx_type **out_rec)
{
    cx_namespace *ns = NULL;
    const wasmicc_cx_type *rec = NULL;
    size_t pos = p->pos;
    if (is_punct_at(p, pos, WASMICC_CPPPUNCT_COLONCOLON)) {
        ns = p->global_ns;
        pos++;
    }
    while (pos < op) {
        const char *name;
        if (p->toks[pos].kind == WASMICC_TOK_KEYWORD && p->toks[pos].subkind == WASMICC_CPPKW_TEMPLATE && ++pos == op) break;
        name = p->toks[pos].text;
        if (is_punct_at(p, pos + 1u, WASMICC_CPPPUNCT_LT)) {
            cx_template_def *td = rec != NULL ? cx_find_class_member_template(rec, name)
                : ns != NULL ? cx_lookup_template_in_scope_rec(ns->scope, name, 0) : cx_lookup_template(p, name);
            if (td == NULL || (td->kind != CXTMPL_CLASS && td->kind != CXTMPL_ALIAS)) return 0;
            p->pos = pos + 1u;
            rec = cx_parse_and_instantiate_tmpl_type(p, td, p->toks[pos].span);
            pos = p->pos + 1u;
        } else {
            cx_namespace *next = rec != NULL ? NULL
                : ns != NULL ? cx_find_child_ns(ns, name, 1, 0) : cx_lookup_ns_unqual(p, name);
            if (next != NULL) {
                ns = next;
            } else if (rec != NULL) {
                const wasmicc_cx_member *m = cx_find_member_in_hierarchy(rec, name, WASMICC_CXMEM_TYPEDEF, NULL, NULL);
                rec = m != NULL ? m->type : cx_base_named(rec, name);
            } else {
                const wasmicc_cx_sym *s = ns != NULL ? lookup_sym_in_scope_rec(ns->scope, name, 0) : cx_lookup_sym(p, name);
                rec = s != NULL && s->kind == WASMICC_CXSYM_TYPEDEF ? s->type : NULL;
            }
            pos += 2u;
            if (next != NULL) continue;
        }
        if (rec != NULL && rec->kind == WASMICC_CX_TPARAM) {
            *out_rec = pos < op ? wasmicc_cx_type_tparam(p->arena, -1, p->toks[op - 2u].text) : rec;
            return 0;
        }
        if (!cx_type_is_record(rec)) return 0;
        if (rec->unqual_self != NULL) rec = rec->unqual_self;
        cx_complete_class(p, rec, p->toks[op].span);
        if (rec->cls == NULL) {
            if (pos >= op) *out_rec = rec;
            return 0;
        }
    }
    *out_ns = ns;
    *out_rec = rec;
    return 1;
}

void cx_add_cand_sym(wasmicc_cx_sym ***cands, size_t *cnt, size_t *cap, wasmicc_arena *arena, wasmicc_cx_sym *sym)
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

void cx_collect_scope_cands_rec(
    const cx_scope *s, const char *name, wasmicc_cx_sym ***cands, size_t *cnt, size_t *cap,
    wasmicc_arena *arena, int depth)
{
    size_t i;
    if (s == NULL || name == NULL || depth > 16) return;
    for (i = newest_entry(s, CXNAMES_SYMS, name); i > 0u; i = entry_below(s, CXNAMES_SYMS, name, i)) {
        if (s->syms[i - 1u]->kind == WASMICC_CXSYM_FUNC) cx_add_cand_sym(cands, cnt, cap, arena, s->syms[i - 1u]);
    }
    for (i = 0u; i < s->using_ns_count; ++i) {
        if (s->using_ns[i] != NULL && s->using_ns[i]->scope != NULL) {
            cx_collect_scope_cands_rec(s->using_ns[i]->scope, name, cands, cnt, cap, arena, depth + 1);
        }
    }
}

/* Drops the functions from start on that a template, read again later, could not see where it was written. */
static size_t drop_later(const cx_parser *p, wasmicc_cx_sym **cands, size_t start, size_t cnt)
{
    size_t i, kept = start;
    for (i = start; i < cnt; ++i) if (cands[i]->declared_at <= p->pos) cands[kept++] = cands[i];
    return kept;
}

/* Collects the functions and function templates called name in the nearest scope that has any. */
void cx_collect_lexical_cands(
    cx_parser *p, const char *name, wasmicc_cx_sym ***cands, size_t *cnt, size_t *cap,
    cx_template_def **tmpls)
{
    const cx_scope *s;
    for (s = p->scope; s != NULL; s = s->parent) {
        size_t before = *cnt;
        cx_template_def *td;
        const wasmicc_cx_sym *non_fn = cx_lookup_sym_in(s, name);
        if (non_fn != NULL && non_fn->kind != WASMICC_CXSYM_FUNC) break;
        cx_collect_scope_cands_rec(s, name, cands, cnt, cap, p->arena, 0);
        if (s->class_scope == NULL) *cnt = drop_later(p, *cands, before, *cnt);
        td = tmpls != NULL && s->class_scope == NULL ? cx_lookup_template_in_scope_rec(s, name, 0) : NULL;
        if (td != NULL && td->kind == CXTMPL_FUNC) td = cx_visible_tmpls(p, td);
        if (td != NULL && td->kind == CXTMPL_FUNC) {
            cx_tmpl_list_add(p, tmpls, td);
            break;
        }
        if (*cnt > before) break;
    }
}

/* The namespace a class or enum was declared in, and how many of its outer names are namespaces. */
cx_namespace *cx_ns_of_type(const cx_parser *p, const wasmicc_cx_type *ty, size_t *out_used)
{
    cx_namespace *cur = p->global_ns;
    size_t i, k;
    *out_used = ty->ns_count;
    if (ty->tmpl_def != NULL) return ((const cx_template_def *)ty->tmpl_def)->def_ns;
    for (i = 0u; i < ty->ns_count && ty->ns_parts != NULL; ++i) {
        cx_namespace *next = cx_find_child_ns(cur, ty->ns_parts[i], 0, 0);
        for (k = 0u; next == NULL && k < cur->child_count; ++k) {
            if (cur->children[k]->is_anon && strcmp(ty->ns_parts[i], "_GLOBAL__N_1") == 0) next = cur->children[k];
        }
        if (next == NULL) break; /* the rest are enclosing classes */
        cur = next;
    }
    *out_used = i;
    return cur;
}

static void collect_adl(
    cx_parser *p, const wasmicc_cx_type *ty, const char *name, wasmicc_cx_sym ***cands,
    size_t *cnt, size_t *cap, cx_template_def **tmpls, int is_targ, int depth)
{
    const cx_namespace *ns;
    size_t used;
    size_t i, k;
    if (depth > 16) return;
    while (ty != NULL && (ty->kind == WASMICC_CX_PTR || ty->kind == WASMICC_CX_LREF ||
                          ty->kind == WASMICC_CX_RREF || ty->kind == WASMICC_CX_ARRAY)) {
        ty = (ty->kind == WASMICC_CX_ARRAY) ? ty->elem : ty->pointee;
    }
    if (ty == NULL) return;
    if (ty->unqual_self != NULL) ty = ty->unqual_self;
    if (ty->kind == WASMICC_CX_FUNC) {
        collect_adl(p, ty->ret, name, cands, cnt, cap, tmpls, 0, depth + 1);
        for (i = 0u; i < ty->param_count; ++i) {
            collect_adl(p, ty->params[i], name, cands, cnt, cap, tmpls, 0, depth + 1);
        }
        return;
    }
    if (ty->kind != WASMICC_CX_STRUCT && ty->kind != WASMICC_CX_UNION && ty->kind != WASMICC_CX_ENUM) return;
    ns = cx_ns_of_type(p, ty, &used);
    if (ns != NULL && ns->scope != NULL) {
        cx_collect_scope_cands_rec(ns->scope, name, cands, cnt, cap, p->arena, 0);
        if (tmpls != NULL) cx_tmpl_list_add(p, tmpls, cx_lookup_template_in_scope_rec(ns->scope, name, 0));
    }
    if (ty->cls == NULL || is_targ) return;
    cx_complete_class(p, ty, cx_peek(p)->span);
    for (i = 0u; i < ty->cls->friend_sym_count; ++i) {
        if (strcmp(ty->cls->friend_syms[i]->name, name) == 0) {
            cx_add_cand_sym(cands, cnt, cap, p->arena, ty->cls->friend_syms[i]);
        }
    }
    for (i = 0u; tmpls != NULL && i < ty->cls->friend_tmpl_count; ++i) {
        cx_template_def *td = (cx_template_def *)ty->cls->friend_tmpls[i];
        if (td->kind == CXTMPL_FUNC && strcmp(td->name, name) == 0) cx_tmpl_list_add(p, tmpls, td);
    }
    collect_adl(p, ty->cls->base_class, name, cands, cnt, cap, tmpls, 0, depth + 1);
    for (i = 0u; i < ty->tmpl_arg_count; ++i) {
        const wasmicc_cx_targ_desc *a = &ty->tmpl_args[i];
        if (a->kind == 0) collect_adl(p, a->type, name, cands, cnt, cap, tmpls, 1, depth + 1);
        for (k = 0u; a->kind == 3 && k < a->pack_count; ++k) {
            if (a->pack_elems[k].kind != 0) continue;
            collect_adl(p, a->pack_elems[k].type, name, cands, cnt, cap, tmpls, 1, depth + 1);
        }
    }
}

/* Collects the functions that argument-dependent lookup finds for an argument of type ty. */
void cx_collect_adl_cands_for_type(
    cx_parser *p, const wasmicc_cx_type *ty, const char *name,
    wasmicc_cx_sym ***cands, size_t *cnt, size_t *cap, cx_template_def **tmpls)
{
    collect_adl(p, ty, name, cands, cnt, cap, tmpls, 0, 0);
}

/* Finds the best conversion function to dst among the const or the other members of a class and its bases. */
static wasmicc_cx_sym *find_conv_op(
    const wasmicc_cx_type *src_cls, const wasmicc_cx_type *dst, int allow_explicit, int is_const)
{
    const wasmicc_cx_type *to = wasmicc_cx_type_strip_ref(dst);
    wasmicc_cx_sym *near = NULL, *second = NULL;
    size_t i;
    while (src_cls != NULL) {
        if (src_cls->unqual_self != NULL) src_cls = src_cls->unqual_self;
        if (src_cls->cls == NULL) break;
        for (i = 0u; i < src_cls->cls->member_count; ++i) {
            const wasmicc_cx_member *m = &src_cls->cls->members[i];
            const wasmicc_cx_type *ret;
            if (m->kind != WASMICC_CXMEM_METHOD || !m->is_conversion || m->sym == NULL || m->type == NULL ||
                m->type->ret == NULL || (m->is_explicit && !allow_explicit) || !m->is_const_method != !is_const) {
                continue;
            }
            if (wasmicc_cx_type_equal_unqual(m->type->ret, dst)) return m->sym;
            ret = wasmicc_cx_type_strip_ref(m->type->ret);
            if (near == NULL && wasmicc_cx_type_equal_unqual(ret, to)) near = m->sym;
            if (second == NULL && !m->is_explicit && to->kind != WASMICC_CX_ENUM && wasmicc_cx_type_is_arith(ret) &&
                wasmicc_cx_type_is_arith(to) && !(dst->kind == WASMICC_CX_RREF && m->type->ret->kind == WASMICC_CX_LREF)) {
                second = m->sym;
            }
        }
        src_cls = src_cls->cls->base_class;
    }
    return near != NULL ? near : second;
}

/* Finds the conversion function to dst of a class; an object that is not const prefers its other members. */
wasmicc_cx_sym *cx_find_conv_op_sym(
    const wasmicc_cx_type *src_cls, const wasmicc_cx_type *dst, int allow_explicit)
{
    wasmicc_cx_sym *sym = NULL;
    if (src_cls != NULL && !src_cls->is_const) sym = find_conv_op(src_cls, dst, allow_explicit, 0);
    return sym != NULL ? sym : find_conv_op(src_cls, dst, allow_explicit, 1);
}

/* Gives the type of member name of owner, declared as ty, when it is reached through an object of type obj. */
const wasmicc_cx_type *cx_member_type(
    cx_parser *p, const wasmicc_cx_type *obj, const wasmicc_cx_type *owner, const char *name, const wasmicc_cx_type *ty)
{
    const wasmicc_cx_member *m;
    if (obj == NULL || !obj->is_const || ty == NULL) return ty;
    m = owner->cls != NULL ? cx_find_class_member(owner, name, WASMICC_CXMEM_FIELD) : NULL;
    return m != NULL && m->is_mutable ? ty : cx_const_object(p, ty);
}

/* Says whether a block of the current function has a template called name, which then hides class members. */
int cx_has_local_template(const cx_parser *p, const char *name)
{
    const cx_scope *s;
    for (s = p->scope; s != NULL && s->class_scope == NULL && s->parent != NULL; s = s->parent) {
        if (cx_lookup_template_in(s, name) != NULL) return 1;
        if (s->kind == CXSCOPE_FUNC) break;
    }
    return 0;
}

wasmicc_cx_sym *cx_lookup_local_above_class(const cx_parser *p, const char *name)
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

wasmicc_cx_sym *cx_lookup_func_by_mangled(const cx_scope *s, const char *mname)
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
