/* Template argument deduction, constraint checks and partial ordering. */
#include "cpp_internal.h"

#include <string.h>

/* How a pattern may differ from the type it is matched with. */
typedef enum cx_match_mode {
    CXMATCH_EXACT = 0, /* specialisations and nested types: no difference */
    CXMATCH_CALL       /* call arguments: conversions are checked after deduction */
} cx_match_mode;

typedef struct cx_unify {
    cx_parser *p;
    wasmicc_cx_targ_desc *ded;
    int *has;
    const int *is_explicit;
    const cx_tparam *tparams;
    size_t tpcnt;
    int score;
    cx_deduce_fail *why; /* gets the reason of a failure, or NULL */
} cx_unify;

static int unify_type(cx_unify *u, const wasmicc_cx_type *pat, const wasmicc_cx_type *conc, cx_match_mode mode);

static int is_punct_tok(const cx_parser *p, size_t pos, wasmicc_cpp_punct_id pu)
{
    return pos < p->count && p->toks[pos].kind == WASMICC_TOK_PUNCT && p->toks[pos].subkind == (int)pu;
}

int cx_targs_equal(
    const wasmicc_cx_targ_desc *a, size_t acnt, const wasmicc_cx_targ_desc *b, size_t bcnt)
{
    size_t k;
    if (acnt != bcnt) return 0;
    for (k = 0u; k < acnt; ++k) {
        if (!cx_targ_equal(&a[k], &b[k])) return 0;
    }
    return 1;
}

int cx_targ_equal(const wasmicc_cx_targ_desc *a, const wasmicc_cx_targ_desc *b)
{
    if (a->kind != b->kind) return 0;
    if (a->kind == 0) return cx_type_strict_equal(a->type, b->type);
    if (a->kind == 1) {
        return a->val == b->val && a->tparam_idx == b->tparam_idx && a->dependent == b->dependent;
    }
    if (a->kind == 3) return cx_targs_equal(a->pack_elems, a->pack_count, b->pack_elems, b->pack_count);
    return a->tmpl_def == b->tmpl_def && a->tparam_idx == b->tparam_idx;
}

int cx_targ_is_dependent(const wasmicc_cx_targ_desc *a)
{
    size_t k;
    if (a == NULL) return 0;
    if (a->is_pack_exp) return 1;
    if (a->kind == 0) return cx_type_is_dependent(a->type);
    if (a->kind == 3) {
        for (k = 0u; k < a->pack_count; ++k) {
            if (cx_targ_is_dependent(&a->pack_elems[k])) return 1;
        }
        return 0;
    }
    return a->dependent || a->tparam_idx >= 0;
}

int cx_type_is_dependent(const wasmicc_cx_type *t)
{
    size_t i;
    if (t == NULL) return 0;
    switch (t->kind) {
    case WASMICC_CX_TPARAM:
        return 1;
    case WASMICC_CX_PTR:
    case WASMICC_CX_LREF:
    case WASMICC_CX_RREF:
        return cx_type_is_dependent(t->pointee);
    case WASMICC_CX_MEMPTR:
        return cx_type_is_dependent(t->owner_class) || cx_type_is_dependent(t->pointee);
    case WASMICC_CX_ARRAY:
        return t->array_len_tparam_idx >= 0 || t->array_len == CX_DEPENDENT_LEN || cx_type_is_dependent(t->elem);
    case WASMICC_CX_FUNC:
        if (cx_type_is_dependent(t->ret)) return 1;
        for (i = 0u; i < t->param_count; ++i) {
            if (cx_type_is_dependent(t->params[i])) return 1;
        }
        return 0;
    default:
        return 0;
    }
}

/* Marks the template parameter packs a pattern names outside its own "..." expansions. */
static int mark_packs(const wasmicc_cx_targ_desc *pat, const cx_unify *u, int *flags);

static int mark_type_packs(const wasmicc_cx_type *t, const cx_unify *u, int *flags)
{
    size_t i;
    int found = 0;
    if (t == NULL) return 0;
    if (t->kind == WASMICC_CX_TPARAM) {
        if (t->tmpl_def == NULL && t->tparam_idx >= 0 && (size_t)t->tparam_idx < u->tpcnt &&
            u->tparams[t->tparam_idx].is_pack) {
            if (flags != NULL) flags[t->tparam_idx] = 1;
            found = 1;
        }
        for (i = 0u; i < t->tmpl_arg_count; ++i) {
            if (mark_packs(&t->tmpl_args[i], u, flags)) found = 1;
        }
        return found;
    }
    if (t->kind == WASMICC_CX_PTR || t->kind == WASMICC_CX_LREF || t->kind == WASMICC_CX_RREF) {
        return mark_type_packs(t->pointee, u, flags);
    }
    if (t->kind == WASMICC_CX_MEMPTR) {
        found = mark_type_packs(t->owner_class, u, flags);
        return mark_type_packs(t->pointee, u, flags) || found;
    }
    if (t->kind == WASMICC_CX_ARRAY) return mark_type_packs(t->elem, u, flags);
    if (t->kind == WASMICC_CX_FUNC) return mark_type_packs(t->ret, u, flags);
    return 0;
}

static int mark_packs(const wasmicc_cx_targ_desc *pat, const cx_unify *u, int *flags)
{
    size_t k;
    int found = 0;
    if (pat->is_pack_exp) return 0;
    if (pat->kind == 0) return mark_type_packs(pat->type, u, flags);
    if (pat->kind == 3) {
        for (k = 0u; k < pat->pack_count; ++k) {
            if (mark_packs(&pat->pack_elems[k], u, flags)) found = 1;
        }
        return found;
    }
    if (pat->tparam_idx >= 0 && (size_t)pat->tparam_idx < u->tpcnt && u->tparams[pat->tparam_idx].is_pack) {
        if (flags != NULL) flags[pat->tparam_idx] = 1;
        return 1;
    }
    return 0;
}

/* Says whether the identifier at pos, with any namespaces before it, names a template. */
static int names_template_at(const cx_parser *p, size_t pos, size_t floor)
{
    size_t first = pos;
    cx_namespace *ns = NULL;
    if (pos > floor && p->toks[pos - 1u].kind == WASMICC_TOK_KEYWORD &&
        p->toks[pos - 1u].subkind == WASMICC_CPPKW_TEMPLATE) {
        return 1;
    }
    while (first >= floor + 2u && is_punct_tok(p, first - 1u, WASMICC_CPPPUNCT_COLONCOLON) &&
           p->toks[first - 2u].kind == WASMICC_TOK_IDENT) {
        first -= 2u;
    }
    if (first > floor && is_punct_tok(p, first - 1u, WASMICC_CPPPUNCT_COLONCOLON)) {
        if (first >= floor + 2u && !(p->toks[first - 2u].kind == WASMICC_TOK_PUNCT &&
                                     p->toks[first - 2u].subkind != WASMICC_CPPPUNCT_GT &&
                                     p->toks[first - 2u].subkind != WASMICC_CPPPUNCT_RSHIFT)) {
            return 0;
        }
        ns = p->global_ns;
    }
    if (first == pos && ns == NULL) return cx_lookup_template(p, p->toks[pos].text) != NULL;
    for (; first < pos; first += 2u) {
        ns = ns == NULL ? cx_lookup_ns_unqual(p, p->toks[first].text)
                        : cx_find_child_ns(ns, p->toks[first].text, 1, 0);
        if (ns == NULL) return 0;
    }
    return cx_lookup_template_in_scope_rec(ns->scope, p->toks[pos].text, 0) != NULL;
}

/* Returns where the template argument at start ends; *out_half_gt is set when it ends inside ">>". */
size_t cx_skip_tmpl_arg(const cx_parser *p, size_t start, int *out_half_gt)
{
    size_t pos = start;
    int adepth = 0, pdepth = 0;
    *out_half_gt = 0;
    while (pos < p->count && p->toks[pos].kind != WASMICC_TOK_EOF) {
        const wasmicc_tok *t = &p->toks[pos];
        if (t->kind == WASMICC_TOK_PUNCT) {
            switch ((wasmicc_cpp_punct_id)t->subkind) {
            case WASMICC_CPPPUNCT_LPAREN:
            case WASMICC_CPPPUNCT_LBRACKET:
            case WASMICC_CPPPUNCT_LBRACE:
                pdepth++;
                break;
            case WASMICC_CPPPUNCT_RPAREN:
            case WASMICC_CPPPUNCT_RBRACKET:
            case WASMICC_CPPPUNCT_RBRACE:
                if (pdepth == 0) return pos;
                pdepth--;
                break;
            case WASMICC_CPPPUNCT_COMMA:
                if (pdepth == 0 && adepth == 0) return pos;
                break;
            case WASMICC_CPPPUNCT_LT:
                if (pdepth == 0 && pos > start && p->toks[pos - 1u].kind == WASMICC_TOK_IDENT &&
                    names_template_at(p, pos - 1u, start)) {
                    adepth++;
                } else if (pdepth == 0 && pos > start && p->toks[pos - 1u].kind == WASMICC_TOK_KEYWORD) {
                    adepth++; /* static_cast<T> and the like */
                }
                break;
            case WASMICC_CPPPUNCT_GT:
                if (pdepth > 0) break;
                if (adepth == 0) return pos;
                adepth--;
                break;
            case WASMICC_CPPPUNCT_RSHIFT:
                if (pdepth > 0) break;
                if (adepth == 0) return pos;
                if (adepth == 1) {
                    *out_half_gt = 1;
                    return pos + 1u;
                }
                adepth -= 2;
                break;
            default:
                break;
            }
        }
        pos++;
    }
    return pos;
}

int cx_range_is_dependent(const cx_parser *p, size_t start, size_t end)
{
    size_t k, e;
    for (k = start; k < end && k < p->count; ++k) {
        const wasmicc_cx_sym *sym;
        const cx_template_def *td;
        const cx_tpack_binding *tb;
        const char *name = p->toks[k].text;
        if (p->toks[k].kind != WASMICC_TOK_IDENT) continue;
        if (k > start && (is_punct_tok(p, k - 1u, WASMICC_CPPPUNCT_COLONCOLON) ||
                          is_punct_tok(p, k - 1u, WASMICC_CPPPUNCT_DOT) ||
                          is_punct_tok(p, k - 1u, WASMICC_CPPPUNCT_ARROW))) {
            continue;
        }
        sym = cx_lookup_sym(p, name);
        if (sym != NULL && (sym->is_tparam_nontype || cx_type_is_dependent(sym->type))) return 1;
        td = cx_lookup_template(p, name);
        if (td != NULL && td->has_body == -1) return 1;
        tb = cx_lookup_tpack(p, name);
        for (e = 0u; tb != NULL && e < tb->count; ++e) {
            if (cx_targ_is_dependent(&tb->elems[e])) return 1;
        }
    }
    return 0;
}

/* ---------- Matching a pattern with a type ---------- */

static int bind_deduced(cx_unify *u, int idx, const wasmicc_cx_targ_desc *arg)
{
    if (u->has[idx]) {
        if (u->is_explicit != NULL && u->is_explicit[idx]) return 1;
        if (cx_targ_equal(&u->ded[idx], arg)) return 1;
        if (u->why != NULL && u->tparams[idx].name != NULL && arg->kind == 0 && u->ded[idx].kind == 0) {
            u->why->kind = CXFAIL_CLASH;
            u->why->name = u->tparams[idx].name;
            u->why->first = u->ded[idx].type;
            u->why->second = arg->type;
        }
        return 0;
    }
    u->ded[idx] = *arg;
    u->has[idx] = 1;
    return 1;
}

static int bind_deduced_type(cx_unify *u, int idx, const wasmicc_cx_type *ty)
{
    wasmicc_cx_targ_desc arg;
    memset(&arg, 0, sizeof(arg));
    arg.type = ty;
    arg.tparam_idx = -1;
    return bind_deduced(u, idx, &arg);
}

static int is_deducible_idx(const cx_unify *u, int idx)
{
    return idx >= 0 && (size_t)idx < u->tpcnt;
}

static int unify_targ(cx_unify *u, const wasmicc_cx_targ_desc *pa, const wasmicc_cx_targ_desc *ca)
{
    if (pa->kind != ca->kind) return 0;
    if (pa->kind == 0) return unify_type(u, pa->type, ca->type, CXMATCH_EXACT);
    if (is_deducible_idx(u, pa->tparam_idx)) {
        wasmicc_cx_targ_desc arg = *ca;
        arg.is_pack_exp = 0;
        return bind_deduced(u, pa->tparam_idx, &arg);
    }
    if (pa->dependent || pa->tparam_idx >= 0) return 1;
    u->score += 4;
    return cx_targ_equal(pa, ca);
}

/* Deduces from one call argument, following the rules for references and by-value parameters. */
static int unify_param(cx_unify *u, const wasmicc_cx_type *pat, const wasmicc_cx_type *at, int is_lval)
{
    if (pat == NULL || at == NULL) return 0;
    if (!cx_type_is_dependent(pat)) return 1;
    if (wasmicc_cx_type_is_ref(at)) {
        is_lval = (at->kind == WASMICC_CX_LREF);
        at = at->pointee;
    }
    if (at->kind == WASMICC_CX_FUNC) is_lval = 1;
    if (wasmicc_cx_type_is_ref(pat)) {
        const wasmicc_cx_type *pt = pat->pointee;
        if (pat->kind == WASMICC_CX_RREF && pt->kind == WASMICC_CX_TPARAM && pt->tmpl_def == NULL &&
            is_deducible_idx(u, pt->tparam_idx) && !pt->is_const && !pt->is_volatile) {
            return bind_deduced_type(
                u, pt->tparam_idx, is_lval ? wasmicc_cx_type_lref(u->p->arena, at) : at);
        }
        return unify_type(u, pt, at, CXMATCH_CALL);
    }
    at = wasmicc_cx_type_decay(u->p->arena, at);
    if (at->is_const || at->is_volatile) at = wasmicc_cx_type_unqual(u->p->arena, at);
    if (pat->is_const || pat->is_volatile) pat = wasmicc_cx_type_unqual(u->p->arena, pat);
    return unify_type(u, pat, at, CXMATCH_CALL);
}

/* Matches a "..." pattern with the remaining arguments; lvals is set for call arguments. */
static int unify_pack(
    cx_unify *u, const wasmicc_cx_targ_desc *pat, const wasmicc_cx_targ_desc *conc,
    const int *lvals, size_t n)
{
    wasmicc_arena *arena = u->p->arena;
    int *flags = (int *)wasmicc_arena_calloc(arena, u->tpcnt + 1u, sizeof(int));
    wasmicc_cx_targ_desc *ded = (wasmicc_cx_targ_desc *)wasmicc_arena_alloc(
        arena, (u->tpcnt + 1u) * sizeof(wasmicc_cx_targ_desc));
    wasmicc_cx_targ_desc **packs = (wasmicc_cx_targ_desc **)wasmicc_arena_calloc(
        arena, u->tpcnt + 1u, sizeof(wasmicc_cx_targ_desc *));
    int *has = (int *)wasmicc_arena_alloc(arena, (u->tpcnt + 1u) * sizeof(int));
    wasmicc_cx_targ_desc one = *pat;
    size_t i, t;
    one.is_pack_exp = 0;
    if (!mark_packs(&one, u, flags)) return 1;
    for (t = 0u; t < u->tpcnt; ++t) {
        if (flags[t] && n > 0u) {
            packs[t] = (wasmicc_cx_targ_desc *)wasmicc_arena_calloc(arena, n, sizeof(wasmicc_cx_targ_desc));
        }
    }
    for (i = 0u; i < n; ++i) {
        cx_unify sub = *u;
        int ok;
        memcpy(ded, u->ded, u->tpcnt * sizeof(wasmicc_cx_targ_desc));
        memcpy(has, u->has, u->tpcnt * sizeof(int));
        for (t = 0u; t < u->tpcnt; ++t) {
            if (flags[t]) has[t] = 0;
        }
        sub.ded = ded;
        sub.has = has;
        ok = lvals != NULL ? unify_param(&sub, one.type, conc[i].type, lvals[i])
                           : unify_targ(&sub, &one, &conc[i]);
        if (!ok) return 0;
        u->score = sub.score;
        for (t = 0u; t < u->tpcnt; ++t) {
            if (flags[t]) {
                if (!has[t]) return 0;
                packs[t][i] = ded[t];
            } else if (has[t] && !u->has[t]) {
                u->ded[t] = ded[t];
                u->has[t] = 1;
            }
        }
    }
    for (t = 0u; t < u->tpcnt; ++t) {
        wasmicc_cx_targ_desc arg;
        if (!flags[t]) continue;
        memset(&arg, 0, sizeof(arg));
        arg.kind = 3;
        arg.tparam_idx = -1;
        arg.pack_elems = packs[t];
        arg.pack_count = n;
        if (!bind_deduced(u, (int)t, &arg)) return 0;
    }
    return 1;
}

static wasmicc_cx_targ_desc *flatten_targs(
    cx_parser *p, const wasmicc_cx_targ_desc *args, size_t cnt, size_t *out_cnt)
{
    size_t i, k, n = 0u;
    wasmicc_cx_targ_desc *out;
    for (i = 0u; i < cnt; ++i) n += args[i].kind == 3 ? args[i].pack_count : 1u;
    out = (wasmicc_cx_targ_desc *)wasmicc_arena_calloc(p->arena, n + 1u, sizeof(wasmicc_cx_targ_desc));
    n = 0u;
    for (i = 0u; i < cnt; ++i) {
        if (args[i].kind != 3) {
            out[n++] = args[i];
            continue;
        }
        for (k = 0u; k < args[i].pack_count; ++k) out[n++] = args[i].pack_elems[k];
    }
    *out_cnt = n;
    return out;
}

static int unify_targs(
    cx_unify *u, const wasmicc_cx_targ_desc *pats, size_t pcnt,
    const wasmicc_cx_targ_desc *conc, size_t ccnt)
{
    size_t i, pn = 0u, cn = 0u;
    wasmicc_cx_targ_desc *pf = flatten_targs(u->p, pats, pcnt, &pn);
    wasmicc_cx_targ_desc *cf = flatten_targs(u->p, conc, ccnt, &cn);
    for (i = 0u; i < pn; ++i) {
        if (pf[i].is_pack_exp) return unify_pack(u, &pf[i], &cf[i < cn ? i : cn], NULL, i < cn ? cn - i : 0u);
        if (i >= cn || cf[i].is_pack_exp) return 0;
        if (!unify_targ(u, &pf[i], &cf[i])) return 0;
    }
    return pn == cn;
}

/* Says whether an argument of a class is what its template gives by default there. */
int cx_is_default_targ(cx_parser *p, const wasmicc_cx_type *cls, size_t k)
{
    const cx_template_def *td = (const cx_template_def *)cls->tmpl_def;
    wasmicc_cx_targ_desc arg;
    cx_soft_ctx soft;
    int ok;
    if (k >= td->param_count || !td->params[k].has_default) return 0;
    memset(&arg, 0, sizeof(arg));
    cx_soft_enter(p, &soft, CXSOFT_SUBST);
    ok = cx_parse_tmpl_default(p, td, k, cls->tmpl_args, &arg, td->span);
    if (cx_soft_leave(p, &soft)) ok = 0;
    return ok && cx_targ_equal(&arg, &cls->tmpl_args[k]);
}

/* Counts the arguments of a class that C<args> must name when C is deduced: the last ones may be defaults. */
static size_t needed_targs(cx_unify *u, const wasmicc_cx_type *pat, const wasmicc_cx_type *cls)
{
    size_t i, pn = 0u, n = cls->tmpl_arg_count;
    const wasmicc_cx_targ_desc *pf = flatten_targs(u->p, pat->tmpl_args, pat->tmpl_arg_count, &pn);
    for (i = 0u; i < pn; ++i) {
        if (pf[i].is_pack_exp) return n;
    }
    while (n > pn && cx_is_default_targ(u->p, cls, n - 1u)) --n;
    return n;
}

/* Matches C<args> with a class made from C, or for call arguments with one of its bases. */
static int unify_template_id(
    cx_unify *u, const wasmicc_cx_type *pat, const wasmicc_cx_type *conc, cx_match_mode mode)
{
    wasmicc_arena *arena = u->p->arena;
    const wasmicc_cx_type *cur = conc;
    size_t dsz = u->tpcnt * sizeof(wasmicc_cx_targ_desc), hsz = u->tpcnt * sizeof(int);
    wasmicc_cx_targ_desc *ded = NULL;
    int *has = NULL;
    int score = u->score;
    if (u->tpcnt > 0u) {
        ded = (wasmicc_cx_targ_desc *)wasmicc_arena_alloc(arena, dsz);
        has = (int *)wasmicc_arena_alloc(arena, hsz);
        memcpy(ded, u->ded, dsz);
        memcpy(has, u->has, hsz);
    }
    while (cur != NULL) {
        int ok = cur->tmpl_def != NULL;
        size_t acnt = cur->tmpl_arg_count;
        if (ok && is_deducible_idx(u, pat->tparam_idx)) {
            wasmicc_cx_targ_desc arg;
            memset(&arg, 0, sizeof(arg));
            arg.kind = 2;
            arg.tmpl_def = cur->tmpl_def;
            arg.tmpl_name = ((const cx_template_def *)cur->tmpl_def)->name;
            arg.tparam_idx = -1;
            ok = bind_deduced(u, pat->tparam_idx, &arg);
            if (ok) acnt = needed_targs(u, pat, cur);
        } else if (ok) {
            ok = pat->tmpl_def == cur->tmpl_def;
        }
        if (ok && unify_targs(u, pat->tmpl_args, pat->tmpl_arg_count, cur->tmpl_args, acnt)) {
            u->score += 2;
            return 1;
        }
        if (u->tpcnt > 0u) {
            memcpy(u->ded, ded, dsz);
            memcpy(u->has, has, hsz);
        }
        u->score = score;
        if (mode != CXMATCH_CALL || cur->cls == NULL) return 0;
        cx_complete_class(u->p, cur, (wasmicc_span){0});
        cur = cur->cls->base_class;
        if (cur != NULL && cur->unqual_self != NULL) cur = cur->unqual_self;
    }
    return 0;
}

static int unify_func_type(cx_unify *u, const wasmicc_cx_type *pat, const wasmicc_cx_type *conc)
{
    wasmicc_arena *arena = u->p->arena;
    wasmicc_cx_targ_desc *pa, *ca;
    size_t i;
    if (conc->kind != WASMICC_CX_FUNC || pat->is_variadic != conc->is_variadic) return 0;
    if (pat->is_const != conc->is_const) return 0;
    if (!unify_type(u, pat->ret, conc->ret, CXMATCH_EXACT)) return 0;
    pa = (wasmicc_cx_targ_desc *)wasmicc_arena_calloc(arena, pat->param_count + 1u, sizeof(wasmicc_cx_targ_desc));
    ca = (wasmicc_cx_targ_desc *)wasmicc_arena_calloc(arena, conc->param_count + 1u, sizeof(wasmicc_cx_targ_desc));
    for (i = 0u; i < pat->param_count; ++i) {
        pa[i].type = wasmicc_cx_type_unqual(arena, pat->params[i]); /* f(const int) is f(int) */
        pa[i].tparam_idx = -1;
        if (i + 1u == pat->param_count) pa[i].is_pack_exp = mark_type_packs(pat->params[i], u, NULL);
    }
    for (i = 0u; i < conc->param_count; ++i) {
        ca[i].type = wasmicc_cx_type_unqual(arena, conc->params[i]);
        ca[i].tparam_idx = -1;
    }
    u->score += 4;
    return unify_targs(u, pa, pat->param_count, ca, conc->param_count);
}

/* Gives ty with exactly this const and volatile; those of an array are on its elements. */
static const wasmicc_cx_type *with_cv(cx_unify *u, const wasmicc_cx_type *ty, int is_const, int is_volatile)
{
    wasmicc_arena *arena = u->p->arena;
    if (ty->kind == WASMICC_CX_ARRAY) {
        wasmicc_cx_type *copy = (wasmicc_cx_type *)wasmicc_arena_alloc(arena, sizeof(wasmicc_cx_type));
        *copy = *ty;
        copy->elem = with_cv(u, ty->elem, is_const, is_volatile);
        return copy;
    }
    ty = wasmicc_cx_type_unqual(arena, ty);
    return is_const || is_volatile ? wasmicc_cx_type_qual(arena, ty, is_const, is_volatile) : ty;
}

static int unify_type(cx_unify *u, const wasmicc_cx_type *pat, const wasmicc_cx_type *conc, cx_match_mode mode)
{
    if (pat == NULL || conc == NULL) return 0;
    if (!cx_type_is_dependent(pat)) {
        if (mode == CXMATCH_CALL) return 1;
        u->score += 4;
        return cx_type_strict_equal(pat, conc);
    }
    if (pat->kind == WASMICC_CX_TPARAM && pat->tmpl_def == NULL) {
        const wasmicc_cx_type *cand = conc, *inner = conc;
        if (!is_deducible_idx(u, pat->tparam_idx)) return 1;
        while (inner->kind == WASMICC_CX_ARRAY) inner = inner->elem;
        if (inner->kind == WASMICC_CX_FUNC) { /* its const belongs to the function type */
            if (mode == CXMATCH_EXACT && (pat->is_const || pat->is_volatile)) return 0;
            return bind_deduced_type(u, pat->tparam_idx, conc);
        }
        if (mode == CXMATCH_EXACT &&
            ((pat->is_const && !inner->is_const) || (pat->is_volatile && !inner->is_volatile))) {
            return 0;
        }
        if ((pat->is_const && inner->is_const) || (pat->is_volatile && inner->is_volatile)) {
            cand = with_cv(u, conc, inner->is_const && !pat->is_const, inner->is_volatile && !pat->is_volatile);
        }
        u->score += pat->is_const + pat->is_volatile;
        return bind_deduced_type(u, pat->tparam_idx, cand);
    }
    if (mode == CXMATCH_EXACT &&
        (pat->is_const != conc->is_const || pat->is_volatile != conc->is_volatile)) {
        return 0;
    }
    if (pat->kind == WASMICC_CX_TPARAM) return unify_template_id(u, pat, conc, mode);
    if (pat->kind != conc->kind) return 0;
    switch (pat->kind) {
    case WASMICC_CX_LREF:
    case WASMICC_CX_RREF:
        u->score += 2;
        return unify_type(u, pat->pointee, conc->pointee, CXMATCH_EXACT);
    case WASMICC_CX_PTR:
        u->score += 2;
        return unify_type(u, pat->pointee, conc->pointee, mode);
    case WASMICC_CX_MEMPTR:
        u->score += 2;
        return unify_type(u, pat->owner_class, conc->owner_class, CXMATCH_EXACT) &&
               unify_type(u, pat->pointee, conc->pointee, CXMATCH_EXACT);
    case WASMICC_CX_ARRAY:
        if (is_deducible_idx(u, pat->array_len_tparam_idx)) {
            wasmicc_cx_targ_desc arg;
            const cx_tparam *tp = &u->tparams[pat->array_len_tparam_idx];
            if (conc->array_len == 0u) return 0;
            memset(&arg, 0, sizeof(arg));
            arg.kind = 1;
            arg.val = (int64_t)conc->array_len;
            arg.val_ty = tp->nontype_ty != NULL && !tp->is_auto
                ? tp->nontype_ty : wasmicc_cx_type_prim(WASMICC_CX_ULONG);
            arg.tparam_idx = -1;
            if (!bind_deduced(u, pat->array_len_tparam_idx, &arg)) return 0;
        } else if (pat->array_len_tparam_idx < 0 && pat->array_len != CX_DEPENDENT_LEN &&
                   pat->array_len != conc->array_len) {
            return 0;
        }
        u->score += 2;
        return unify_type(u, pat->elem, conc->elem, mode);
    case WASMICC_CX_FUNC:
        return unify_func_type(u, pat, conc);
    default:
        return 0;
    }
}

/* ---------- Placeholder scopes and specialisations ---------- */

/* Binds a parameter's name to a stand-in for its unknown argument. */
void cx_bind_placeholder(cx_parser *p, const cx_tparam *tp, size_t idx, wasmicc_span sp)
{
    wasmicc_cx_targ_desc arg;
    memset(&arg, 0, sizeof(arg));
    arg.tparam_idx = (int)idx;
    if (tp->kind == CXTP_TYPE) {
        wasmicc_cx_type *tt = wasmicc_cx_type_tparam(p->arena, (int)idx, tp->name);
        tt->is_pack = tp->is_pack;
        arg.type = tt;
    } else if (tp->kind == CXTP_NONTYPE) {
        arg.kind = 1;
        arg.val = 1;
        arg.dependent = 1;
    } else {
        cx_template_def *ptd = (cx_template_def *)wasmicc_arena_calloc(p->arena, 1u, sizeof(cx_template_def));
        ptd->kind = CXTMPL_CLASS;
        ptd->name = tp->name;
        ptd->spec_start = idx + 1u;
        ptd->has_body = -1;
        arg.kind = 2;
        arg.tmpl_def = ptd;
    }
    cx_bind_tparam(p, tp, &arg, sp);
}

cx_scope *cx_push_placeholder_scope(
    cx_parser *p, const cx_template_def *td, const cx_tparam *params, size_t pcnt,
    const wasmicc_cx_targ_desc *exp_args, size_t exp_cnt, wasmicc_span sp)
{
    cx_scope *saved_sc = p->scope;
    size_t i;
    if (td != NULL && td->def_scope != NULL) p->scope = td->def_scope;
    cx_push_scope(p);
    for (i = 0u; i < pcnt; ++i) {
        if (exp_args != NULL && params[i].is_pack && i < exp_cnt) exp_cnt = i + (exp_args[i].kind == 3); /* a pack takes the rest */
        if (exp_args != NULL && i < exp_cnt) {
            cx_bind_tparam(p, &params[i], &exp_args[i], sp);
        } else {
            cx_bind_placeholder(p, &params[i], i, sp);
        }
    }
    return saved_sc;
}

static void unify_init(
    cx_unify *u, cx_parser *p, const cx_tparam *params, size_t pcnt, const int *is_explicit)
{
    size_t k;
    memset(u, 0, sizeof(*u));
    u->p = p;
    u->tparams = params;
    u->tpcnt = pcnt;
    u->is_explicit = is_explicit;
    u->ded = (wasmicc_cx_targ_desc *)wasmicc_arena_calloc(p->arena, pcnt + 1u, sizeof(wasmicc_cx_targ_desc));
    u->has = (int *)wasmicc_arena_calloc(p->arena, pcnt + 1u, sizeof(int));
    for (k = 0u; k < pcnt; ++k) u->ded[k].tparam_idx = -1;
}

static void set_empty_pack(cx_unify *u, size_t k)
{
    memset(&u->ded[k], 0, sizeof(u->ded[k]));
    u->ded[k].kind = 3;
    u->ded[k].tparam_idx = -1;
    u->has[k] = 1;
}

int cx_match_spec_pattern(
    cx_parser *p, cx_template_def *primary, const cx_tmpl_spec *spec,
    const wasmicc_cx_targ_desc *concrete, size_t ccnt,
    wasmicc_cx_targ_desc **out_deduced, int *out_score, wasmicc_span sp)
{
    cx_soft_ctx soft;
    cx_unify u;
    wasmicc_cx_targ_desc *pats = NULL;
    size_t pat_cnt = 0u, i;
    int ok;

    unify_init(&u, p, spec->params, spec->param_count, NULL);
    cx_soft_enter(p, &soft, CXSOFT_PLACEHOLDER);
    p->count = p->total;
    (void)cx_push_placeholder_scope(p, primary, spec->params, spec->param_count, NULL, 0u, sp);
    p->pos = spec->pat_start;
    p->pending_gt = 0;
    ok = cx_parse_tmpl_arg_list(p, primary, &pats, &pat_cnt, sp) &&
         unify_targs(&u, pats, pat_cnt, concrete, ccnt);
    (void)cx_soft_leave(p, &soft);
    for (i = 0u; ok && i < spec->param_count; ++i) {
        if (!u.has[i] && spec->params[i].is_pack) set_empty_pack(&u, i);
        if (!u.has[i]) ok = 0;
    }
    /* Parts that could not be deduced, such as enable_if_t<...>, are checked by substitution. */
    if (ok && spec->param_count > 0u) {
        cx_soft_enter(p, &soft, CXSOFT_SUBST);
        p->count = p->total;
        (void)cx_push_tmpl_scope(p, primary, spec->params, spec->param_count, u.ded, spec->param_count, sp);
        p->pos = spec->pat_start;
        p->pending_gt = 0;
        pats = NULL;
        pat_cnt = 0u;
        ok = cx_parse_tmpl_arg_list(p, primary, &pats, &pat_cnt, sp) &&
             cx_targs_equal(pats, pat_cnt, concrete, ccnt);
        if (cx_soft_leave(p, &soft)) ok = 0;
    }
    *out_deduced = u.ded;
    *out_score = u.score;
    return ok;
}

/* ---------- Function templates ---------- */

/* Finds the type of a non-type parameter once earlier parameters are known; 0 when it has none. */
int cx_resolve_nontype_type(
    cx_parser *p, const cx_template_def *td, size_t idx, const wasmicc_cx_targ_desc *args,
    size_t acnt, const wasmicc_cx_type **out, wasmicc_span sp)
{
    cx_inst_ctx ctx;
    cx_decl_specs ds;
    cx_declarator decl;
    cx_inst_enter(p, &ctx, td->def_ns, td->enclosing_class, CXSOFT_SUBST);
    cx_begin_step(p, td, args, acnt < idx ? acnt : idx, sp);
    (void)cx_push_tmpl_scope(p, td, td->params, td->param_count, args, acnt < idx ? acnt : idx, sp);
    p->pos = td->params[idx].ty_start;
    p->pending_gt = 0;
    p->in_tmpl_args++;
    cx_parse_decl_specs(p, &ds);
    (void)cx_match_punct(p, WASMICC_CPPPUNCT_ELLIPSIS);
    *out = cx_parse_declarator(p, ds.type, 1, &decl);
    return !cx_inst_leave(p, &ctx);
}

/* Fills in defaults and checks every constraint; 0 when the template does not apply. */
static int finish_deduction(cx_unify *u, const cx_template_def *td, wasmicc_span sp)
{
    static const int kind_of[3] = { 0, 1, 2 };
    size_t k;
    for (k = 0u; k < td->param_count; ++k) {
        const cx_tparam *tp = &td->params[k];
        const wasmicc_cx_type *nty = NULL;
        if (tp->kind == CXTP_NONTYPE && tp->ty_dependent &&
            !cx_resolve_nontype_type(u->p, td, k, u->ded, k, &nty, sp)) {
            return 0;
        }
        if (!u->has[k] && tp->is_pack) set_empty_pack(u, k);
        if (!u->has[k]) {
            cx_soft_ctx soft;
            int ok;
            if (!tp->has_default) {
                if (u->why != NULL && tp->name != NULL) {
                    u->why->kind = CXFAIL_UNKNOWN;
                    u->why->name = tp->name;
                }
                return 0;
            }
            cx_soft_enter(u->p, &soft, CXSOFT_SUBST);
            ok = cx_parse_tmpl_default(u->p, td, k, u->ded, &u->ded[k], sp);
            if (cx_soft_leave(u->p, &soft) || !ok) return 0;
            u->has[k] = 1;
        }
        if (!tp->is_pack && u->ded[k].kind != kind_of[tp->kind]) return 0;
        if (tp->kind == CXTP_NONTYPE && !tp->is_pack) {
            if (tp->ty_dependent) u->ded[k].val_ty = nty;
            else if (!tp->is_auto) u->ded[k].val_ty = tp->nontype_ty;
        }
    }
    return 1;
}

static int bind_explicit_args(
    cx_unify *u, int *is_exp, const cx_template_def *td, const wasmicc_cx_targ_desc *exp_args, size_t exp_cnt)
{
    size_t k;
    for (k = 0u; k < exp_cnt && k < td->param_count; ++k) {
        u->ded[k] = exp_args[k];
        if (td->params[k].is_pack && exp_args[k].kind != 3) {
            size_t n = exp_cnt - k;
            wasmicc_cx_targ_desc *pk = (wasmicc_cx_targ_desc *)wasmicc_arena_alloc(
                u->p->arena, n * sizeof(wasmicc_cx_targ_desc));
            memcpy(pk, &exp_args[k], n * sizeof(wasmicc_cx_targ_desc));
            set_empty_pack(u, k);
            u->ded[k].pack_elems = pk;
            u->ded[k].pack_count = n;
        }
        u->has[k] = 1;
        is_exp[k] = 1;
        if (td->params[k].is_pack) return 1;
    }
    return k == exp_cnt;
}

static int unify_call_arg(cx_unify *u, const wasmicc_cx_type *pat, const wasmicc_cx_expr *arg)
{
    if (!cx_type_is_dependent(pat)) return 1;
    if (arg == NULL) return 0;
    if (arg->kind == WASMICC_CXEXPR_BRACED_INIT) {
        const wasmicc_cx_type *pt = wasmicc_cx_type_strip_ref(pat);
        const cx_template_def *ptd = pt->kind == WASMICC_CX_TPARAM ? (const cx_template_def *)pt->tmpl_def : NULL;
        size_t k;
        if (ptd == NULL || ptd->name == NULL || strcmp(ptd->name, "initializer_list") != 0 ||
            pt->tmpl_arg_count != 1u || pt->tmpl_args[0].kind != 0) {
            return 1;
        }
        for (k = 0u; k < arg->as.braced_init.elem_count; ++k) {
            if (!unify_call_arg(u, pt->tmpl_args[0].type, arg->as.braced_init.elems[k])) return 0;
        }
        return 1;
    }
    if (arg->kind == WASMICC_CXEXPR_OVERLOAD_SET) {
        if (arg->as.overload_set.count != 1u || arg->as.overload_set.tmpl_cands != NULL) return 1;
        if (arg->as.overload_set.is_addr_of_member || arg->type->kind == WASMICC_CX_PTR) {
            return unify_param(u, pat, arg->type, 0);
        }
        return unify_param(u, pat, arg->as.overload_set.syms[0]->type, 1);
    }
    return unify_param(u, pat, arg->type, cx_is_lvalue_expr(arg));
}

/* What deduction reads from the declaration of a function template. */
typedef struct cx_tmpl_sig {
    const wasmicc_cx_targ_desc *args; /* the explicit arguments */
    size_t arg_count;
    size_t epoch; /* the call that this holds for when the declaration did not fit, else 0 */
    cx_declarator decl;
    struct cx_tmpl_sig *next;
} cx_tmpl_sig;

/* Reads the declaration of td with these explicit arguments and unknown others, once for each list of them. */
static const cx_declarator *read_signature(
    cx_parser *p, cx_template_def *td, wasmicc_cx_targ_desc *ded, const wasmicc_cx_targ_desc *exp, size_t exp_cnt, wasmicc_span sp)
{
    cx_soft_ctx soft;
    cx_decl_specs ds;
    cx_tmpl_sig *sig;
    int is_plain = 1, failed;
    size_t k;
    td = cx_tmpl_canon(td);
    for (k = 0u; k < exp_cnt; ++k) is_plain &= !cx_targ_is_dependent(&exp[k]);
    for (sig = is_plain ? td->sigs : NULL; sig != NULL; sig = sig->next) {
        if (sig->epoch != 0u && (p->deduce_depth == 0u || sig->epoch != p->deduce_epoch)) continue;
        if (cx_targs_equal(sig->args, sig->arg_count, exp, exp_cnt)) return &sig->decl;
    }
    sig = (cx_tmpl_sig *)wasmicc_arena_calloc(p->arena, 1u, sizeof(cx_tmpl_sig));
    cx_soft_enter(p, &soft, CXSOFT_PLACEHOLDER);
    (void)cx_push_placeholder_scope(p, td, td->params, td->param_count, ded, exp_cnt, sp);
    cx_parse_tmpl_signature(p, td, &ds, &sig->decl, NULL, NULL);
    failed = cx_soft_leave(p, &soft) || sig->decl.type == NULL || sig->decl.type->kind != WASMICC_CX_FUNC;
    if (is_plain && (!failed || p->deduce_depth > 0u)) {
        wasmicc_cx_targ_desc *kept = (wasmicc_cx_targ_desc *)wasmicc_arena_alloc(p->arena, (exp_cnt + 1u) * sizeof(*kept));
        if (exp_cnt > 0u) memcpy(kept, exp, exp_cnt * sizeof(*kept));
        sig->args = kept;
        sig->arg_count = exp_cnt;
        sig->epoch = failed ? p->deduce_epoch : 0u;
        sig->next = td->sigs;
        td->sigs = sig;
    }
    return &sig->decl;
}

int cx_deduce_func_template(
    cx_parser *p, cx_template_def *td,
    const wasmicc_cx_targ_desc *exp_args, size_t exp_cnt,
    wasmicc_cx_expr *const *raw_args, size_t raw_acnt,
    wasmicc_cx_targ_desc **out_args, size_t *out_cnt, cx_deduce_fail *why, wasmicc_span sp)
{
    cx_unify u;
    const cx_declarator *decl;
    int *is_exp;
    size_t k, fixed, req = 0u;
    int has_pack, ok = 1;

    if (td == NULL || td->kind != CXTMPL_FUNC) return 0;
    is_exp = (int *)wasmicc_arena_calloc(p->arena, td->param_count + 1u, sizeof(int));
    unify_init(&u, p, td->params, td->param_count, is_exp);
    u.why = why;
    if (!bind_explicit_args(&u, is_exp, td, exp_args, exp_cnt)) {
        if (why != NULL) {
            why->kind = CXFAIL_TARGS;
            why->high = td->param_count;
        }
        return 0;
    }

    decl = read_signature(p, td, u.ded, exp_args, exp_cnt, sp);
    if (decl->type == NULL || decl->type->kind != WASMICC_CX_FUNC) return 0;

    has_pack = decl->pack_param_idx >= 0 && (size_t)decl->pack_param_idx < decl->type->param_count;
    fixed = has_pack ? (size_t)decl->pack_param_idx : decl->type->param_count;
    for (k = 0u; k < fixed; ++k) {
        if (decl->default_args == NULL || decl->default_args[k] == NULL) req = k + 1u;
    }
    if (raw_acnt < req || (!has_pack && !decl->type->is_variadic && raw_acnt > fixed)) {
        if (why != NULL) {
            why->kind = CXFAIL_COUNT;
            why->low = req;
            why->high = fixed;
            why->is_open = has_pack || decl->type->is_variadic;
        }
        return 0;
    }

    for (k = 0u; ok && k < raw_acnt && k < fixed; ++k) {
        ok = unify_call_arg(&u, decl->type->params[k], raw_args[k]);
        if (!ok && why != NULL && why->kind != CXFAIL_CLASH) {
            why->kind = CXFAIL_ARG;
            why->at = k;
            why->first = decl->type->params[k];
        }
    }
    if (ok && has_pack) {
        size_t n = raw_acnt > fixed ? raw_acnt - fixed : 0u;
        wasmicc_cx_targ_desc pat;
        wasmicc_cx_targ_desc *conc = (wasmicc_cx_targ_desc *)wasmicc_arena_calloc(
            p->arena, n + 1u, sizeof(wasmicc_cx_targ_desc));
        int *lvals = (int *)wasmicc_arena_calloc(p->arena, n + 1u, sizeof(int));
        memset(&pat, 0, sizeof(pat));
        pat.type = decl->type->params[fixed];
        pat.tparam_idx = -1;
        for (k = 0u; k < n; ++k) {
            const wasmicc_cx_expr *a = raw_args[fixed + k];
            conc[k].tparam_idx = -1;
            conc[k].type = a->type;
            lvals[k] = cx_is_lvalue_expr(a);
            if (a->kind == WASMICC_CXEXPR_OVERLOAD_SET && !a->as.overload_set.is_addr_of_member) {
                if (a->as.overload_set.count != 1u) return 0;
                if (a->type->kind == WASMICC_CX_PTR) continue; /* written as &f */
                conc[k].type = a->as.overload_set.syms[0]->type;
            }
        }
        ok = unify_pack(&u, &pat, conc, lvals, n);
    }
    if (!ok || !finish_deduction(&u, td, sp)) return 0;
    *out_args = u.ded;
    *out_cnt = td->param_count;
    return 1;
}

/* Finds the template arguments that give a function template the type fty, up to a result type that its body
   decides; NULL asks for exp_args alone. */
int cx_deduce_from_func_type(
    cx_parser *p, cx_template_def *td, const wasmicc_cx_targ_desc *exp_args, size_t exp_cnt,
    const wasmicc_cx_type *fty, wasmicc_cx_targ_desc **out_args, size_t *out_cnt, wasmicc_span sp)
{
    cx_soft_ctx soft;
    cx_unify u;
    cx_decl_specs ds;
    cx_declarator decl;
    int *is_exp;
    if (td == NULL || td->kind != CXTMPL_FUNC || (fty != NULL && fty->kind != WASMICC_CX_FUNC)) return 0;
    is_exp = (int *)wasmicc_arena_calloc(p->arena, td->param_count + 1u, sizeof(int));
    unify_init(&u, p, td->params, td->param_count, is_exp);
    if (!bind_explicit_args(&u, is_exp, td, exp_args, exp_cnt)) return 0;
    cx_soft_enter(p, &soft, CXSOFT_PLACEHOLDER);
    (void)cx_push_placeholder_scope(p, td, td->params, td->param_count, u.ded, exp_cnt, sp);
    cx_parse_tmpl_signature(p, td, &ds, &decl, NULL, NULL);
    (void)cx_soft_leave(p, &soft);
    if (decl.type == NULL || decl.type->kind != WASMICC_CX_FUNC) return 0;
    if (fty != NULL && ds.is_auto && !decl.has_trailing_ret) {
        fty = wasmicc_cx_type_func(p->arena, decl.type->ret, fty->params, fty->param_count, fty->is_variadic);
    }
    if ((fty != NULL && !unify_func_type(&u, decl.type, fty)) || !finish_deduction(&u, td, sp)) return 0;
    *out_args = u.ded;
    *out_cnt = td->param_count;
    return 1;
}

/* ---------- Partial ordering ---------- */

static void parse_placeholder_sig(cx_parser *p, const cx_template_def *td, cx_declarator *decl)
{
    cx_soft_ctx soft;
    cx_decl_specs ds;
    wasmicc_span sp = td->span;
    cx_soft_enter(p, &soft, CXSOFT_PLACEHOLDER);
    (void)cx_push_placeholder_scope(p, td, td->params, td->param_count, NULL, 0u, sp);
    cx_parse_tmpl_signature(p, td, &ds, decl, NULL, NULL);
    (void)cx_soft_leave(p, &soft);
}

static const wasmicc_cx_type *sig_param(const cx_declarator *d, size_t k, int *out_pack)
{
    *out_pack = d->pack_param_idx >= 0 && k >= (size_t)d->pack_param_idx;
    if (*out_pack) k = (size_t)d->pack_param_idx;
    return k < d->type->param_count ? d->type->params[k] : NULL;
}

static const wasmicc_cx_type *order_strip(cx_parser *p, const wasmicc_cx_type *t)
{
    t = wasmicc_cx_type_strip_ref(t);
    return t->is_const || t->is_volatile ? wasmicc_cx_type_unqual(p->arena, t) : t;
}

/* Says whether every parameter of b can be deduced from the parameters of a. */
static int at_least_as_special(
    cx_parser *p, const cx_declarator *a, const cx_template_def *btd, const cx_declarator *b, size_t nargs)
{
    cx_unify u;
    size_t k, t;
    unify_init(&u, p, btd->params, btd->param_count, NULL);
    for (k = 0u; k < nargs; ++k) {
        int apk = 0, bpk = 0;
        const wasmicc_cx_type *at = sig_param(a, k, &apk);
        const wasmicc_cx_type *bt = sig_param(b, k, &bpk);
        if (at == NULL || bt == NULL) continue;
        if (apk && !bpk) return 0;
        if (bpk) {
            for (t = 0u; t < btd->param_count; ++t) {
                if (btd->params[t].is_pack) u.has[t] = 0;
            }
        }
        if (!unify_type(&u, order_strip(p, bt), order_strip(p, at), CXMATCH_EXACT)) return 0;
    }
    return 1;
}

/* Says whether a and b, which gave the same function, are different templates: one has a T where the other has a type. */
int cx_tmpl_differ(cx_parser *p, const cx_template_def *a, const cx_template_def *b)
{
    cx_declarator da, db;
    size_t k;
    parse_placeholder_sig(p, a, &da);
    parse_placeholder_sig(p, b, &db);
    if (da.type == NULL || db.type == NULL || da.type->kind != WASMICC_CX_FUNC || db.type->kind != WASMICC_CX_FUNC ||
        da.pack_param_idx >= 0 || db.pack_param_idx >= 0) {
        return 0;
    }
    for (k = 0u; k < da.type->param_count && k < db.type->param_count; ++k) {
        const wasmicc_cx_type *at = order_strip(p, da.type->params[k]), *bt = order_strip(p, db.type->params[k]);
        if (at->kind == WASMICC_CX_TPARAM && at->tmpl_def == NULL && !cx_type_is_dependent(bt)) return 1;
        if (bt->kind == WASMICC_CX_TPARAM && bt->tmpl_def == NULL && !cx_type_is_dependent(at)) return 1;
    }
    return 0;
}

/* Returns 1 when a is more specialised than b, -1 when b is, 0 when neither is. */
int cx_tmpl_compare(cx_parser *p, const cx_template_def *a, const cx_template_def *b, size_t nargs)
{
    cx_declarator da, db;
    int ab, ba, a_better = 0, b_better = 0;
    size_t k;
    parse_placeholder_sig(p, a, &da);
    parse_placeholder_sig(p, b, &db);
    if (da.type == NULL || db.type == NULL || da.type->kind != WASMICC_CX_FUNC ||
        db.type->kind != WASMICC_CX_FUNC) {
        return 0;
    }
    ab = at_least_as_special(p, &da, b, &db, nargs);
    ba = at_least_as_special(p, &db, a, &da, nargs);
    if (ab != ba) return ab ? 1 : -1;
    if (!ab) return 0;
    for (k = 0u; k < nargs; ++k) {
        int apk = 0, bpk = 0;
        const wasmicc_cx_type *at = sig_param(&da, k, &apk);
        const wasmicc_cx_type *bt = sig_param(&db, k, &bpk);
        const wasmicc_cx_type *as, *bs;
        if (at == NULL || bt == NULL || !wasmicc_cx_type_is_ref(at) || !wasmicc_cx_type_is_ref(bt)) continue;
        as = at->pointee;
        bs = bt->pointee;
        if (at->kind != bt->kind) {
            if (at->kind == WASMICC_CX_LREF) a_better = 1;
            else b_better = 1;
        } else if (as->is_const + as->is_volatile > bs->is_const + bs->is_volatile) {
            a_better = 1;
        } else if (as->is_const + as->is_volatile < bs->is_const + bs->is_volatile) {
            b_better = 1;
        }
    }
    if (a_better != b_better) return a_better ? 1 : -1;
    if (!a_better && (da.pack_param_idx >= 0) != (db.pack_param_idx >= 0)) {
        return da.pack_param_idx >= 0 ? -1 : 1;
    }
    return 0;
}

/* ---------- Class template argument deduction ---------- */

/* The element type if ty is a pattern such as std::initializer_list<T>, else NULL. */
static const wasmicc_cx_type *list_pattern(const wasmicc_cx_type *ty)
{
    const cx_template_def *td;
    ty = wasmicc_cx_type_strip_ref(ty);
    td = ty->kind == WASMICC_CX_TPARAM ? (const cx_template_def *)ty->tmpl_def : NULL;
    if (td == NULL || td->name == NULL || strcmp(td->name, "initializer_list") != 0 ||
        ty->tmpl_arg_count != 1u || ty->tmpl_args[0].kind != 0) {
        return NULL;
    }
    return ty->tmpl_args[0].type;
}

/* Deduces from one constructor; as_list asks for one that takes all the values as an initializer list. */
static int ctad_try_ctor(
    cx_unify *u, const cx_declarator *cd, wasmicc_cx_expr *const *cargs, size_t cacnt, int as_list)
{
    size_t k, req = 0u;
    if (cd->type == NULL || cd->type->kind != WASMICC_CX_FUNC) return 0;
    for (k = 0u; k < cd->type->param_count; ++k) {
        if (cd->default_args == NULL || cd->default_args[k] == NULL) req = k + 1u;
    }
    if (as_list) {
        const wasmicc_cx_type *elem = req <= 1u && cd->type->param_count > 0u ? list_pattern(cd->type->params[0]) : NULL;
        if (elem == NULL || cacnt == 0u) return 0;
        for (k = 0u; k < cacnt; ++k) {
            if (!unify_call_arg(u, elem, cargs[k])) return 0;
        }
        return 1;
    }
    if (cacnt < req || cacnt > cd->type->param_count) return 0;
    for (k = 0u; k < cacnt; ++k) {
        if (!unify_call_arg(u, cd->type->params[k], cargs[k])) return 0;
    }
    return 1;
}

static wasmicc_cx_type *ctad_from_ctors(
    cx_parser *p, cx_template_def *td, wasmicc_cx_expr **cargs, size_t cacnt, int as_list, wasmicc_span sp)
{
    size_t scan;
    int bd = 0;
    for (scan = td->spec_start; scan < td->spec_end && scan < p->count; ++scan) {
        cx_soft_ctx soft;
        cx_declarator ctor_decl;
        cx_unify u;
        if (is_punct_tok(p, scan, WASMICC_CPPPUNCT_LBRACE)) bd++;
        else if (is_punct_tok(p, scan, WASMICC_CPPPUNCT_RBRACE) && bd > 0) bd--;
        if (bd != 1 || p->toks[scan].kind != WASMICC_TOK_IDENT || td->name == NULL ||
            strcmp(p->toks[scan].text, td->name) != 0 || !is_punct_tok(p, scan + 1u, WASMICC_CPPPUNCT_LPAREN)) {
            continue;
        }
        cx_soft_enter(p, &soft, CXSOFT_PLACEHOLDER);
        p->count = p->total;
        (void)cx_push_placeholder_scope(p, td, td->params, td->param_count, NULL, 0u, sp);
        p->pos = scan;
        p->pending_gt = 0;
        cx_parse_declarator(p, wasmicc_cx_type_prim(WASMICC_CX_VOID), 0, &ctor_decl);
        (void)cx_soft_leave(p, &soft);
        unify_init(&u, p, td->params, td->param_count, NULL);
        if (ctad_try_ctor(&u, &ctor_decl, cargs, cacnt, as_list) && finish_deduction(&u, td, sp)) {
            return cx_instantiate_class_template(p, td, u.ded, td->param_count, sp);
        }
    }
    return NULL;
}

/* Uses the deduction guides that take all the values as one initializer list. */
static const wasmicc_cx_type *ctad_from_list_guides(
    cx_parser *p, const cx_template_def *td, wasmicc_cx_expr **cargs, size_t cacnt, wasmicc_span sp)
{
    wasmicc_cx_expr *list;
    if (td->guides == NULL || cacnt == 0u) return NULL;
    list = cx_alloc_expr(p, WASMICC_CXEXPR_BRACED_INIT, sp);
    list->as.braced_init.elems = cargs;
    list->as.braced_init.elem_count = cacnt;
    return cx_pick_guide(p, td->guides, &list, 1u, sp);
}

/* Works out the arguments of class template td from its initialiser; listed says that it is in braces. */
const wasmicc_cx_type *cx_deduce_ctad_class(
    cx_parser *p, cx_template_def *td, wasmicc_cx_expr **cargs, size_t cacnt, int listed, wasmicc_span sp)
{
    const wasmicc_cx_type *ty;
    td = cx_tmpl_canon(td);
    if (td == NULL) return NULL;
    ty = cacnt == 1u ? cargs[0]->type : NULL;
    if (cx_type_is_record(ty)) cx_complete_class(p, ty, sp);
    for (; cx_type_is_record(ty); ty = ty->cls != NULL ? ty->cls->base_class : NULL) { /* a copy */
        if (ty->tmpl_def != NULL && cx_tmpl_canon((cx_template_def *)ty->tmpl_def) == td) {
            return wasmicc_cx_type_unqual(p->arena, ty);
        }
    }
    ty = listed ? ctad_from_list_guides(p, td, cargs, cacnt, sp) : NULL;
    if (ty == NULL && listed) ty = ctad_from_ctors(p, td, cargs, cacnt, 1, sp);
    if (ty == NULL && td->guides != NULL) ty = cx_pick_guide(p, td->guides, cargs, cacnt, sp);
    return ty != NULL ? ty : ctad_from_ctors(p, td, cargs, cacnt, 0, sp);
}
