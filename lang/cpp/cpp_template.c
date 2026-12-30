/* Template declarations, argument deduction, specialisation and instantiation. */
#include "cpp_internal.h"
#include "cpp_mangle.h"

#include <string.h>

/* Gives the position after the template arguments at start_lt; half says that ">>" also closes an outer list. */
int cx_skip_tmpl_angles(const cx_parser *p, size_t start_lt, size_t *out_after, int *half)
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
                        *half = adepth < 0;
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

int cx_skip_tmpl_angle_pos(const cx_parser *p, size_t start_lt, size_t *out_after)
{
    int half = 0;
    return cx_skip_tmpl_angles(p, start_lt, out_after, &half);
}

static const char *cx_type_to_short_str(wasmicc_arena *arena, const wasmicc_cx_type *ty)
{
    if (ty == NULL) return "int";
    if (ty->tag != NULL) return ty->tag;
    switch (ty->kind) {
    case WASMICC_CX_VOID:   return "void";
    case WASMICC_CX_BOOL:   return "bool";
    case WASMICC_CX_CHAR:   return "char";
    case WASMICC_CX_SCHAR:  return "signed char";
    case WASMICC_CX_UCHAR:  return "unsigned char";
    case WASMICC_CX_WCHAR:  return "wchar_t";
    case WASMICC_CX_CHAR16: return "char16_t";
    case WASMICC_CX_CHAR32: return "char32_t";
    case WASMICC_CX_SHORT:  return "short";
    case WASMICC_CX_USHORT: return "unsigned short";
    case WASMICC_CX_LLONG:  return "long long";
    case WASMICC_CX_ULLONG: return "unsigned long long";
    case WASMICC_CX_INT:    return "int";
    case WASMICC_CX_UINT:   return "unsigned";
    case WASMICC_CX_LONG:   return "long";
    case WASMICC_CX_ULONG:  return "unsigned long";
    case WASMICC_CX_FLOAT:  return "float";
    case WASMICC_CX_DOUBLE: return "double";
    case WASMICC_CX_LDOUBLE: return "long double";
    case WASMICC_CX_NULLPTR: return "nullptr_t";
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

/* ---------- Instantiation state ---------- */

/* Starts parsing tokens that belong to another declaration. */
void cx_inst_enter(
    cx_parser *p, cx_inst_ctx *ctx, cx_namespace *ns, const wasmicc_cx_type *cls, cx_soft_mode mode)
{
    cx_soft_enter(p, &ctx->soft, mode);
    p->count = p->total;
    ctx->cur_ns = p->cur_ns;
    ctx->in_extern_c = p->in_extern_c;
    ctx->cur_ret_type = p->cur_ret_type;
    ctx->cur_class = p->cur_class;
    ctx->cur_this_sym = p->cur_this_sym;
    ctx->cur_func_name = p->cur_func_name;
    ctx->in_tmpl_args = p->in_tmpl_args;
    ctx->in_unevaluated = p->in_unevaluated;
    ctx->deduce_ret_auto = p->deduce_ret_auto;
    ctx->deduce_ret_shape = p->deduce_ret_shape;
    ctx->deduced_ret_type = p->deduced_ret_type;
    ctx->inst_depth = p->inst_depth;
    ctx->inst = p->inst;
    ctx->pack_elem_cursor = p->pack_elem_cursor;
    ctx->in_outside = p->in_outside;
    ctx->holds_access = p->holds_access;
    ctx->in_static_list = p->in_static_list;
    ctx->sig_td = p->sig_td;
    p->sig_td = NULL;
    ctx->static_arrays = p->static_arrays;
    p->in_static_list = 0;
    p->static_arrays = NULL;
    p->holds_access = 0;
    p->in_outside = CXOUT_NONE;
    if (ns != NULL) p->cur_ns = ns;
    p->in_extern_c = 0;
    p->cur_ret_type = NULL;
    p->cur_class = cls;
    p->cur_this_sym = NULL;
    p->cur_func_name = NULL;
    p->in_tmpl_args = 0;
    p->in_unevaluated = 0;
    p->deduce_ret_auto = 0;
    p->deduced_ret_type = NULL;
    p->pack_elem_cursor = -1;
    p->pending_gt = 0;
}

/* Puts everything back; returns 1 when a soft error was recorded. */
int cx_inst_leave(cx_parser *p, const cx_inst_ctx *ctx)
{
    p->in_static_list = ctx->in_static_list;
    p->sig_td = ctx->sig_td;
    p->static_arrays = ctx->static_arrays;
    p->cur_ns = ctx->cur_ns;
    p->in_extern_c = ctx->in_extern_c;
    p->cur_ret_type = ctx->cur_ret_type;
    p->cur_class = ctx->cur_class;
    p->cur_this_sym = ctx->cur_this_sym;
    p->cur_func_name = ctx->cur_func_name;
    p->in_tmpl_args = ctx->in_tmpl_args;
    p->in_unevaluated = ctx->in_unevaluated;
    p->deduce_ret_auto = ctx->deduce_ret_auto;
    p->deduce_ret_shape = ctx->deduce_ret_shape;
    p->deduced_ret_type = ctx->deduced_ret_type;
    p->inst_depth = ctx->inst_depth;
    p->inst = ctx->inst;
    p->pack_elem_cursor = ctx->pack_elem_cursor;
    p->in_outside = ctx->in_outside;
    p->holds_access = ctx->holds_access;
    return cx_soft_leave(p, &ctx->soft);
}

/* Records what is being instantiated for error messages; 0 when nested too deeply. */
static int push_inst_frame(cx_parser *p, const cx_inst_frame *frame)
{
    cx_inst_frame *f;
    if (p->inst_depth >= CX_INST_DEPTH_MAX || cx_is_nested_too_deep(p)) {
        cx_error_too_deep(p, frame->span, CX_INST_DEPTH_MAX);
        return 0;
    }
    f = (cx_inst_frame *)wasmicc_arena_alloc(p->arena, sizeof(cx_inst_frame));
    *f = *frame;
    p->inst = f;
    p->inst_depth++;
    return 1;
}

/* Records the use of td at sp while its declaration is read, which adds no depth; cx_inst_leave ends it. */
void cx_begin_step(cx_parser *p, const cx_template_def *td, const wasmicc_cx_targ_desc *args, size_t acnt, wasmicc_span sp)
{
    cx_inst_frame *f = (cx_inst_frame *)wasmicc_arena_calloc(p->arena, 1u, sizeof(cx_inst_frame));
    f->rec = td->enclosing_class;
    f->name = td->name;
    f->td = td;
    f->args = args;
    f->arg_count = acnt;
    f->span = sp;
    f->outer = p->inst;
    p->inst = f;
}

/* Records a class whose body, or part of it, is read because of its use at sp. */
static int push_class_frame(cx_parser *p, const wasmicc_cx_type *rec, wasmicc_span sp)
{
    cx_inst_frame f;
    memset(&f, 0, sizeof(f));
    f.rec = rec;
    f.span = sp;
    f.outer = p->inst;
    return push_inst_frame(p, &f);
}

/* ---------- Template parameters and arguments ---------- */

/* Reports a parameter that begins with an unknown name; "T" alone then counts as a type. */
static int report_untyped_tparam(cx_parser *p, cx_tparam *tp)
{
    const wasmicc_tok *t = cx_peek(p), *next = cx_peek_n(p, 1u);
    size_t end;
    if (t->kind != WASMICC_TOK_IDENT || p->soft_mode != CXSOFT_NONE || cx_lookup_sym(p, t->text) != NULL ||
        cx_lookup_template(p, t->text) != NULL || cx_lookup_tag(p, t->text) != NULL || cx_lookup_ns_unqual(p, t->text) != NULL ||
        cx_operator_name_at(p, p->pos, &end)) {
        return 0;
    }
    if (next->kind == WASMICC_TOK_IDENT) {
        cx_error_undeclared(p, t->text, t->span);
        tp->kind = CXTP_NONTYPE;
        tp->nontype_ty = wasmicc_cx_type_prim(WASMICC_CX_INT);
        cx_advance(p);
    } else {
        cx_error_with(p, t->span, "the template parameter '%1' needs a kind", "write 'typename %1'", t->text, NULL, NULL);
        tp->kind = CXTP_TYPE;
    }
    tp->name = cx_advance(p)->text;
    return 1;
}

static void parse_nontype_tparam(cx_parser *p, cx_tparam *tp)
{
    cx_soft_ctx soft;
    cx_decl_specs ds;
    cx_declarator decl;
    int saved_ita = p->in_tmpl_args;
    int half = 0;
    size_t end = cx_skip_tmpl_arg(p, p->pos, &half);
    size_t after;
    int after_gt;
    tp->kind = CXTP_NONTYPE;
    tp->ty_start = p->pos;
    tp->ty_dependent = cx_range_is_dependent(p, p->pos, end);
    cx_soft_enter(p, &soft, tp->ty_dependent ? CXSOFT_PLACEHOLDER : p->soft_mode);
    p->count = p->total;
    p->in_tmpl_args++;
    cx_parse_decl_specs(p, &ds);
    if (cx_match_punct(p, WASMICC_CPPPUNCT_ELLIPSIS)) tp->is_pack = 1;
    cx_parse_declarator(p, ds.type, 1, &decl);
    p->in_tmpl_args = saved_ita;
    after = p->pos;
    after_gt = p->pending_gt;
    (void)cx_soft_leave(p, &soft);
    p->pos = after;
    p->pending_gt = after_gt;
    tp->is_auto = ds.is_auto;
    tp->nontype_ty = decl.type;
    tp->name = decl.name;
}

static void parse_tmpl_tparam(cx_parser *p, cx_tparam *tp)
{
    size_t sub_cnt = 1u;
    int ad = 1;
    tp->kind = CXTP_TMPL;
    cx_expect_punct(p, WASMICC_CPPPUNCT_LT, "expected '<'", "insert '<'");
    while (!cx_at_eof(p) && ad > 0) {
        if (cx_at_punct(p, WASMICC_CPPPUNCT_LT)) ad++;
        else if (cx_at_punct(p, WASMICC_CPPPUNCT_GT)) ad--;
        else if (cx_at_punct(p, WASMICC_CPPPUNCT_RSHIFT)) ad -= 2;
        else if (ad == 1 && cx_at_punct(p, WASMICC_CPPPUNCT_COMMA)) sub_cnt++;
        cx_advance(p);
    }
    tp->tmpl_param_count = sub_cnt;
    if (!cx_match_kw(p, WASMICC_CPPKW_CLASS)) cx_match_kw(p, WASMICC_CPPKW_TYPENAME);
    if (cx_match_punct(p, WASMICC_CPPPUNCT_ELLIPSIS)) tp->is_pack = 1;
    if (cx_peek(p)->kind == WASMICC_TOK_IDENT) tp->name = cx_advance(p)->text;
}

/* Says whether "typename" or "class" here starts a type parameter, not a type such as typename T::x. */
static int at_type_tparam(const cx_parser *p)
{
    const wasmicc_tok *n1 = cx_peek_n(p, 1u);
    const wasmicc_tok *n2 = cx_peek_n(p, 2u);
    if (!cx_at_kw(p, WASMICC_CPPKW_TYPENAME) && !cx_at_kw(p, WASMICC_CPPKW_CLASS)) return 0;
    if (n1->kind != WASMICC_TOK_IDENT) {
        return !(n1->kind == WASMICC_TOK_PUNCT && n1->subkind == WASMICC_CPPPUNCT_COLONCOLON);
    }
    return n2->kind != WASMICC_TOK_PUNCT ||
           (n2->subkind != WASMICC_CPPPUNCT_COLONCOLON && n2->subkind != WASMICC_CPPPUNCT_LT);
}

static void parse_tmpl_param_list(cx_parser *p, cx_tparam **out_params, size_t *out_cnt)
{
    cx_tparam *arr = NULL;
    size_t cnt = 0u, cap = 0u;
    *out_params = NULL;
    *out_cnt = 0u;
    cx_expect_punct(p, WASMICC_CPPPUNCT_LT, "expected '<' before the template parameters", "insert '<'");
    if (cx_match_tmpl_gt(p)) return;
    cx_push_scope(p);
    while (!cx_at_eof(p) && !cx_at_tmpl_gt(p)) {
        cx_tparam tp;
        const size_t start = p->pos;
        wasmicc_span psp = cx_peek(p)->span;
        memset(&tp, 0, sizeof(tp));
        if (cx_match_kw(p, WASMICC_CPPKW_TEMPLATE)) {
            parse_tmpl_tparam(p, &tp);
        } else if (at_type_tparam(p)) {
            cx_advance(p);
            tp.kind = CXTP_TYPE;
            if (cx_match_punct(p, WASMICC_CPPPUNCT_ELLIPSIS)) tp.is_pack = 1;
            if (cx_peek(p)->kind == WASMICC_TOK_IDENT) tp.name = cx_advance(p)->text;
        } else if (!report_untyped_tparam(p, &tp)) {
            parse_nontype_tparam(p, &tp);
        }
        tp.span = tp.name != NULL && p->toks[p->pos - 1u].kind == WASMICC_TOK_IDENT ? p->toks[p->pos - 1u].span : psp;
        cx_bind_placeholder(p, &tp, cnt, psp);
        if (cx_match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
            int half = 0;
            tp.has_default = 1;
            tp.def_start = p->pos;
            tp.def_end = cx_skip_tmpl_arg(p, p->pos, &half);
            p->pos = tp.def_end;
            if (half) {
                p->pending_gt = 1;
                p->pending_gt_span = p->toks[tp.def_end - 1u].span;
            }
        }
        if (cnt == cap) {
            size_t nc = cap == 0u ? 4u : cap * 2u;
            cx_tparam *na = (cx_tparam *)wasmicc_arena_alloc(p->arena, nc * sizeof(cx_tparam));
            if (cnt > 0u) memcpy(na, arr, cnt * sizeof(cx_tparam));
            arr = na; cap = nc;
        }
        arr[cnt++] = tp;
        if (cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) continue;
        if (cx_at_tmpl_gt(p) || p->soft_mode != CXSOFT_NONE || cx_later_tmpl_gt(p) == 0u) break;
        cx_expect_punct(p, WASMICC_CPPPUNCT_COMMA, "expected ',' between the template parameters", "insert ','");
        if (p->pos == start) break;
        p->panic = 0;
    }
    cx_pop_scope(p);
    cx_expect_tmpl_gt(p, "expected '>' after the template parameters", "insert '>'");
    cx_check_tparam_list(p, arr, cnt);
    *out_params = arr;
    *out_cnt = cnt;
}

void cx_bind_tparam(
    cx_parser *p, const cx_tparam *tp, const wasmicc_cx_targ_desc *arg, wasmicc_span sp)
{
    if (tp->name == NULL) return;
    if (arg->kind == 0) {
        cx_insert_sym(p, tp->name, arg->type != NULL ? arg->type : wasmicc_cx_type_prim(WASMICC_CX_INT),
                   WASMICC_CXSYM_TYPEDEF, sp);
    } else if (arg->kind == 1) {
        const wasmicc_cx_type *vt = arg->val_ty != NULL ? arg->val_ty
            : (tp->nontype_ty != NULL ? tp->nontype_ty : wasmicc_cx_type_prim(WASMICC_CX_INT));
        wasmicc_cx_sym *sym = cx_insert_sym(p, tp->name, vt, WASMICC_CXSYM_ENUM_CONST, sp);
        if (sym != NULL) {
            sym->has_const_int = 1;
            sym->const_int_val = arg->val;
            sym->enum_val = arg->val;
            sym->is_constexpr = 1;
            if (arg->tparam_idx >= 0 || arg->dependent) {
                sym->is_tparam_nontype = 1;
                sym->tparam_idx = arg->tparam_idx;
            }
        }
    } else if (arg->kind == 2 && arg->tmpl_def != NULL) {
        cx_template_def *src = (cx_template_def *)arg->tmpl_def;
        cx_template_def *alias = (cx_template_def *)wasmicc_arena_alloc(p->arena, sizeof(cx_template_def));
        if (alias != NULL) {
            *alias = *src;
            alias->canon = cx_tmpl_canon(src);
            alias->name = tp->name;
            cx_insert_template(p, alias);
        }
    } else if (arg->kind == 3) {
        cx_scope_bind_tpack(p, p->scope, tp->name, arg->pack_elems, arg->pack_count);
    }
}

static void flatten_mangle_targs(
    wasmicc_arena *arena, const wasmicc_cx_targ_desc *args, size_t acnt,
    wasmicc_cx_mangle_targ **out_margs, size_t *out_cnt)
{
    size_t i, k, flat = 0u, pos = 0u;
    wasmicc_cx_mangle_targ *margs;
    for (i = 0u; i < acnt; ++i) {
        flat += (args[i].kind == 3) ? args[i].pack_count + 2u : 1u;
    }
    margs = flat > 0u ? (wasmicc_cx_mangle_targ *)wasmicc_arena_calloc(
        arena, flat, sizeof(wasmicc_cx_mangle_targ)) : NULL;
    for (i = 0u; i < acnt; ++i) {
        size_t n = args[i].kind == 3 ? args[i].pack_count : 1u;
        if (args[i].kind == 3) margs[pos++].kind = 3;
        for (k = 0u; k < n; ++k) {
            const wasmicc_cx_targ_desc *el = args[i].kind == 3 ? &args[i].pack_elems[k] : &args[i];
            margs[pos].kind = el->kind;
            margs[pos].type = el->type;
            margs[pos].val = el->val;
            margs[pos].val_ty = el->val_ty;
            margs[pos].tmpl_name = el->tmpl_name;
            pos++;
        }
        if (args[i].kind == 3) margs[pos++].kind = 4;
    }
    *out_margs = margs;
    *out_cnt = flat;
}

cx_scope *cx_push_tmpl_scope(
    cx_parser *p, const cx_template_def *td, const cx_tparam *params, size_t pcnt,
    const wasmicc_cx_targ_desc *args, size_t acnt, wasmicc_span sp)
{
    cx_scope *saved_scope = p->scope;
    size_t i;
    if (td != NULL && td->def_scope != NULL) {
        p->scope = td->def_scope;
    }
    cx_push_scope(p);
    p->scope->is_tparams = 1;
    for (i = 0u; i < pcnt && i < acnt; ++i) {
        cx_bind_tparam(p, &params[i], &args[i], sp);
    }
    return saved_scope;
}

/* The class or alias template that the tokens from start to end name exactly, or NULL. */
static cx_template_def *template_named_by(const cx_parser *p, size_t start, size_t end)
{
    cx_namespace *ns = NULL;
    cx_template_def *td;
    size_t k = start;
    int global = 0;
    if (k < end && p->toks[k].kind == WASMICC_TOK_PUNCT &&
        p->toks[k].subkind == WASMICC_CPPPUNCT_COLONCOLON) {
        ns = p->global_ns;
        global = 1;
        k++;
    }
    while (k + 2u < end && p->toks[k].kind == WASMICC_TOK_IDENT &&
           p->toks[k + 1u].kind == WASMICC_TOK_PUNCT &&
           p->toks[k + 1u].subkind == WASMICC_CPPPUNCT_COLONCOLON) {
        ns = ns == NULL && !global ? cx_lookup_ns_unqual(p, p->toks[k].text)
                                   : cx_find_child_ns(ns, p->toks[k].text, 1, 0);
        if (ns == NULL) return NULL;
        k += 2u;
    }
    if (k + 1u != end || p->toks[k].kind != WASMICC_TOK_IDENT) return NULL;
    if (ns != NULL) td = cx_lookup_template_in_scope_rec(ns->scope, p->toks[k].text, 0);
    else td = cx_lookup_template(p, p->toks[k].text);
    return td != NULL && (td->kind == CXTMPL_CLASS || td->kind == CXTMPL_ALIAS) ? td : NULL;
}

static void parse_nontype_targ(cx_parser *p, const cx_tparam *tp, size_t end, wasmicc_cx_targ_desc *out)
{
    wasmicc_cx_expr *ce;
    size_t start = p->pos;
    const int saved_unevaluated = p->in_unevaluated;
    int64_t val = 0;
    out->kind = 1;
    out->val_ty = tp != NULL && !tp->is_auto && !tp->ty_dependent ? tp->nontype_ty : NULL;
    if (p->soft_mode == CXSOFT_PLACEHOLDER && cx_range_is_dependent(p, start, end)) {
        const wasmicc_cx_sym *sym = end == start + 1u ? cx_lookup_sym(p, p->toks[start].text) : NULL;
        out->dependent = 1;
        out->val = 1;
        if (sym != NULL && sym->is_tparam_nontype) out->tparam_idx = sym->tparam_idx;
        p->pos = end;
        return;
    }
    p->in_tmpl_args++;
    p->in_unevaluated = 0; /* the value is needed even inside decltype */
    ce = cx_parse_cond(p);
    p->in_unevaluated = saved_unevaluated;
    p->in_tmpl_args--;
    if (out->val_ty == NULL) {
        out->val_ty = ce->type != NULL ? wasmicc_cx_type_unqual(p->arena, ce->type)
                                       : wasmicc_cx_type_prim(WASMICC_CX_INT);
    }
    if (!cx_eval_const(p, ce, &val)) {
        cx_error_constant(p, ce, ce->span, "a template argument must be a constant");
    }
    out->val = out->val_ty->kind == WASMICC_CX_BOOL ? (val != 0) : val;
}

/* Parses the template argument that ends at end; tp is NULL when its kind is not known. */
static void parse_targ(cx_parser *p, const cx_tparam *tp, size_t end, wasmicc_cx_targ_desc *out)
{
    cx_template_def *named = tp == NULL || tp->kind == CXTP_TMPL ? template_named_by(p, p->pos, end) : NULL;
    memset(out, 0, sizeof(*out));
    out->tparam_idx = -1;
    if (tp == NULL && named != NULL && cx_is_type_start(p) && cx_lookup_sym(p, p->toks[p->pos].text) != NULL) {
        named = NULL; /* the injected class name means the class itself */
    }
    if (named != NULL) {
        named = cx_tmpl_canon(named);
        out->kind = 2;
        out->tmpl_def = named;
        out->tmpl_name = named->name;
        if (named->has_body == -1) out->tparam_idx = (int)(named->spec_start - 1u);
        p->pos = end;
    } else if (tp != NULL && tp->kind == CXTP_TMPL) {
        cx_error_at(p, cx_peek(p)->span, "expected the name of a template", NULL);
    } else if ((tp != NULL && tp->kind == CXTP_NONTYPE) || (tp == NULL && !cx_is_type_start(p))) {
        parse_nontype_targ(p, tp, end, out);
    } else {
        p->in_tmpl_args++;
        out->type = cx_parse_typename(p);
        p->in_tmpl_args--;
    }
}

static void push_targ(
    cx_parser *p, wasmicc_cx_targ_desc **args, size_t *cnt, size_t *cap, const wasmicc_cx_targ_desc *arg)
{
    if (*cnt == *cap) {
        size_t nc = *cap == 0u ? 4u : *cap * 2u;
        wasmicc_cx_targ_desc *na = (wasmicc_cx_targ_desc *)wasmicc_arena_alloc(
            p->arena, nc * sizeof(wasmicc_cx_targ_desc));
        if (*cnt > 0u) memcpy(na, *args, *cnt * sizeof(wasmicc_cx_targ_desc));
        *args = na;
        *cap = nc;
    }
    (*args)[(*cnt)++] = *arg;
}

/* Says whether element i of a pack named in the range is itself an unexpanded pattern. */
static int range_elem_is_pack_exp(const cx_parser *p, size_t start, size_t end, size_t i)
{
    size_t k;
    for (k = start; k < end; ++k) {
        const cx_tpack_binding *tb = p->toks[k].kind == WASMICC_TOK_IDENT
            ? cx_lookup_tpack(p, p->toks[k].text) : NULL;
        if (tb != NULL && i < tb->count && tb->elems[i].is_pack_exp) return 1;
    }
    return 0;
}

int cx_parse_tmpl_default(
    cx_parser *p, const cx_template_def *td, size_t idx, const wasmicc_cx_targ_desc *args,
    wasmicc_cx_targ_desc *out, wasmicc_span sp)
{
    cx_inst_ctx ctx;
    const cx_tparam *tp = &td->params[idx];
    int half = 0, failed;
    if (!tp->has_default) return 0;
    cx_inst_enter(p, &ctx, td->def_ns, td->enclosing_class, p->soft_mode);
    cx_begin_step(p, td, args, idx, sp);
    (void)cx_push_tmpl_scope(p, td, tp->def_params != NULL ? tp->def_params : td->params, td->param_count, args, idx, sp);
    p->pos = tp->def_start;
    parse_targ(p, tp, cx_skip_tmpl_arg(p, tp->def_start, &half), out);
    failed = cx_inst_leave(p, &ctx);
    if (failed) p->soft_failed = 1;
    return !failed;
}

/* Completes the arguments of a class, alias or variable template: packs, defaults and constraints. */
static int finish_targ_list(
    cx_parser *p, const cx_template_def *td, wasmicc_cx_targ_desc *in, size_t cnt,
    wasmicc_cx_targ_desc **out_args, size_t *out_cnt, wasmicc_span end_sp, wasmicc_span sp)
{
    wasmicc_cx_targ_desc *args;
    size_t i;
    int dep = 0, has_pack = 0;
    for (i = 0u; i < cnt; ++i) {
        if (in[i].is_pack_exp && (i >= td->param_count || !td->params[i].is_pack)) {
            int in_pack = td->param_count > 0u && td->params[td->param_count - 1u].is_pack &&
                          i >= td->param_count - 1u;
            if (in_pack) continue;
            *out_args = in; /* an unknown number of arguments follows */
            *out_cnt = cnt;
            return 1;
        }
    }
    args = (wasmicc_cx_targ_desc *)wasmicc_arena_calloc(
        p->arena, td->param_count + 1u, sizeof(wasmicc_cx_targ_desc));
    for (i = 0u; i < td->param_count; ++i) {
        const cx_tparam *tp = &td->params[i];
        if (tp->is_pack) {
            has_pack = 1;
            args[i].kind = 3;
            args[i].tparam_idx = -1;
            args[i].pack_count = cnt > i ? cnt - i : 0u;
            args[i].pack_elems = args[i].pack_count > 0u ? &in[i] : NULL;
        } else if (i < cnt) {
            args[i] = in[i];
        } else if (!tp->has_default) {
            cx_error_with(p, end_sp, "too few template arguments for '%1'", NULL, td->name, NULL, NULL);
            return 0;
        } else if (!cx_parse_tmpl_default(p, td, i, args, &args[i], sp)) {
            return 0;
        }
        if (cx_targ_is_dependent(&args[i])) dep = 1;
        if (tp->kind == CXTP_NONTYPE && tp->ty_dependent && !tp->is_pack && !dep) {
            const wasmicc_cx_type *vt = NULL;
            if (!cx_resolve_nontype_type(p, td, i, args, i, &vt, sp)) {
                cx_error_with(p, sp, "these arguments do not meet the condition of template '%1'", NULL, td->name, NULL, NULL);
                return 0;
            }
            args[i].val_ty = vt;
        }
    }
    if (!has_pack && cnt > td->param_count) {
        cx_error_with(p, end_sp, "too many template arguments for '%1'", NULL, td->name, NULL, NULL);
        return 0;
    }
    *out_args = args;
    *out_cnt = td->param_count;
    return 1;
}

int cx_parse_tmpl_arg_list(
    cx_parser *p, const cx_template_def *td,
    wasmicc_cx_targ_desc **out_args, size_t *out_cnt, wasmicc_span sp)
{
    wasmicc_cx_targ_desc *args = NULL;
    size_t cnt = 0u, cap = 0u;
    wasmicc_span end_sp = sp; /* the first argument too many, or where one is missing */
    if (td != NULL && td->has_body == -1) td = NULL;
    cx_expect_punct(p, WASMICC_CPPPUNCT_LT, "expected '<' before the template arguments", "insert '<'");
    while (!cx_at_tmpl_gt(p) && !cx_at_eof(p)) {
        const cx_tparam *tp = NULL;
        wasmicc_cx_targ_desc targ;
        size_t start = p->pos, n = 0u, i;
        int half = 0;
        size_t end = cx_skip_tmpl_arg(p, start, &half);
        if (td != NULL && cnt == td->param_count) end_sp = cx_peek(p)->span;
        int expands = !half && end > start && p->toks[end - 1u].kind == WASMICC_TOK_PUNCT &&
                      p->toks[end - 1u].subkind == WASMICC_CPPPUNCT_ELLIPSIS;
        if (td != NULL && td->param_count > 0u) {
            if (cnt < td->param_count) tp = &td->params[cnt];
            else if (td->params[td->param_count - 1u].is_pack) tp = &td->params[td->param_count - 1u];
        }
        if (!expands) {
            parse_targ(p, tp, end, &targ);
            push_targ(p, &args, &cnt, &cap, &targ);
        } else if (cx_find_pack_len_in_range(p, start, end - 1u, &n)) {
            int saved_cursor = p->pack_elem_cursor;
            for (i = 0u; i < n; ++i) {
                p->pos = start;
                p->pack_elem_cursor = (int)i;
                if (td != NULL && cnt < td->param_count) tp = &td->params[cnt];
                parse_targ(p, tp, end - 1u, &targ);
                targ.is_pack_exp = range_elem_is_pack_exp(p, start, end - 1u, i);
                push_targ(p, &args, &cnt, &cap, &targ);
            }
            p->pack_elem_cursor = saved_cursor;
            p->pos = end;
        } else {
            parse_targ(p, tp, end - 1u, &targ);
            targ.is_pack_exp = 1;
            push_targ(p, &args, &cnt, &cap, &targ);
            p->pos = end;
        }
        if (p->pending_gt || !cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
    }
    if (td != NULL && cnt < td->param_count) end_sp = cx_peek(p)->span;
    cx_expect_tmpl_gt(p, "expected '>' after the template arguments", "insert '>'");
    if (td != NULL && td->kind != CXTMPL_FUNC) {
        return finish_targ_list(p, td, args, cnt, out_args, out_cnt, end_sp, sp);
    }
    *out_args = args;
    *out_cnt = cnt;
    return 1;
}

/* ---------- Classes, aliases and variables ---------- */

static cx_tmpl_inst *add_args(
    cx_parser *p, cx_tmpl_inst **list, size_t *cnt, size_t *cap, const wasmicc_cx_targ_desc *args, size_t acnt)
{
    cx_tmpl_inst *slot;
    if (*cnt == *cap) {
        size_t nc = *cap == 0u ? 8u : *cap * 2u;
        cx_tmpl_inst *ni = (cx_tmpl_inst *)wasmicc_arena_alloc(p->arena, nc * sizeof(cx_tmpl_inst));
        if (*cnt > 0u) memcpy(ni, *list, *cnt * sizeof(cx_tmpl_inst));
        *list = ni;
        *cap = nc;
    }
    slot = &(*list)[(*cnt)++];
    memset(slot, 0, sizeof(*slot));
    if (acnt > 0u) {
        slot->args = (wasmicc_cx_targ_desc *)wasmicc_arena_alloc(p->arena, acnt * sizeof(wasmicc_cx_targ_desc));
        memcpy(slot->args, args, acnt * sizeof(wasmicc_cx_targ_desc));
    }
    slot->arg_count = acnt;
    return slot;
}

static cx_tmpl_inst *add_inst(cx_parser *p, cx_template_def *td, const wasmicc_cx_targ_desc *args, size_t acnt)
{
    return add_args(p, &td->insts, &td->inst_count, &td->inst_cap, args, acnt);
}

/* Notes that args do not fit the declaration of td, so that the same call does not try them again and again. */
static void add_misfit(cx_parser *p, cx_template_def *td, const wasmicc_cx_targ_desc *args, size_t acnt)
{
    if (p->deduce_depth == 0u) return;
    if (td->misfit_epoch != p->deduce_epoch) td->misfit_count = 0u;
    td->misfit_epoch = p->deduce_epoch;
    (void)add_args(p, &td->misfits, &td->misfit_count, &td->misfit_cap, args, acnt);
}

/* Says whether the current call has found already that args do not fit td. */
static int is_misfit(const cx_parser *p, const cx_template_def *td, const wasmicc_cx_targ_desc *args, size_t acnt)
{
    size_t i;
    if (p->deduce_depth == 0u || td->misfit_epoch != p->deduce_epoch) return 0;
    for (i = 0u; i < td->misfit_count; ++i) {
        if (cx_targs_equal(td->misfits[i].args, td->misfits[i].arg_count, args, acnt)) return 1;
    }
    return 0;
}

static const cx_tmpl_inst *find_inst(const cx_template_def *td, const wasmicc_cx_targ_desc *args, size_t acnt)
{
    size_t i;
    for (i = 0u; i < td->inst_count; ++i) {
        if (cx_targs_equal(td->insts[i].args, td->insts[i].arg_count, args, acnt)) return &td->insts[i];
    }
    return NULL;
}

/* Parses an out-of-class member definition for a class made from the template. */
static void instantiate_oom(cx_parser *p, cx_template_def *td, const cx_tmpl_oom *oom, size_t idx, wasmicc_span sp)
{
    const cx_tmpl_inst inst = td->insts[idx];
    int is_explicit = oom->param_count == 0u;
    cx_inst_ctx ctx;
    cx_tmpl_spec pat;
    wasmicc_cx_targ_desc *ded = NULL;
    int score = 0;
    memset(&pat, 0, sizeof(pat));
    pat.params = oom->params;
    pat.param_count = oom->param_count;
    pat.pat_start = oom->pat_start;
    pat.pat_end = oom->pat_end;
    if (inst.cls_type != NULL && inst.cls_type->cls->is_pending) return; /* read when the class is */
    if (!cx_match_spec_pattern(p, td, &pat, inst.args, inst.arg_count, &ded, &score, sp)) return;
    if (inst.from_spec && !is_explicit && score != inst.spec_score) return; /* belongs to the primary template */
    cx_inst_enter(p, &ctx, td->def_ns, td->enclosing_class, CXSOFT_NONE);
    if (push_class_frame(p, inst.cls_type, sp)) {
        (void)cx_push_tmpl_scope(p, td, oom->params, oom->param_count, ded, oom->param_count, sp);
        if (oom->scope != NULL) p->scope->parent = oom->scope;
        p->in_outside = is_explicit ? CXOUT_EXPLICIT : CXOUT_GENERIC;
        p->pos = oom->decl_start;
        cx_parse_top_decl(p, p->cur_tu, p->cur_tu_cap);
    }
    (void)cx_inst_leave(p, &ctx);
}

/* Reads every out-of-class definition for one class, explicit specialisations first. */
static void instantiate_ooms(cx_parser *p, cx_template_def *td, size_t idx, wasmicc_span sp)
{
    size_t i;
    for (i = 0u; i < td->oom_count; ++i) {
        if (td->ooms[i].param_count == 0u) instantiate_oom(p, td, &td->ooms[i], idx, sp);
    }
    for (i = 0u; i < td->oom_count; ++i) {
        if (td->ooms[i].param_count > 0u) instantiate_oom(p, td, &td->ooms[i], idx, sp);
    }
}

/* Gives the class that C<args> names, without reading its body. */
static wasmicc_cx_type *name_class(
    cx_parser *p, cx_template_def *td, const wasmicc_cx_targ_desc *args, size_t acnt)
{
    size_t fm_cnt = 0u;
    const cx_tmpl_inst *known = find_inst(td, args, acnt);
    wasmicc_cx_type *rec;
    wasmicc_cx_mangle_targ *margs;
    cx_tmpl_inst *slot;
    cx_inst_ctx ctx;
    if (known != NULL) return known->cls_type;
    flatten_mangle_targs(p->arena, args, acnt, &margs, &fm_cnt);
    rec = wasmicc_cx_type_record(p->arena, format_tmpl_display_tag(p->arena, td->name, args, acnt), td->is_union);
    rec->mangled_tag = wasmicc_cx_mangle_tmpl_name(p->arena, td->name, margs, fm_cnt);
    rec->tmpl_def = td;
    slot = add_inst(p, td, args, acnt);
    slot->cls_type = rec;
    rec->tmpl_args = slot->args;
    rec->tmpl_arg_count = acnt;
    cx_inst_enter(p, &ctx, td->def_ns, td->enclosing_class, CXSOFT_NONE);
    cx_init_class_info(p, rec, !td->is_struct);
    (void)cx_inst_leave(p, &ctx);
    rec->cls->is_pending = 1;
    return rec;
}

/* Finds the specialisation that fits args best, and what its parameters stand for; NULL when none fits. */
static const cx_tmpl_spec *find_spec(
    cx_parser *p, cx_template_def *td, const wasmicc_cx_targ_desc *args, size_t acnt,
    wasmicc_cx_targ_desc **out_ded, int *out_score, wasmicc_span sp)
{
    size_t i;
    const cx_tmpl_spec *best = NULL;
    *out_score = -1;
    *out_ded = NULL;
    for (i = 0u; i < td->spec_count; ++i) {
        wasmicc_cx_targ_desc *ded = NULL;
        int sc = 100000;
        if (td->specs[i].is_explicit_full) {
            if (!cx_targs_equal(td->specs[i].args, td->specs[i].arg_count, args, acnt)) continue;
        } else if (!cx_match_spec_pattern(p, td, &td->specs[i], args, acnt, &ded, &sc, sp)) {
            continue;
        }
        if (best == NULL || sc > *out_score) {
            best = &td->specs[i];
            *out_score = sc;
            *out_ded = ded;
        }
    }
    return best;
}

/* Reads the body of a class made from a template; it stays pending while the template has none. */
static void instantiate_body(cx_parser *p, wasmicc_cx_type *rec, wasmicc_span sp)
{
    size_t slot_idx = 0u, i;
    cx_template_def *td = (cx_template_def *)rec->tmpl_def;
    const wasmicc_cx_targ_desc *args = rec->tmpl_args;
    size_t acnt = rec->tmpl_arg_count;
    int best_score;
    wasmicc_cx_targ_desc *best_ded;
    const cx_tmpl_spec *best;
    cx_inst_ctx ctx;
    if (rec->cls->is_matching) return; /* a specialisation needs the class that it is matched against */
    rec->cls->is_matching = 1;
    best = find_spec(p, td, args, acnt, &best_ded, &best_score, sp);
    rec->cls->is_matching = 0;

    if (best == NULL ? !td->has_body && td->spec_end <= td->spec_start : !best->has_body) return;
    if (!rec->cls->is_pending) return; /* matching the specialisations needed it */

    rec->cls->is_pending = 0;
    while (td->insts[slot_idx].cls_type != rec) slot_idx++;
    td->insts[slot_idx].from_spec = best != NULL;
    td->insts[slot_idx].spec_score = best_score;

    cx_inst_enter(p, &ctx, td->def_ns, td->enclosing_class, CXSOFT_NONE);
    if (push_class_frame(p, rec, sp)) {
        if (best != NULL) {
            (void)cx_push_tmpl_scope(p, td, best->params, best->param_count, best_ded, best->param_count, sp);
            p->pos = best->decl_start;
        } else {
            (void)cx_push_tmpl_scope(p, td, td->params, td->param_count, args, acnt, sp);
            p->pos = td->spec_start;
        }
        /* the body follows its own keyword, which a specialization may choose anew */
        rec->cls->is_class = p->toks[p->pos - 1u].kind == WASMICC_TOK_KEYWORD &&
                             p->toks[p->pos - 1u].subkind == WASMICC_CPPKW_CLASS;
        for (i = 0u; i < td->oom_count; ++i) if (td->ooms[i].param_count == 0u) rec->cls->keeps_bodies = 1;
        cx_parse_record_spec_into(p, td->is_union, rec->cls->is_class, rec);
        instantiate_ooms(p, td, slot_idx, sp);
        rec->cls->keeps_bodies = 0;
        for (i = 0u; i < rec->cls->member_count; ++i) {
            const wasmicc_cx_member *m = &rec->cls->members[i];
            if (m->sym != NULL && m->sym->fn_body != NULL && (m->is_virtual || m->is_auto_ret)) cx_complete_fn(p, m->sym);
        }
    }
    (void)cx_inst_leave(p, &ctx);
}

/* Reads the body of a class that was only named so far. */
void cx_complete_class(cx_parser *p, const wasmicc_cx_type *ty, wasmicc_span sp)
{
    wasmicc_cx_type *self, *copy = (wasmicc_cx_type *)ty;
    if (!cx_type_is_record(ty) || ty->cls == NULL) return;
    self = ty->unqual_self != NULL ? (wasmicc_cx_type *)ty->unqual_self : copy;
    if (self->cls->is_pending) instantiate_body(p, self, sp);
    if (copy == self || copy->is_complete || !self->is_complete) return;
    copy->field_types = self->field_types;
    copy->field_count = self->field_count;
    copy->is_complete = 1;
}

/* Completes the class that ty needs here, and reports one that has no definition. */
int cx_require_class(cx_parser *p, const wasmicc_cx_type *ty, wasmicc_span sp)
{
    while (ty != NULL && ty->kind == WASMICC_CX_ARRAY) ty = ty->elem;
    if (!cx_type_is_record(ty)) return 1;
    cx_complete_class(p, ty, sp);
    if (ty->is_complete || (ty->unqual_self != NULL && ty->unqual_self->is_complete)) return 1;
    if (ty->cls != NULL && ty->cls->scope != NULL) {
        cx_error_types(p, sp, "'%1' is still being defined here", "use a pointer or reference", ty, NULL);
    } else {
        cx_error_types(p, sp, "'%1' is declared but not defined here", NULL, ty, NULL);
    }
    return 0;
}

wasmicc_cx_type *cx_instantiate_class_template(
    cx_parser *p, cx_template_def *td, const wasmicc_cx_targ_desc *args, size_t acnt, wasmicc_span sp)
{
    wasmicc_cx_type *rec;
    td = cx_tmpl_canon(td);
    if (td == NULL) return NULL;
    rec = name_class(p, td, args, acnt);
    cx_complete_class(p, rec, sp);
    return rec->cls->is_pending ? NULL : rec;
}

/* The type that C<args> stands for while args still use template parameters. */
static wasmicc_cx_type *dependent_template_id(
    cx_parser *p, cx_template_def *td, const wasmicc_cx_targ_desc *args, size_t acnt)
{
    int idx = td->has_body == -1 ? (int)(td->spec_start - 1u) : -1;
    wasmicc_cx_type *dt = wasmicc_cx_type_tparam(p->arena, idx, td->name);
    dt->tmpl_def = td;
    if (acnt > 0u) {
        wasmicc_cx_targ_desc *cp = (wasmicc_cx_targ_desc *)wasmicc_arena_alloc(
            p->arena, acnt * sizeof(wasmicc_cx_targ_desc));
        memcpy(cp, args, acnt * sizeof(wasmicc_cx_targ_desc));
        dt->tmpl_args = cp;
        dt->tmpl_arg_count = acnt;
    }
    return dt;
}

wasmicc_cx_type *cx_parse_and_instantiate_tmpl_type(
    cx_parser *p, cx_template_def *td, wasmicc_span sp)
{
    wasmicc_cx_targ_desc *args = NULL;
    size_t acnt = 0u, i;
    int dep;
    wasmicc_cx_type *res;
    td = cx_tmpl_canon(td);
    if (td == NULL || !cx_at_punct(p, WASMICC_CPPPUNCT_LT)) return NULL;
    dep = td->has_body == -1;
    if (!cx_parse_tmpl_arg_list(p, td, &args, &acnt, sp)) return p->soft_mode == CXSOFT_NONE ? (wasmicc_cx_type *)cx_unknown_type(p) : NULL;
    for (i = 0u; i < acnt && !dep; ++i) dep = cx_targ_is_dependent(&args[i]);
    if (td->kind == CXTMPL_ALIAS) {
        cx_inst_ctx ctx;
        int failed;
        if (acnt != td->param_count) return dependent_template_id(p, td, args, acnt);
        cx_inst_enter(p, &ctx, td->def_ns, td->enclosing_class, dep ? CXSOFT_PLACEHOLDER : p->soft_mode);
        cx_begin_step(p, td, args, acnt, sp);
        (void)cx_push_tmpl_scope(p, td, td->params, td->param_count, args, acnt, sp);
        p->pos = td->spec_start;
        res = (wasmicc_cx_type *)cx_parse_typename(p);
        failed = cx_inst_leave(p, &ctx);
        if (failed) p->soft_failed = 1;
        return res;
    }
    if (td->kind != CXTMPL_CLASS) return NULL;
    if (dep) return dependent_template_id(p, td, args, acnt);
    return name_class(p, td, args, acnt);
}

/* ---------- Function templates ---------- */

/* Parses the declaration of a function template, whose parameters are in scope. */
void cx_parse_tmpl_signature(
    cx_parser *p, const cx_template_def *td, cx_decl_specs *ds, cx_declarator *decl, int *out_const, int *out_rq)
{
    cx_inst_ctx ctx;
    int is_const_m = 0, rq = 0, end_gt, failed;
    size_t end;
    cx_inst_enter(p, &ctx, td->def_ns, td->enclosing_class, p->soft_mode);
    p->sig_td = td;
    p->pos = td->decl_start;
    memset(ds, 0, sizeof(*ds));
    ds->type = wasmicc_cx_type_prim(WASMICC_CX_VOID);
    if (td->is_generic_lambda) {
        cx_parse_declarator(p, ds->type, 1, decl);
        while (cx_match_kw(p, WASMICC_CPPKW_MUTABLE) || cx_match_kw(p, WASMICC_CPPKW_CONSTEXPR)) {}
        if (cx_match_kw(p, WASMICC_CPPKW_NOEXCEPT) && cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
            cx_skip_balanced_parens(p);
        }
        if (cx_match_punct(p, WASMICC_CPPPUNCT_ARROW)) {
            const wasmicc_cx_type *trt = cx_parse_typename(p);
            if (decl->type != NULL && decl->type->kind == WASMICC_CX_FUNC) {
                decl->type = wasmicc_cx_type_func(
                    p->arena, trt, decl->type->params, decl->type->param_count, decl->type->is_variadic);
                decl->has_trailing_ret = 1;
            }
        }
        ds->is_auto = 1;
        is_const_m = td->lambda_is_const;
    } else {
        if (td->is_ctor) {
            for (;;) {
                if (cx_match_kw(p, WASMICC_CPPKW_EXPLICIT)) ds->is_explicit = 1;
                else if (cx_match_kw(p, WASMICC_CPPKW_CONSTEXPR)) ds->is_constexpr = 1;
                else if (!cx_match_kw(p, WASMICC_CPPKW_INLINE)) break;
            }
        } else {
            cx_parse_decl_specs(p, ds);
        }
        cx_parse_declarator(p, ds->type, 0, decl);
        rq = decl->ref_qual;
        if (decl->type != NULL && decl->type->is_const) {
            is_const_m = 1; /* "const" before a trailing return type */
            decl->type = wasmicc_cx_type_unqual(p->arena, decl->type);
        }
        if (td->enclosing_class != NULL && !td->is_ctor) {
            if (cx_match_kw(p, WASMICC_CPPKW_CONST)) is_const_m = 1;
            if (cx_match_punct(p, WASMICC_CPPPUNCT_ANDAND)) rq = 2;
            else if (cx_match_punct(p, WASMICC_CPPPUNCT_AMP)) rq = 1;
        }
        if (cx_match_kw(p, WASMICC_CPPKW_NOEXCEPT) && cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
            cx_skip_balanced_parens(p);
        }
    }
    end = p->pos;
    end_gt = p->pending_gt;
    failed = cx_inst_leave(p, &ctx);
    p->pos = end;
    p->pending_gt = end_gt;
    if (failed) p->soft_failed = 1;
    if (out_const != NULL) *out_const = is_const_m;
    if (out_rq != NULL) *out_rq = rq;
}

/* Finds the function made from another declaration of the same template, or NULL. */
static wasmicc_cx_sym *find_redeclared_fn(
    const cx_template_def *td, const wasmicc_cx_targ_desc *args, size_t acnt, const char *mname)
{
    const cx_template_def *c;
    size_t i;
    if (td->is_outside) {
        const wasmicc_cx_class_info *ci = td->enclosing_class->cls;
        for (i = 0u; i < ci->member_count; ++i) {
            const cx_template_def *mt = (const cx_template_def *)ci->members[i].tmpl_def;
            const cx_tmpl_inst *inst;
            if (ci->members[i].kind != WASMICC_CXMEM_TEMPLATE || mt == NULL || mt->kind != CXTMPL_FUNC ||
                mt->param_count != td->param_count || strcmp(mt->name, td->name) != 0) {
                continue;
            }
            inst = find_inst(mt, args, acnt);
            if (inst != NULL && inst->func_sym != NULL && strcmp(inst->func_sym->mangled_name, mname) == 0) {
                return inst->func_sym;
            }
        }
        return NULL;
    }
    for (c = cx_lookup_template_in_scope_rec(td->def_scope, td->name, 0); c != NULL; c = c->next_overload) {
        const cx_template_def *ct = c->canon != NULL ? c->canon : c;
        const cx_tmpl_inst *inst;
        if (ct == td || ct->kind != CXTMPL_FUNC || ct->param_count != td->param_count) continue;
        inst = find_inst(ct, args, acnt);
        if (inst != NULL && inst->func_sym != NULL && strcmp(inst->func_sym->mangled_name, mname) == 0) {
            return inst->func_sym;
        }
    }
    return NULL;
}

/* Substitutes args into the declaration only; NULL when that fails. The body waits for cx_complete_fn. */
wasmicc_cx_sym *cx_declare_func_template(
    cx_parser *p, cx_template_def *td, const wasmicc_cx_targ_desc *args, size_t acnt, wasmicc_span sp)
{
    cx_inst_ctx ctx;
    cx_decl_specs ds;
    cx_declarator decl;
    int is_const_m = 0, rq = 0, is_deleted = 0;
    const cx_tmpl_inst *known;
    const wasmicc_cx_type *u_fty, *c_fty;
    wasmicc_cx_type *rec;
    wasmicc_cx_mangle_targ *margs;
    size_t fm_cnt = 0u, k;
    wasmicc_cx_sym *sym;
    cx_fn_body *b;
    const char *mname;

    td = cx_tmpl_canon(td);
    if (td == NULL) return NULL;
    known = find_inst(td, args, acnt);
    if (known != NULL) return known->func_sym;
    if (is_misfit(p, td, args, acnt)) return NULL;

    rec = (wasmicc_cx_type *)td->enclosing_class;
    b = cx_new_fn_body(p);
    cx_inst_enter(p, &ctx, td->def_ns, rec, CXSOFT_SUBST);
    cx_begin_step(p, td, args, acnt, sp);
    (void)cx_push_tmpl_scope(p, td, td->params, td->param_count, args, acnt, sp);
    cx_parse_tmpl_signature(p, td, &ds, &decl, &is_const_m, &rq);
    if (rec != NULL && cx_is_alloc_name(td->name)) ds.is_static = 1;
    b->scope = p->scope;
    b->body_pos = td->is_generic_lambda ? td->spec_start : p->pos;
    b->has_body = td->is_generic_lambda || cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE) ||
                  (td->is_ctor && cx_at_punct(p, WASMICC_CPPPUNCT_COLON));
    if (cx_match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) is_deleted = cx_at_kw(p, WASMICC_CPPKW_DELETE);
    if (cx_inst_leave(p, &ctx) || decl.type == NULL || decl.type->kind != WASMICC_CX_FUNC) {
        add_misfit(p, td, args, acnt);
        return NULL;
    }
    u_fty = decl.type;
    c_fty = u_fty;
    if (rec != NULL && !ds.is_static) {
        const wasmicc_cx_type *rt = is_const_m ? wasmicc_cx_type_qual(p->arena, rec, 1, 0) : rec;
        const wasmicc_cx_type **c_ptys = (const wasmicc_cx_type **)wasmicc_arena_alloc(
            p->arena, (u_fty->param_count + 1u) * sizeof(const wasmicc_cx_type *));
        c_ptys[0] = wasmicc_cx_type_ptr(p->arena, rt);
        for (k = 0u; k < u_fty->param_count; ++k) c_ptys[k + 1u] = u_fty->params[k];
        c_fty = wasmicc_cx_type_func(p->arena, u_fty->ret, c_ptys, u_fty->param_count + 1u, u_fty->is_variadic);
    }
    flatten_mangle_targs(p->arena, args, acnt, &margs, &fm_cnt);
    if (rec != NULL && rec->cls != NULL) {
        mname = wasmicc_cx_mangle_method_tmpl(
            p->arena, rec->cls->ns_parts, rec->cls->ns_count, ds.is_static ? 0 : (is_const_m | (rq << 1)),
            td->is_ctor ? 1 : 0, td->name, u_fty, margs, fm_cnt);
    } else {
        mname = wasmicc_cx_mangle_func_tmpl(
            p->arena, td->ns_parts, td->ns_count, td->name, u_fty, margs, fm_cnt);
    }

    sym = find_redeclared_fn(td, args, acnt, mname);
    if (sym != NULL) {
        add_inst(p, td, args, acnt)->func_sym = sym;
        if (td->is_outside) ds.is_static = sym->is_static; /* only the class says static */
        if (sym->fn_body == NULL || ((cx_fn_body *)sym->fn_body)->has_body || !b->has_body) return sym;
    } else {
        sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        sym->name = td->name;
        sym->mangled_name = mname;
        sym->type = c_fty;
        sym->kind = WASMICC_CXSYM_FUNC;
        sym->span = td->span;
        sym->vslot = -1;
        sym->is_static = ds.is_static;
        sym->is_member_func = rec != NULL && !ds.is_static;
        sym->is_const_method = is_const_m;
        sym->ref_qual = rq;
        sym->is_deleted = is_deleted;
        sym->is_noreturn = ds.attrs.is_noreturn;
        sym->default_args = decl.default_args;
        sym->default_arg_count = decl.param_count;
        add_inst(p, td, args, acnt)->func_sym = sym;
    }
    sym->is_inline = 1;
    if (ds.is_constexpr || td->is_generic_lambda) sym->is_constexpr = 1;
    b->sym = sym;
    b->td = td;
    b->rec = rec;
    b->ns = td->def_ns;
    b->decl = decl;
    b->is_auto = ds.is_auto && !decl.has_trailing_ret;
    b->is_decltype_auto = ds.is_decltype_auto;
    b->args = args;
    b->arg_count = acnt;
    b->span = sp;
    if (rec != NULL) {
        wasmicc_cx_member *m = (wasmicc_cx_member *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_member));
        m->kind = td->is_ctor ? WASMICC_CXMEM_CTOR : WASMICC_CXMEM_METHOD;
        m->access = WASMICC_CXACC_PUBLIC;
        m->name = td->name;
        m->type = u_fty;
        m->sym = sym;
        m->is_static = ds.is_static;
        m->is_explicit = ds.is_explicit;
        m->is_const_method = is_const_m;
        m->ref_qual = rq;
        m->is_deleted = sym->is_deleted;
        m->is_auto_ret = b->is_auto;
        m->is_decltype_auto = ds.is_decltype_auto;
        m->param_names = decl.param_names;
        m->param_count = decl.param_count;
        b->member = m;
    }
    sym->fn_body = b;
    return sym;
}

static void parse_free_fn_body(cx_parser *p, cx_fn_body *b)
{
    wasmicc_cx_sym *sym = b->sym;
    const wasmicc_cx_type *fty = sym->type;
    wasmicc_cx_decl *d = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
    size_t k;
    d->kind = WASMICC_CXDECL_FUNC;
    d->sym = sym;
    d->span = b->decl.span.file_id != WASMICC_FILE_INVALID ? b->decl.span : sym->span;
    d->param_count = fty->param_count;
    if (d->param_count > 0u) {
        d->params = (wasmicc_cx_sym **)wasmicc_arena_alloc(p->arena, d->param_count * sizeof(wasmicc_cx_sym *));
    }
    p->cur_func_name = sym->name;
    cx_push_scope_kind(p, CXSCOPE_FUNC);
    for (k = 0u; k < d->param_count; ++k) {
        const char *pn = b->decl.param_names != NULL ? b->decl.param_names[k] : NULL;
        if (pn == NULL) pn = cx_fmt_temp_name(p, "_arg", p->temp_counter++);
        d->params[k] = cx_insert_sym(p, pn, fty->params[k], WASMICC_CXSYM_PARAM, sym->span);
    }
    cx_bind_fn_pack(p, &b->decl, d->params);
    p->pos = b->body_pos;
    cx_begin_result(p, fty->ret, b->is_auto, b->is_decltype_auto);
    d->body = cx_parse_block(p);
    if (b->is_auto) {
        const wasmicc_cx_type *rt = p->deduced_ret_type != NULL
            ? p->deduced_ret_type : wasmicc_cx_type_prim(WASMICC_CX_VOID);
        sym->type = wasmicc_cx_type_func(p->arena, rt, fty->params, fty->param_count, fty->is_variadic);
    }
    cx_pop_scope(p);
    if (sym->is_constexpr) sym->constexpr_decl = d;
    if (p->cur_tu != NULL && p->cur_tu_cap != NULL) cx_append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
}

/* Binds the names of a function parameter pack to the parameters made from it. */
void cx_bind_fn_pack(cx_parser *p, const cx_declarator *decl, wasmicc_cx_sym **params)
{
    if (decl == NULL || decl->ppack_name == NULL) return;
    if (decl->ppack_start + decl->ppack_count > decl->param_count) return;
    cx_scope_bind_ppack(p, p->scope, decl->ppack_name,
                        decl->ppack_count > 0u ? &params[decl->ppack_start] : NULL, decl->ppack_count);
}

/* Looks for a later definition of a function template that was only declared when it was used. */
static void find_late_definition(cx_parser *p, cx_fn_body *b)
{
    const cx_template_def *td = b->td;
    const cx_tmpl_inst *inst = NULL;
    cx_template_def *c;
    size_t i;
    for (i = 0u; i < td->inst_count && inst == NULL; ++i) {
        if (td->insts[i].func_sym == b->sym) inst = &td->insts[i];
    }
    if (inst == NULL) return;
    for (c = cx_lookup_template_in_scope_rec(td->def_scope, td->name, 0); c != NULL; c = c->next_overload) {
        cx_template_def *ct = cx_tmpl_canon(c);
        if (ct == td || !ct->has_body || ct->param_count != td->param_count) continue;
        if (cx_declare_func_template(p, ct, inst->args, inst->arg_count, b->span) == b->sym) return;
    }
    c = cx_outside_holder(td->enclosing_class, td->name, td->is_ctor);
    for (c = c != NULL ? c->outside : NULL; c != NULL; c = c->outside) {
        if (c->param_count != td->param_count) continue;
        if (cx_declare_func_template(p, c, inst->args, inst->arg_count, b->span) == b->sym) return;
    }
}

/* Reads the initialiser of a static data member that waited until it was used. */
static void define_waiting_var(cx_parser *p, const cx_fn_body *b)
{
    wasmicc_cx_expr **args;
    size_t acnt;
    cx_init_form form;
    if (!b->rec->is_complete) cx_keep_bodies_so_far(p, b->rec);
    p->pos = b->body_pos;
    (void)cx_parse_init_clause(p, &args, &acnt, &form);
    cx_define_global(p, b->sym, args, acnt, form, b->sym->span);
}

cx_fn_body *cx_new_fn_body(const cx_parser *p)
{
    cx_fn_body *b = (cx_fn_body *)wasmicc_arena_calloc(p->arena, 1u, sizeof(cx_fn_body));
    b->chain = p->inst_chain + 1u;
    b->user = p->inst;
    return b;
}

/* Records the function or variable of b, and where it is used first. */
static int push_body_frame(cx_parser *p, const cx_fn_body *b)
{
    cx_inst_frame f;
    f.rec = b->rec;
    f.name = b->member != NULL && b->member->kind == WASMICC_CXMEM_DTOR ? cx_join(p, "~", b->member->name, "") : b->sym->name;
    f.td = b->td;
    f.args = b->args;
    f.arg_count = b->arg_count;
    f.span = b->is_chosen ? b->used_at : b->span;
    f.outer = b->user;
    return push_inst_frame(p, &f);
}

/* Parses or writes what a function or static data member leaves until it is used, once. */
void cx_complete_fn(cx_parser *p, wasmicc_cx_sym *sym)
{
    cx_fn_body *b = sym != NULL ? (cx_fn_body *)sym->fn_body : NULL;
    cx_inst_ctx ctx;
    const size_t saved_chain = p->inst_chain;
    if (b == NULL || b->done) return;
    if (!b->has_body && b->td != NULL) {
        find_late_definition(p, b);
        b = (cx_fn_body *)sym->fn_body;
    }
    if (!b->has_body) return;
    b->done = 1;
    if (b->chain > CX_INST_CHAIN_MAX) {
        cx_error_too_deep(p, b->span, CX_INST_CHAIN_MAX);
        return;
    }
    p->inst_chain = b->chain;
    cx_inst_enter(p, &ctx, b->ns, b->rec, CXSOFT_NONE);
    if (push_body_frame(p, b)) {
        p->scope = b->scope;
        if (b->is_var) {
            define_waiting_var(p, b);
        } else if (b->is_copy) {
            cx_write_special_body(p, b);
        } else if (b->inherited != NULL) {
            cx_write_inherited_ctor(p, b);
        } else if (b->member != NULL) {
            if (b->td != NULL) {
                p->pos = b->body_pos;
                cx_parse_member_body_range(p, b->member);
            }
            cx_parse_method_body(p, b->rec, b->member, b->td != NULL ? &b->decl : NULL);
        } else {
            parse_free_fn_body(p, b);
        }
    }
    (void)cx_inst_leave(p, &ctx);
    p->inst_chain = saved_chain;
}

/* Called when a call or address at sp selects sym: finishes what the caller needs at once. */
void cx_use_fn(cx_parser *p, wasmicc_cx_sym *sym, wasmicc_span sp)
{
    cx_fn_body *b = sym != NULL ? (cx_fn_body *)sym->fn_body : NULL;
    if (b == NULL) return;
    if (p->in_unevaluated == 0 && p->soft_mode == CXSOFT_NONE && !b->is_chosen) {
        b->is_chosen = 1;
        b->used_at = sp;
        b->user = p->inst;
    }
    if (b->done) return;
    if (b->is_var || b->is_auto || ((sym->is_constexpr || b->is_copy) && p->in_unevaluated == 0)) cx_complete_fn(p, sym);
}

/* ---------- Completing used functions ---------- */

static void use_stmt(cx_parser *p, const wasmicc_cx_stmt *s);

/* Notes that kept code refers to sym, and parses its body if that is still to be done. */
static void use_sym(cx_parser *p, wasmicc_cx_sym *sym)
{
    cx_complete_fn(p, sym);
    if (sym == NULL || sym->is_used || (sym->kind != WASMICC_CXSYM_FUNC && sym->kind != WASMICC_CXSYM_GLOBAL)) return;
    sym->is_used = 1;
    if (p->used_sym_count == p->used_sym_cap) {
        size_t nc = p->used_sym_cap == 0u ? 64u : p->used_sym_cap * 2u;
        wasmicc_cx_sym **ns = (wasmicc_cx_sym **)wasmicc_arena_alloc(p->arena, nc * sizeof(wasmicc_cx_sym *));
        if (p->used_sym_count > 0u) memcpy(ns, p->used_syms, p->used_sym_count * sizeof(wasmicc_cx_sym *));
        p->used_syms = ns;
        p->used_sym_cap = nc;
    }
    p->used_syms[p->used_sym_count++] = sym;
}

static void use_expr(cx_parser *p, const wasmicc_cx_expr *e)
{
    size_t i;
    if (e == NULL) return;
    switch (e->kind) {
    case WASMICC_CXEXPR_IDENT:
        if (e->as.ident.sym != NULL && e->as.ident.sym->is_deleted) cx_error_always(p, e->span, "use of a deleted function", NULL);
        use_sym(p, e->as.ident.sym);
        break;
    case WASMICC_CXEXPR_UNARY:
        use_expr(p, e->as.unary.operand);
        break;
    case WASMICC_CXEXPR_BINARY:
        use_expr(p, e->as.binary.lhs);
        use_expr(p, e->as.binary.rhs);
        break;
    case WASMICC_CXEXPR_TERNARY:
        use_expr(p, e->as.ternary.cond);
        use_expr(p, e->as.ternary.then_expr);
        use_expr(p, e->as.ternary.else_expr);
        break;
    case WASMICC_CXEXPR_CAST:
        use_expr(p, e->as.cast.expr);
        break;
    case WASMICC_CXEXPR_CALL:
        if (e->as.call.callee->kind != WASMICC_CXEXPR_IDENT || !e->as.call.callee->as.ident.sym->is_deleted) {
            use_expr(p, e->as.call.callee); /* a call of a deleted function is already reported */
        }
        for (i = 0u; i < e->as.call.arg_count; ++i) use_expr(p, e->as.call.args[i]);
        break;
    case WASMICC_CXEXPR_INDEX:
        use_expr(p, e->as.index_op.base);
        use_expr(p, e->as.index_op.index);
        break;
    case WASMICC_CXEXPR_MEMBER:
        use_sym(p, e->as.member.method_sym);
        use_expr(p, e->as.member.base);
        break;
    case WASMICC_CXEXPR_VA_START:
    case WASMICC_CXEXPR_VA_ARG:
    case WASMICC_CXEXPR_VA_END:
    case WASMICC_CXEXPR_VA_COPY:
        use_expr(p, e->as.va_op.ap);
        use_expr(p, e->as.va_op.arg2);
        break;
    case WASMICC_CXEXPR_INIT_LIST:
        for (i = 0u; i < e->as.init_list.item_count; ++i) use_expr(p, e->as.init_list.items[i].value);
        break;
    case WASMICC_CXEXPR_BUILTIN_MEM_SIZE:
    case WASMICC_CXEXPR_BUILTIN_MEM_GROW:
    case WASMICC_CXEXPR_BUILTIN_MEM_COPY:
    case WASMICC_CXEXPR_BUILTIN_MEM_FILL:
        use_expr(p, e->as.mem_op.dst);
        use_expr(p, e->as.mem_op.src);
        use_expr(p, e->as.mem_op.len);
        break;
    case WASMICC_CXEXPR_BUILTIN_FP:
        use_expr(p, e->as.fp_op.a);
        use_expr(p, e->as.fp_op.b);
        break;
    case WASMICC_CXEXPR_MAT_TEMP:
        use_expr(p, e->as.mat_temp.expr);
        break;
    case WASMICC_CXEXPR_STMT_EXPR:
        for (i = 0u; i < e->as.stmt_expr.count; ++i) use_stmt(p, e->as.stmt_expr.stmts[i]);
        use_expr(p, e->as.stmt_expr.value);
        break;
    case WASMICC_CXEXPR_BRACED_INIT:
        for (i = 0u; i < e->as.braced_init.elem_count; ++i) use_expr(p, e->as.braced_init.elems[i]);
        break;
    case WASMICC_CXEXPR_INT_LIT:
    case WASMICC_CXEXPR_FLOAT_LIT:
    case WASMICC_CXEXPR_STR_LIT:
    case WASMICC_CXEXPR_SIZEOF_TYPE:
    case WASMICC_CXEXPR_SIZEOF_EXPR:
    case WASMICC_CXEXPR_BUILTIN_TRAP:
    case WASMICC_CXEXPR_RET_SLOT:
    case WASMICC_CXEXPR_DEFERRED:
    case WASMICC_CXEXPR_OVERLOAD_SET:
        break;
    }
}

static void use_stmt(cx_parser *p, const wasmicc_cx_stmt *s)
{
    size_t i;
    if (s == NULL) return;
    switch (s->kind) {
    case WASMICC_CXSTMT_EXPR:
        use_expr(p, s->as.expr_stmt.expr);
        break;
    case WASMICC_CXSTMT_BLOCK:
        for (i = 0u; i < s->as.block.count; ++i) use_stmt(p, s->as.block.stmts[i]);
        break;
    case WASMICC_CXSTMT_VAR_DECL:
        use_expr(p, s->as.var_decl.init);
        break;
    case WASMICC_CXSTMT_IF:
        use_expr(p, s->as.if_stmt.cond);
        use_stmt(p, s->as.if_stmt.then_branch);
        use_stmt(p, s->as.if_stmt.else_branch);
        break;
    case WASMICC_CXSTMT_WHILE:
    case WASMICC_CXSTMT_DO_WHILE:
        use_expr(p, s->as.while_stmt.cond);
        use_stmt(p, s->as.while_stmt.body);
        break;
    case WASMICC_CXSTMT_FOR:
        use_stmt(p, s->as.for_stmt.init);
        use_expr(p, s->as.for_stmt.cond);
        use_expr(p, s->as.for_stmt.step);
        use_stmt(p, s->as.for_stmt.body);
        break;
    case WASMICC_CXSTMT_RETURN:
        use_expr(p, s->as.ret_stmt.expr);
        break;
    case WASMICC_CXSTMT_SWITCH:
        use_expr(p, s->as.switch_stmt.expr);
        use_stmt(p, s->as.switch_stmt.body);
        break;
    case WASMICC_CXSTMT_CASE:
        use_stmt(p, s->as.case_stmt.stmt);
        break;
    case WASMICC_CXSTMT_LABEL:
        use_stmt(p, s->as.label_stmt.stmt);
        break;
    case WASMICC_CXSTMT_EMPTY:
    case WASMICC_CXSTMT_BREAK:
    case WASMICC_CXSTMT_CONTINUE:
    case WASMICC_CXSTMT_GOTO:
        break;
    }
}

/* Declares the functions and static members that this file uses and another file defines. */
static void declare_used_syms(cx_parser *p)
{
    size_t i;
    for (i = 0u; i < p->used_sym_count; ++i) {
        wasmicc_cx_sym *sym = p->used_syms[i];
        wasmicc_cx_decl *d;
        if (sym->is_declared) continue;
        d = (wasmicc_cx_decl *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_decl));
        d->kind = sym->kind == WASMICC_CXSYM_FUNC ? WASMICC_CXDECL_FUNC : WASMICC_CXDECL_GLOBAL_VAR;
        d->sym = sym;
        d->span = sym->span;
        sym->is_extern = 1;
        cx_append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
    }
}

/* Says whether a function or static member that waits for its first use has a definition here. */
static int has_definition(const wasmicc_cx_sym *sym)
{
    const cx_fn_body *b = sym != NULL ? (const cx_fn_body *)sym->fn_body : NULL;
    return b != NULL && (b->has_body || b->done) && !b->is_copy && b->inherited == NULL && !sym->is_deleted;
}

/* Marks every member that rec and its member classes define as used. */
static void use_all_members(cx_parser *p, wasmicc_cx_type *rec, wasmicc_span sp)
{
    const cx_scope *scope;
    size_t i;
    if (!cx_require_class(p, rec, sp) || rec->cls == NULL) return;
    for (i = 0u; i < rec->cls->member_count; ++i) {
        const wasmicc_cx_member *m = &rec->cls->members[i];
        if (m->kind != WASMICC_CXMEM_TEMPLATE && has_definition(m->sym)) use_sym(p, m->sym);
    }
    scope = (const cx_scope *)rec->cls->scope;
    for (i = 0u; scope != NULL && i < scope->tag_count; ++i) {
        wasmicc_cx_type *inner = (wasmicc_cx_type *)scope->tags[i].type;
        if (inner != rec && inner->cls != NULL && inner->unqual_self == NULL && inner->is_complete && !inner->cls->is_lambda) use_all_members(p, inner, sp);
    }
}

/* Keeps what the explicit instantiations of this file ask for. */
static void use_explicit_insts(cx_parser *p)
{
    size_t i;
    for (i = 0u; i < p->explicit_inst_count; ++i) {
        const cx_explicit_inst *e = &p->explicit_insts[i];
        if (e->rec != NULL) {
            use_all_members(p, e->rec, e->span);
            continue;
        }
        use_sym(p, e->sym);
        if (!e->sym->is_declared) {
            cx_error_with(p, e->span, "'%1' has no definition to instantiate", "define it in this file", e->sym->name, NULL, NULL);
        }
    }
}

/* Parses the body of every template function the program refers to, until no more are found. */
void cx_complete_used_fns(cx_parser *p, const wasmicc_cx_tu *tu)
{
    size_t di = 0u, si = 0u;
    use_explicit_insts(p);
    while (di < tu->decl_count || si < p->init_stmt_count) {
        if (di < tu->decl_count) {
            const wasmicc_cx_decl *d = tu->decls[di++];
            use_stmt(p, d->body);
            use_expr(p, d->init);
        } else {
            use_stmt(p, p->init_stmts[si++]);
        }
    }
    declare_used_syms(p);
}

/* Reads the declaration of td for args and defines sym by it, unless it only says "extern". */
static void define_var_inst(
    cx_parser *p, cx_template_def *td, const wasmicc_cx_targ_desc *args, size_t acnt, wasmicc_cx_sym *sym, wasmicc_span sp)
{
    cx_inst_ctx ctx;
    cx_decl_specs ds;
    cx_declarator decl;
    size_t acnt_init;
    wasmicc_cx_expr **init_args;
    cx_init_form form;
    cx_inst_frame frame;
    wasmicc_cx_targ_desc *ded;
    int score, has_init;
    const cx_tmpl_spec *spec = find_spec(p, td, args, acnt, &ded, &score, sp);

    frame.rec = td->enclosing_class;
    frame.name = td->name;
    frame.td = td;
    frame.args = args;
    frame.arg_count = acnt;
    frame.span = sp;
    frame.outer = p->inst;
    cx_inst_enter(p, &ctx, td->def_ns, td->enclosing_class, CXSOFT_NONE);
    if (push_inst_frame(p, &frame)) {
        if (spec != NULL) {
            (void)cx_push_tmpl_scope(p, td, spec->params, spec->param_count, ded, spec->param_count, sp);
        } else {
            (void)cx_push_tmpl_scope(p, td, td->params, td->param_count, args, acnt, sp);
        }
        p->pos = spec != NULL ? spec->decl_start : td->decl_start;
        cx_parse_decl_specs(p, &ds);
        cx_parse_declarator(p, ds.type, 0, &decl);
        if (spec != NULL) {
            p->pos = spec->pat_end;
            p->pending_gt = 0;
        }
        has_init = cx_parse_init_clause(p, &init_args, &acnt_init, &form);
        decl.type = cx_complete_decl_type(p, &ds, decl.type, &init_args, &acnt_init, &form, sp);
        if (decl.type != NULL) sym->type = decl.type;
        cx_set_align(p, sym, &ds);
        sym->is_constexpr = ds.is_constexpr;
        if (ds.is_constexpr && !wasmicc_cx_type_is_ref(sym->type) && !sym->type->is_const) {
            sym->type = wasmicc_cx_type_qual(p->arena, sym->type, 1, 0);
        }
        if (has_init || !ds.is_extern) {
            sym->is_defined = 1;
            sym->is_inline = 1;
            cx_define_global(p, sym, init_args, acnt_init, form, sp);
        }
    }
    (void)cx_inst_leave(p, &ctx);
}

/* Defines the variables made from td while it was only declared. */
void cx_define_waiting_vars(cx_parser *p, cx_template_def *td)
{
    size_t i;
    for (i = 0u; i < td->inst_count; ++i) {
        const cx_tmpl_inst inst = td->insts[i];
        if (inst.func_sym != NULL && !inst.func_sym->is_defined) define_var_inst(p, td, inst.args, inst.arg_count, inst.func_sym, inst.func_sym->span);
    }
}

wasmicc_cx_sym *cx_instantiate_var_template(
    cx_parser *p, cx_template_def *td, const wasmicc_cx_targ_desc *args, size_t acnt, wasmicc_span sp)
{
    const cx_tmpl_inst *known;
    wasmicc_cx_sym *sym;
    wasmicc_cx_mangle_targ *margs;
    size_t fm_cnt = 0u;
    const wasmicc_cx_class_info *home;

    td = cx_tmpl_canon(td);
    if (td == NULL || td->kind != CXTMPL_VAR) return NULL;
    known = find_inst(td, args, acnt);
    if (known != NULL) return known->func_sym;
    home = td->enclosing_class != NULL ? td->enclosing_class->cls : NULL;

    sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
    flatten_mangle_targs(p->arena, args, acnt, &margs, &fm_cnt);
    sym->name = td->name;
    sym->mangled_name = wasmicc_cx_mangle_func_tmpl(
        p->arena, home != NULL ? home->ns_parts : td->ns_parts, home != NULL ? home->ns_count : td->ns_count, td->name, NULL,
        margs, fm_cnt);
    sym->type = wasmicc_cx_type_prim(WASMICC_CX_BOOL);
    sym->kind = WASMICC_CXSYM_GLOBAL;
    sym->span = td->span;
    define_var_inst(p, td, args, acnt, sym, sp);
    add_inst(p, td, args, acnt)->func_sym = sym;
    return sym;
}

/* ---------- Template declarations ---------- */

/* Picks the function template that "template <> fty name<sargs>" specialises, and its arguments. */
static cx_template_def *match_explicit_spec(
    cx_parser *p, cx_template_def *list, const wasmicc_cx_type *fty,
    wasmicc_cx_targ_desc **io_args, size_t *io_cnt, wasmicc_span sp)
{
    cx_template_def *c, *best = NULL;
    wasmicc_cx_targ_desc *best_args = NULL;
    size_t best_cnt = 0u;
    for (c = list; c != NULL; c = c->next_overload) {
        wasmicc_cx_targ_desc *args = NULL;
        size_t cnt = 0u;
        if (!cx_deduce_from_func_type(p, c, *io_args, *io_cnt, fty, &args, &cnt, sp)) continue;
        if (best == NULL || cx_tmpl_compare(p, c, best, fty->param_count) > 0) {
            best = c;
            best_args = args;
            best_cnt = cnt;
        }
    }
    *io_args = best_args;
    *io_cnt = best_cnt;
    return cx_tmpl_canon(best);
}

/* Reports a friend such as "friend T get<>(const Box &)" when no function template gives that function. */
void cx_check_friend_spec(cx_parser *p, const cx_declarator *decl)
{
    cx_template_def *list = decl->qual_ns != NULL ? cx_lookup_template_in(decl->qual_ns->scope, decl->name) : cx_lookup_template(p, decl->name);
    wasmicc_cx_targ_desc *args = NULL;
    size_t cnt = 0u;
    const size_t end = p->pos;
    const int end_gt = p->pending_gt;
    if (list == NULL || list->kind != CXTMPL_FUNC) {
        cx_error_with(p, decl->span, "no function template named '%1' was declared", NULL, decl->name, NULL, NULL);
        return;
    }
    p->pos = decl->targs_at;
    p->pending_gt = 0;
    (void)cx_parse_tmpl_arg_list(p, NULL, &args, &cnt, decl->span);
    p->pos = end;
    p->pending_gt = end_gt;
    if (cx_type_is_dependent(decl->type) || match_explicit_spec(p, list, decl->type, &args, &cnt, decl->span) != NULL) return;
    cx_error_with(p, decl->span, "no function template '%1' matches this friend", NULL, decl->name, NULL, NULL);
}

/* Gives a member function template the body that an explicit specialisation starts here. */
static void define_member_spec(
    cx_parser *p, cx_template_def *td, const cx_declarator *decl,
    const wasmicc_cx_targ_desc *sargs, size_t sacnt, wasmicc_span sp)
{
    wasmicc_cx_sym *sym = cx_declare_func_template(p, td, sargs, sacnt, sp);
    cx_fn_body *b;
    while (cx_match_kw(p, WASMICC_CPPKW_CONST) || cx_match_punct(p, WASMICC_CPPPUNCT_AMP) ||
           cx_match_punct(p, WASMICC_CPPPUNCT_ANDAND)) {}
    if (cx_match_kw(p, WASMICC_CPPKW_NOEXCEPT) && cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
        cx_skip_balanced_parens(p);
    }
    b = sym != NULL ? (cx_fn_body *)sym->fn_body : NULL;
    if (b != NULL && b->is_explicit && cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        cx_error_with(p, decl->span, "'%1' is already defined", NULL, cx_name_with_args(p, td->name, sargs, sacnt), NULL, NULL);
        return;
    }
    if (b == NULL || b->done || b->is_chosen) {
        cx_error_with(p, decl->span, "this specialization comes after '%1' was used", "move it before the first use",
                      cx_name_with_args(p, td->name, sargs, sacnt), NULL, NULL);
        return;
    }
    if (cx_match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) sym->is_deleted = cx_at_kw(p, WASMICC_CPPKW_DELETE);
    if (!cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) return;
    b = (cx_fn_body *)wasmicc_arena_alloc(p->arena, sizeof(cx_fn_body));
    *b = *(const cx_fn_body *)sym->fn_body;
    b->member = (wasmicc_cx_member *)wasmicc_arena_alloc(p->arena, sizeof(wasmicc_cx_member));
    *b->member = *((const cx_fn_body *)sym->fn_body)->member;
    b->member->param_names = decl->param_names;
    b->member->param_count = decl->param_count;
    b->decl = *decl;
    b->scope = p->scope;
    b->has_body = 1;
    b->is_explicit = 1;
    b->body_pos = p->pos;
    sym->fn_body = b;
}

/* Parses "template <> R name<args>(params) { ... }" from sig_start. */
static void parse_explicit_func_spec(cx_parser *p, cx_template_def *list, size_t sig_start, wasmicc_span sp)
{
    size_t end_pos = p->pos, sacnt = 0u, fm_cnt = 0u, qual_end;
    wasmicc_span name_sp;
    int end_pg = p->pending_gt;
    cx_decl_specs ds;
    cx_declarator decl;
    const wasmicc_cx_type *ret_ty;
    wasmicc_cx_targ_desc *sargs = NULL;
    cx_template_def *td;
    wasmicc_cx_sym *sym;
    wasmicc_cx_mangle_targ *margs;
    cx_fn_body *b;
    cx_tmpl_inst *inst;

    p->pos = sig_start;
    p->pending_gt = 0;
    cx_parse_decl_specs(p, &ds);
    ret_ty = ds.type;
    for (;;) {
        if (cx_match_punct(p, WASMICC_CPPPUNCT_AMP)) ret_ty = wasmicc_cx_type_lref(p->arena, ret_ty);
        else if (cx_match_punct(p, WASMICC_CPPPUNCT_ANDAND)) ret_ty = wasmicc_cx_type_rref(p->arena, ret_ty);
        else if (cx_match_punct(p, WASMICC_CPPPUNCT_STAR)) ret_ty = wasmicc_cx_type_ptr(p->arena, ret_ty);
        else break;
    }
    if (cx_at_outside_name(p, &qual_end)) p->pos = qual_end; /* already entered */
    name_sp = cx_peek(p)->span;
    if (cx_match_kw(p, WASMICC_CPPKW_OPERATOR)) (void)cx_parse_operator_name(p);
    else if (cx_peek(p)->kind == WASMICC_TOK_IDENT) cx_advance(p);
    if (cx_at_punct(p, WASMICC_CPPPUNCT_LT)) {
        (void)cx_parse_tmpl_arg_list(p, list->next_overload == NULL ? list : NULL, &sargs, &sacnt, sp);
    }
    cx_parse_declarator(p, ret_ty, 1, &decl);
    td = decl.type != NULL && decl.type->kind == WASMICC_CX_FUNC
        ? match_explicit_spec(p, list, decl.type, &sargs, &sacnt, sp) : NULL;
    if (td == NULL) {
        cx_error_with(p, name_sp, "no function template '%1' matches this specialization", NULL, list->name, NULL, NULL);
        p->pos = end_pos;
        p->pending_gt = end_pg;
        return;
    }
    if (td->enclosing_class != NULL) {
        define_member_spec(p, td, &decl, sargs, sacnt, sp);
        p->pos = end_pos;
        p->pending_gt = end_pg;
        return;
    }
    inst = (cx_tmpl_inst *)find_inst(td, sargs, sacnt);
    b = inst != NULL && inst->func_sym != NULL ? (cx_fn_body *)inst->func_sym->fn_body : NULL;
    if (inst != NULL && !inst->from_spec && b != NULL && (b->done || b->is_chosen)) {
        cx_error_with(p, decl.span, "this specialization comes after '%1' was used", "move it before the first use",
                      cx_name_with_args(p, td->name, sargs, sacnt), NULL, NULL);
        p->pos = end_pos;
        p->pending_gt = end_pg;
        return;
    }
    if (inst == NULL) inst = add_inst(p, td, sargs, sacnt);
    if (inst->func_sym == NULL || !inst->from_spec) {
        inst->func_sym = (wasmicc_cx_sym *)wasmicc_arena_calloc(p->arena, 1u, sizeof(wasmicc_cx_sym));
        inst->from_spec = 1;
    }
    sym = inst->func_sym;
    flatten_mangle_targs(p->arena, sargs, sacnt, &margs, &fm_cnt);
    sym->name = td->name;
    sym->mangled_name = wasmicc_cx_mangle_func_tmpl(
        p->arena, td->ns_parts, td->ns_count, td->name, decl.type, margs, fm_cnt);
    sym->type = decl.type;
    sym->kind = WASMICC_CXSYM_FUNC;
    sym->span = sp;
    sym->is_inline = 1;
    sym->is_static = ds.is_static;
    sym->is_noreturn = ds.attrs.is_noreturn;
    sym->is_constexpr = ds.is_constexpr;
    sym->default_args = decl.default_args;
    sym->default_arg_count = decl.param_count;
    if (cx_match_kw(p, WASMICC_CPPKW_NOEXCEPT) && cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) {
        cx_skip_balanced_parens(p);
    }
    if (cx_match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) sym->is_deleted = cx_at_kw(p, WASMICC_CPPKW_DELETE);
    if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE) && sym->fn_body != NULL) {
        cx_error_with(p, decl.span, "'%1' is already defined", NULL, cx_name_with_args(p, td->name, sargs, sacnt), NULL, NULL);
    } else if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        b = cx_new_fn_body(p);
        b->sym = sym;
        b->scope = p->scope;
        b->ns = p->cur_ns;
        b->decl = decl;
        b->is_auto = ds.is_auto && !decl.has_trailing_ret;
        b->is_decltype_auto = ds.is_decltype_auto;
        b->has_body = 1;
        b->body_pos = p->pos;
        b->args = sargs;
        b->arg_count = sacnt;
        b->span = sp;
        sym->fn_body = b;
        cx_complete_fn(p, sym);
    }
    p->pos = end_pos;
    p->pending_gt = end_pg;
}

static void skip_until_semi_or_brace_top(cx_parser *p, int stop_at_lbrace, size_t *out_semi_or_brace)
{
    int pdepth = 0;
    while (!cx_at_eof(p)) {
        if (pdepth == 0) {
            if (cx_at_punct(p, WASMICC_CPPPUNCT_SEMI)) {
                *out_semi_or_brace = p->pos;
                cx_advance(p);
                return;
            }
            if (stop_at_lbrace && cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                size_t bs = 0u, be = 0u;
                *out_semi_or_brace = p->pos;
                cx_skip_braced_range(p, &bs, &be);
                return;
            }
        }
        if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN) || cx_at_punct(p, WASMICC_CPPPUNCT_LBRACKET)) pdepth++;
        else if (cx_at_punct(p, WASMICC_CPPPUNCT_RPAREN) || cx_at_punct(p, WASMICC_CPPPUNCT_RBRACKET)) {
            if (pdepth > 0) pdepth--;
        }
        cx_advance(p);
    }
    *out_semi_or_brace = p->pos;
}

/* The name a class is declared with, without template arguments. */
const char *cx_class_short_name(const wasmicc_cx_type *rec)
{
    if (rec->tmpl_def != NULL) return ((const cx_template_def *)rec->tmpl_def)->name;
    return rec->tag != NULL ? rec->tag : "";
}

/* Moves past a constructor template; returns the position of its body or closing ';'. */
static size_t skip_ctor_template(cx_parser *p)
{
    size_t stop;
    while (!cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_COLON) &&
           !cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE) && !cx_at_punct(p, WASMICC_CPPPUNCT_SEMI)) {
        if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) cx_skip_balanced_parens(p);
        else cx_advance(p);
    }
    if (cx_at_punct(p, WASMICC_CPPPUNCT_SEMI)) {
        stop = p->pos;
        cx_advance(p);
    } else {
        wasmicc_cx_member m;
        memset(&m, 0, sizeof(m));
        cx_parse_member_body_range(p, &m);
        stop = m.body_start;
    }
    return stop;
}

/* Parses template <...> friend class X; and returns 0 when a function follows instead. */
static int parse_friend_class_template(
    cx_parser *p, wasmicc_cx_class_info *ci, cx_tparam *params, size_t pcnt, wasmicc_span sp)
{
    cx_template_def *td;
    const char *tag;
    int is_struct = cx_at_kw(p, WASMICC_CPPKW_STRUCT);
    if (!is_struct && !cx_at_kw(p, WASMICC_CPPKW_CLASS)) return 0;
    if (cx_peek_n(p, 1u)->kind != WASMICC_TOK_IDENT || cx_peek_n(p, 2u)->kind != WASMICC_TOK_PUNCT ||
        cx_peek_n(p, 2u)->subkind != WASMICC_CPPPUNCT_SEMI) {
        return 0;
    }
    cx_advance(p);
    tag = cx_advance(p)->text;
    cx_advance(p);
    td = cx_lookup_template(p, tag);
    if (td == NULL) {
        cx_scope *saved = p->scope;
        td = (cx_template_def *)wasmicc_arena_calloc(p->arena, 1u, sizeof(cx_template_def));
        td->kind = CXTMPL_CLASS;
        td->name = tag;
        td->params = params;
        td->param_count = pcnt;
        td->is_struct = is_struct;
        td->def_ns = p->cur_ns;
        td->def_scope = p->cur_ns->scope;
        td->ns_parts = cx_collect_ns_parts(p, p->cur_ns, &td->ns_count);
        td->span = sp;
        p->scope = p->cur_ns->scope;
        cx_insert_template(p, td);
        p->scope = saved;
    }
    if (ci != NULL) cx_add_friend_tmpl(p, ci, cx_tmpl_canon(td));
    return 1;
}

/* Parses a deduction guide such as "pair(T1, T2) -> pair<T1, T2>;"; returns 0 when none is here. */
int cx_parse_guide(cx_parser *p, cx_tparam *params, size_t pcnt)
{
    size_t name = p->pos, end;
    cx_template_def *cls, *td;
    if (p->toks[name].kind == WASMICC_TOK_KEYWORD && p->toks[name].subkind == WASMICC_CPPKW_EXPLICIT) name++;
    if (p->toks[name].kind != WASMICC_TOK_IDENT || p->toks[name + 1u].kind != WASMICC_TOK_PUNCT ||
        p->toks[name + 1u].subkind != WASMICC_CPPPUNCT_LPAREN) {
        return 0;
    }
    cls = cx_tmpl_canon(cx_lookup_template(p, p->toks[name].text));
    if (cls == NULL || cls->kind != CXTMPL_CLASS) return 0;
    end = p->pos;
    p->pos = name + 1u;
    cx_skip_balanced_parens(p);
    if (!cx_at_punct(p, WASMICC_CPPPUNCT_ARROW)) {
        p->pos = end;
        return 0;
    }
    td = (cx_template_def *)wasmicc_arena_calloc(p->arena, 1u, sizeof(cx_template_def));
    td->kind = CXTMPL_FUNC;
    td->name = cls->name;
    td->params = params;
    td->param_count = pcnt;
    td->def_ns = p->cur_ns;
    td->def_scope = p->scope;
    td->decl_start = end;
    td->span = p->toks[name].span;
    td->is_ctor = 1; /* it has no result type before its name */
    td->ns_parts = cx_collect_ns_parts(p, p->cur_ns, &td->ns_count);
    while (!cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_SEMI)) cx_advance(p);
    td->decl_end = p->pos;
    cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after deduction guide", "insert ';'");
    td->next_overload = cls->guides;
    cls->guides = td;
    return 1;
}

/* Keeps a definition of a class template's member for every class made from that template. */
static void add_oom(cx_parser *p, cx_template_def *td, const cx_tmpl_oom *oom, wasmicc_span sp)
{
    size_t i;
    if (td->oom_count == td->oom_cap) {
        size_t nc = td->oom_cap == 0u ? 4u : td->oom_cap * 2u;
        cx_tmpl_oom *no = (cx_tmpl_oom *)wasmicc_arena_alloc(p->arena, nc * sizeof(cx_tmpl_oom));
        if (td->oom_count > 0u) memcpy(no, td->ooms, td->oom_count * sizeof(cx_tmpl_oom));
        td->ooms = no;
        td->oom_cap = nc;
    }
    td->ooms[td->oom_count++] = *oom;
    for (i = 0u; i < td->inst_count; ++i) instantiate_oom(p, td, oom, i, sp);
}

/* Handles a name whose qualifier uses the parameters, as Box<T>::f does; 0 when it does not. */
static int parse_oom(
    cx_parser *p, size_t name_start, size_t name_end, size_t decl_start,
    cx_tparam *params, size_t pcnt, wasmicc_span sp)
{
    cx_tmpl_oom oom;
    cx_template_def *td;
    size_t end_pos = p->pos;
    int end_pg = p->pending_gt;
    memset(&oom, 0, sizeof(oom));
    td = cx_find_qualifier_template(p, name_start, name_end, params, pcnt,
                                    pcnt == 0u && p->in_outside == CXOUT_NONE, &oom.pat_start, &oom.pat_end);
    if (td == NULL) return 0;
    oom.params = params;
    oom.param_count = pcnt;
    oom.decl_start = decl_start;
    oom.scope = p->scope != p->cur_ns->scope ? p->scope : NULL;
    add_oom(p, td, &oom, sp);
    p->pos = end_pos;
    p->pending_gt = end_pg;
    return 1;
}

/* Attaches the outside definition td to the member template it belongs to. */
static void define_member_template(cx_parser *p, cx_template_def *td, wasmicc_span sp)
{
    cx_template_def *holder = cx_outside_holder(td->enclosing_class, td->name, td->is_ctor);
    if (holder == NULL && td->kind == CXTMPL_VAR) {
        holder = cx_lookup_template_in_scope_rec((cx_scope *)td->enclosing_class->cls->scope, td->name, 0);
    }
    if (holder == NULL || holder->kind != td->kind) {
        cx_error_always(p, sp, "the class declares no member template of this name", NULL);
        return;
    }
    if (td->kind == CXTMPL_VAR) {
        holder->params = td->params;
        holder->def_scope = td->def_scope;
        holder->decl_start = td->decl_start;
        holder->decl_end = td->decl_end;
        holder->has_body = 1;
        return;
    }
    td->is_outside = 1;
    td->outside = holder->outside;
    holder->outside = td;
}

/* Gives the place of the name that the variable declarator from start to end declares, as in "T (*f)(int)", else 0. */
static size_t variable_name_at(const cx_parser *p, size_t start, size_t end)
{
    size_t k, inner = 0u;
    int depth = 0;
    for (k = end; k > start; --k) {
        const wasmicc_tok *t = &p->toks[k - 1u];
        if (t->kind == WASMICC_TOK_PUNCT && (t->subkind == WASMICC_CPPPUNCT_RBRACKET || t->subkind == WASMICC_CPPPUNCT_RPAREN)) {
            depth++;
            inner = k - 1u;
        } else if (t->kind == WASMICC_TOK_PUNCT && t->subkind == WASMICC_CPPPUNCT_LBRACKET) {
            depth--;
        } else if (t->kind == WASMICC_TOK_PUNCT && t->subkind == WASMICC_CPPPUNCT_LPAREN) {
            depth--;
            if (depth == 0 && p->toks[k].kind == WASMICC_TOK_PUNCT &&
                (p->toks[k].subkind == WASMICC_CPPPUNCT_STAR || p->toks[k].subkind == WASMICC_CPPPUNCT_AMP)) {
                return variable_name_at(p, k, inner);
            }
        } else if (depth == 0) {
            return t->kind == WASMICC_TOK_IDENT ? k - 1u : 0u;
        }
    }
    return 0u;
}

/* Gives the place of the name in "T name<args>", which ends before end, else 0. */
static size_t specialised_name_at(const cx_parser *p, size_t start, size_t end)
{
    size_t k, after;
    for (k = start; k + 1u < end; ++k) {
        if (p->toks[k].kind != WASMICC_TOK_IDENT || !cx_punct_at(p, k + 1u, WASMICC_CPPPUNCT_LT) ||
            !cx_skip_tmpl_angle_pos(p, k + 1u, &after)) continue;
        if (after == end) return k;
        k = after - 1u;
    }
    return 0u;
}

/* Reads the arguments of a specialisation without parameters, and compares it with what came before; 0 when it adds nothing. */
static int settle_full_spec(cx_parser *p, cx_template_def *primary, cx_tmpl_spec *spec, wasmicc_span sp)
{
    const size_t end = p->pos;
    const int end_gt = p->pending_gt;
    const cx_tmpl_inst *inst;
    size_t i;
    int ok;
    p->pos = spec->pat_start;
    p->pending_gt = 0;
    ok = cx_parse_tmpl_arg_list(p, primary, &spec->args, &spec->arg_count, sp);
    p->pos = end;
    p->pending_gt = end_gt;
    if (!ok) return 0;
    for (i = 0u; i < primary->spec_count; ++i) {
        cx_tmpl_spec *old = &primary->specs[i];
        if (!old->is_explicit_full || !cx_targs_equal(old->args, old->arg_count, spec->args, spec->arg_count)) continue;
        if (!spec->has_body) return 0;
        if (!old->has_body) {
            *old = *spec;
        } else {
            cx_error_with(p, sp, "'%1' is already defined", NULL,
                          format_tmpl_display_tag(p->arena, primary->name, spec->args, spec->arg_count), NULL, NULL);
        }
        return 0;
    }
    inst = find_inst(primary, spec->args, spec->arg_count);
    if (inst == NULL || (inst->cls_type != NULL ? inst->cls_type->cls->is_pending : inst->func_sym == NULL)) return 1;
    cx_error_with(p, sp, "this specialization comes after '%1' was used", "move it before the first use",
                  format_tmpl_display_tag(p->arena, primary->name, spec->args, spec->arg_count), NULL, NULL);
    return 0;
}

static void add_spec(cx_parser *p, cx_template_def *primary, cx_tmpl_spec *spec, wasmicc_span sp)
{
    size_t i;
    for (i = 0u; i < spec->param_count; ++i) {
        if (!spec->params[i].has_default) continue;
        cx_error_always(p, spec->params[i].span, "a partial specialization cannot have default template arguments", "remove the default");
        break;
    }
    if (spec->is_explicit_full && !settle_full_spec(p, primary, spec, sp)) return;
    if (primary->spec_count == primary->spec_cap) {
        size_t nc = primary->spec_cap == 0u ? 4u : primary->spec_cap * 2u;
        cx_tmpl_spec *ns = (cx_tmpl_spec *)wasmicc_arena_alloc(p->arena, nc * sizeof(cx_tmpl_spec));
        if (primary->spec_count > 0u) memcpy(ns, primary->specs, primary->spec_count * sizeof(cx_tmpl_spec));
        primary->specs = ns;
        primary->spec_cap = nc;
    }
    primary->specs[primary->spec_count++] = *spec;
}

/* Keeps the variable template specialisation that starts at start and whose name is at name. */
static void add_variable_spec(cx_parser *p, cx_tparam *params, size_t pcnt, size_t start, size_t name)
{
    cx_template_def *primary = cx_tmpl_canon(cx_lookup_template(p, p->toks[name].text));
    cx_tmpl_spec spec;
    if (primary == NULL || primary->kind != CXTMPL_VAR) {
        cx_error_with(p, p->toks[name].span, "no variable template named '%1' was declared", NULL, p->toks[name].text, NULL, NULL);
        return;
    }
    memset(&spec, 0, sizeof(spec));
    spec.params = params;
    spec.param_count = pcnt;
    spec.pat_start = name + 1u;
    (void)cx_skip_tmpl_angle_pos(p, spec.pat_start, &spec.pat_end);
    spec.decl_start = start;
    spec.decl_end = p->pos;
    spec.is_explicit_full = pcnt == 0u;
    spec.has_body = 1;
    add_spec(p, primary, &spec, p->toks[name].span);
}

/* Says whether "concept" or "requires" stands here, and is not a name that the program declares. */
static int at_concept(const cx_parser *p, const cx_tparam *params, size_t pcnt)
{
    const wasmicc_tok *t = cx_peek(p);
    size_t i;
    if (t->kind != WASMICC_TOK_IDENT || (strcmp(t->text, "concept") != 0 && strcmp(t->text, "requires") != 0)) return 0;
    for (i = 0u; i < pcnt; ++i) if (params[i].name != NULL && strcmp(params[i].name, t->text) == 0) return 0;
    return cx_lookup_sym(p, t->text) == NULL && cx_lookup_tag(p, t->text) == NULL && cx_lookup_template(p, t->text) == NULL;
}

static void parse_template_decl_in(
    cx_parser *p, wasmicc_cx_tu *tu, size_t *tu_cap,
    wasmicc_cx_type *enclosing_rec, wasmicc_cx_access access)
{
    wasmicc_span sp = cx_advance(p)->span; /* 'template' */
    cx_tparam *params = NULL;
    size_t pcnt = 0u;
    wasmicc_cx_class_info *friend_of = NULL;
    const size_t head_start = p->pos;
    wasmicc_cx_type *outer_rec = NULL; /* the class named in front of the declared name */
    cx_namespace *outer_ns = NULL;
    (void)tu; (void)tu_cap;

    parse_tmpl_param_list(p, &params, &pcnt);
    cx_check_tparam_names(p, params, pcnt, p->pos);
    if (at_concept(p, params, pcnt)) cx_error_unsupported(p, CXFEAT_CONCEPTS, cx_peek(p)->span);

    if (cx_match_kw(p, WASMICC_CPPKW_FRIEND)) {
        friend_of = enclosing_rec != NULL ? enclosing_rec->cls : NULL;
        enclosing_rec = NULL;
        if (parse_friend_class_template(p, friend_of, params, pcnt, sp)) return;
    }

    if (cx_at_kw(p, WASMICC_CPPKW_STRUCT) || cx_at_kw(p, WASMICC_CPPKW_CLASS) || cx_at_kw(p, WASMICC_CPPKW_UNION)) {
        int is_u = cx_at_kw(p, WASMICC_CPPKW_UNION);
        int is_s = cx_at_kw(p, WASMICC_CPPKW_STRUCT);
        const char *tag;
        size_t head_start = p->pos, qual_end;
        wasmicc_span tag_sp;
        size_t spec_start, bs = 0u, be = 0u; /* spec_start: after "struct", where alignas may stand */
        cx_advance(p);
        spec_start = p->pos;
        cx_skip_class_head_attrs(p);
        if (enclosing_rec == NULL && cx_at_outside_name(p, &qual_end)) {
            size_t name_start = p->pos, stop;
            skip_until_semi_or_brace_top(p, 1, &stop);
            (void)cx_match_punct(p, WASMICC_CPPPUNCT_SEMI);
            if (parse_oom(p, name_start, qual_end, head_start, params, pcnt, sp)) return;
            p->pos = name_start;
            if (!cx_enter_qualifier(p, qual_end, &outer_ns, &outer_rec)) return;
            enclosing_rec = outer_rec;
        }
        if (cx_peek(p)->kind != WASMICC_TOK_IDENT) {
            cx_error_at(p, cx_peek(p)->span, "expected the name of the class", NULL);
            return;
        }
        tag_sp = cx_peek(p)->span;
        tag = cx_advance(p)->text;
        if (cx_at_punct(p, WASMICC_CPPPUNCT_LT)) {
            cx_template_def *primary = cx_tmpl_canon(cx_lookup_template(p, tag));
            const wasmicc_span name_sp = p->toks[p->pos - 1u].span;
            size_t pat_start = p->pos;
            size_t pat_end = 0u;
            size_t after_gt = 0u;
            cx_tmpl_spec spec;
            memset(&spec, 0, sizeof(spec));
            if (cx_skip_tmpl_angle_pos(p, pat_start, &after_gt)) {
                pat_end = after_gt;
                p->pos = after_gt;
            }
            spec.params = params;
            spec.param_count = pcnt;
            spec.pat_start = pat_start;
            spec.pat_end = pat_end;
            spec.is_explicit_full = (pcnt == 0u);
            spec.decl_start = spec_start;
            while (!cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE) && !cx_at_punct(p, WASMICC_CPPPUNCT_SEMI)) {
                cx_advance(p);
            }
            if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                cx_skip_braced_range(p, &bs, &be);
                spec.has_body = 1;
                spec.decl_end = be;
                cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after the class", "insert ';'");
            } else {
                cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
                spec.decl_end = p->pos;
            }
            if (primary != NULL && primary->kind == CXTMPL_CLASS) {
                add_spec(p, primary, &spec, name_sp);
            } else {
                cx_error_with(p, name_sp, "no class template named '%1' was declared", NULL, tag, NULL, NULL);
            }
            return;
        }
        while (!cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE) && !cx_at_punct(p, WASMICC_CPPPUNCT_SEMI)) {
            cx_advance(p);
        }
        if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
            cx_skip_braced_range(p, &bs, &be);
            cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after the class", "insert ';'");
        } else {
            cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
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
            td->ns_parts = cx_collect_ns_parts(p, p->cur_ns, &td->ns_count);
            td->spec_start = spec_start;
            td->spec_end = be;
            td->has_body = (be > bs);
            td->span = sp;
            td->name_span = tag_sp;
            cx_insert_template(p, td);
        }
        return;
    }

    if (cx_match_kw(p, WASMICC_CPPKW_USING)) {
        const char *aname = (cx_peek(p)->kind == WASMICC_TOK_IDENT) ? cx_advance(p)->text : NULL;
        const wasmicc_span name_sp = p->toks[p->pos - 1u].span;
        size_t rhs_start, rhs_end = 0u;
        cx_expect_punct(p, WASMICC_CPPPUNCT_ASSIGN, "expected '=' in alias template", "insert '='");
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
            td->ns_parts = cx_collect_ns_parts(p, p->cur_ns, &td->ns_count);
            td->spec_start = rhs_start;
            td->spec_end = rhs_end;
            td->has_body = 1;
            td->span = sp;
            td->name_span = name_sp;
            cx_insert_template(p, td);
        }
        return;
    }

    if (enclosing_rec == NULL && friend_of == NULL && cx_parse_guide(p, params, pcnt)) return;

    /* Function template OR out-of-class member / static var template definition */
    {
        size_t sig_start = p->pos;
        size_t scan = sig_start;
        int pdepth = 0;
        const char *fn_name = NULL;
        cx_outside_name on;
        int outside = enclosing_rec == NULL && friend_of == NULL && cx_find_outside_name(p, sig_start, &on);
        int is_static_oom = 0, is_ctor;
        size_t first_eq_pos = 0u, var_at, spec_at = 0u;
        size_t stop_pos = 0u, name_at = sig_start;

        if (outside && p->toks[on.end].kind == WASMICC_TOK_IDENT) {
            fn_name = p->toks[on.end].text;
            name_at = on.end;
        }
        while (scan < p->count && p->toks[scan].kind != WASMICC_TOK_EOF) {
            const wasmicc_tok *tk = &p->toks[scan];
            size_t after;
            if (pdepth == 0 && fn_name == NULL && first_eq_pos == 0u && tk->kind == WASMICC_TOK_IDENT &&
                p->toks[scan + 1u].kind == WASMICC_TOK_PUNCT && p->toks[scan + 1u].subkind == WASMICC_CPPPUNCT_LT &&
                cx_skip_tmpl_angle_pos(p, scan + 1u, &after)) {
                scan = after; /* names in template arguments, as in Row<T, size(N)> f() */
                continue;
            }
            if (pdepth == 0) {
                if (tk->kind == WASMICC_TOK_KEYWORD && tk->subkind == WASMICC_CPPKW_OPERATOR &&
                    fn_name == NULL && first_eq_pos == 0u) {
                    size_t sp_pos = p->pos;
                    int sp_pg = p->pending_gt;
                    p->pos = scan + 1u;
                    p->pending_gt = 0;
                    fn_name = cx_parse_operator_name(p);
                    name_at = scan;
                    scan = p->pos;
                    if (pcnt > 0u && !outside) {
                        cx_check_operator_template(p, fn_name, name_at, scan, enclosing_rec != NULL);
                    }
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
                    if (fn_name == NULL && first_eq_pos == 0u && scan > sig_start &&
                        (p->toks[scan - 1u].kind == WASMICC_TOK_IDENT ||
                         specialised_name_at(p, sig_start, scan) > 0u)) {
                        first_eq_pos = scan; /* a variable, as in T x{}; */
                        is_static_oom = 1;
                    }
                    break;
                }
                if (tk->kind == WASMICC_TOK_PUNCT && tk->subkind == WASMICC_CPPPUNCT_LPAREN && fn_name == NULL &&
                    scan > sig_start && scan + 1u < p->count && p->toks[scan + 1u].kind == WASMICC_TOK_PUNCT &&
                    (p->toks[scan + 1u].subkind == WASMICC_CPPPUNCT_STAR ||
                     p->toks[scan + 1u].subkind == WASMICC_CPPPUNCT_AMP) &&
                    !(p->toks[scan - 1u].kind == WASMICC_TOK_KEYWORD &&
                      p->toks[scan - 1u].subkind == WASMICC_CPPKW_DECLTYPE)) {
                    scan++; /* the name is inside, as in T (*f(int))(T) */
                    continue;
                }
                if (tk->kind == WASMICC_TOK_PUNCT && tk->subkind == WASMICC_CPPPUNCT_LPAREN &&
                    fn_name == NULL && first_eq_pos == 0u && scan > sig_start) {
                    if (p->toks[scan - 1u].kind == WASMICC_TOK_IDENT) {
                        fn_name = p->toks[scan - 1u].text;
                        name_at = scan - 1u;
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
                                        name_at = back - 1u;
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

        for (scan = sig_start; scan < name_at; ++scan) {
            if (p->toks[scan].kind != WASMICC_TOK_KEYWORD || p->toks[scan].subkind != WASMICC_CPPKW_VIRTUAL) continue;
            cx_error_always(p, p->toks[scan].span, "a function template cannot be virtual", "remove 'virtual'");
        }
        is_ctor = outside ? on.is_ctor
            : enclosing_rec != NULL && fn_name != NULL && strcmp(fn_name, cx_class_short_name(enclosing_rec)) == 0;
        if (is_ctor) stop_pos = skip_ctor_template(p);
        else skip_until_semi_or_brace_top(p, !is_static_oom, &stop_pos);

        if (outside) {
            size_t end_pos = p->pos;
            int end_pg = p->pending_gt, ok;
            if (parse_oom(p, on.start, on.end, sig_start, params, pcnt, sp)) return;
            p->pos = on.start;
            ok = cx_enter_qualifier(p, on.end, &outer_ns, &outer_rec);
            p->pos = end_pos;
            p->pending_gt = end_pg;
            if (!ok) return;
            enclosing_rec = outer_rec;
            if (!on.is_fn) {
                first_eq_pos = on.end + 1u;
                fn_name = NULL;
                if (cx_punct_at(p, on.end + 1u, WASMICC_CPPPUNCT_LT)) spec_at = on.end;
            }
        }
        if (fn_name == NULL && first_eq_pos == 0u && stop_pos > sig_start &&
            p->toks[stop_pos].kind == WASMICC_TOK_PUNCT && p->toks[stop_pos].subkind == WASMICC_CPPPUNCT_SEMI) {
            first_eq_pos = stop_pos; /* a variable without an initialiser */
        }

        if (spec_at == 0u && fn_name == NULL && first_eq_pos > sig_start) {
            spec_at = specialised_name_at(p, sig_start, first_eq_pos);
        }
        if (spec_at > 0u) {
            add_variable_spec(p, params, pcnt, sig_start, spec_at);
            return;
        }
        var_at = fn_name == NULL && first_eq_pos > sig_start ? variable_name_at(p, sig_start, first_eq_pos) : 0u;
        if (var_at > 0u) {
            cx_template_def *vtd = (cx_template_def *)wasmicc_arena_calloc(p->arena, 1u, sizeof(cx_template_def));
            vtd->kind = CXTMPL_VAR;
            vtd->name = p->toks[var_at].text;
            vtd->params = params;
            vtd->param_count = pcnt;
            vtd->def_ns = p->cur_ns;
            vtd->def_scope = p->scope;
            vtd->enclosing_class = enclosing_rec;
            vtd->ns_parts = cx_collect_ns_parts(p, p->cur_ns, &vtd->ns_count);
            vtd->decl_start = sig_start;
            vtd->decl_end = p->pos;
            vtd->spec_start = first_eq_pos + 1u;
            vtd->spec_end = stop_pos;
            vtd->has_body = first_eq_pos < stop_pos;
            vtd->span = sp;
            vtd->name_span = p->toks[var_at].span;
            if (outer_rec != NULL) {
                define_member_template(p, vtd, sp);
                return;
            }
            cx_insert_template(p, vtd);
            return;
        }

        if (fn_name == NULL) {
            cx_error_always(p, sp, "this template declares nothing that can be used", NULL);
            return;
        }

        if (pcnt == 0u) {
            cx_template_def *ftd = enclosing_rec != NULL && enclosing_rec->cls != NULL && enclosing_rec->cls->scope != NULL
                ? cx_lookup_template_in_scope_rec((cx_scope *)enclosing_rec->cls->scope, fn_name, 0)
                : cx_lookup_template(p, fn_name);
            if (ftd != NULL && ftd->kind == CXTMPL_FUNC) {
                parse_explicit_func_spec(p, ftd, sig_start, sp);
                return;
            }
        }

        if (pcnt == 0u) {
            cx_error_with(p, p->toks[name_at].span, "no function template named '%1' was declared", NULL, fn_name, NULL, NULL);
            return;
        }
        {
            cx_template_def *td = (cx_template_def *)wasmicc_arena_calloc(p->arena, 1u, sizeof(cx_template_def));
            td->kind = CXTMPL_FUNC;
            td->name = fn_name;
            td->params = params;
            td->param_count = pcnt;
            td->def_ns = p->cur_ns;
            td->def_scope = p->scope;
            td->enclosing_class = enclosing_rec;
            td->ns_parts = cx_collect_ns_parts(p, p->cur_ns, &td->ns_count);
            td->decl_start = sig_start;
            td->decl_end = p->pos;
            td->has_body = (stop_pos > sig_start && stop_pos < p->count &&
                            p->toks[stop_pos].kind == WASMICC_TOK_PUNCT &&
                            p->toks[stop_pos].subkind == WASMICC_CPPPUNCT_LBRACE);
            td->span = sp;
            td->name_span = p->toks[name_at].span;
            td->head_start = head_start;
            td->body_at = stop_pos;
            td->is_ctor = is_ctor;
            for (scan = sig_start; is_ctor && scan < sig_start + 2u; ++scan) { /* it may follow "explicit" */
                if (p->toks[scan].kind == WASMICC_TOK_KEYWORD && p->toks[scan].subkind == WASMICC_CPPKW_CONSTEXPR) {
                    td->is_constexpr = 1;
                }
            }
            if (outer_rec != NULL) {
                define_member_template(p, td, sp);
                return;
            }
            if (friend_of != NULL) {
                cx_add_friend_name(p, friend_of, fn_name);
                if (td->has_body) cx_add_friend_tmpl(p, friend_of, td);
                return;
            }
            if (!is_ctor) cx_insert_template(p, td);
            if (enclosing_rec != NULL && enclosing_rec->cls != NULL) {
                wasmicc_cx_member *cm = cx_add_class_member(p, enclosing_rec->cls);
                if (is_ctor) enclosing_rec->cls->has_user_ctor = 1;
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

static void parse_template_decl_ex(
    cx_parser *p, wasmicc_cx_tu *tu, size_t *tu_cap,
    wasmicc_cx_type *enclosing_rec, wasmicc_cx_access access)
{
    cx_place place;
    cx_save_place(p, &place);
    parse_template_decl_in(p, tu, tu_cap, enclosing_rec, access);
    cx_restore_place(p, &place);
}

/* The member of rec that an explicit instantiation declares, or NULL. */
static wasmicc_cx_sym *find_declared_member(cx_parser *p, wasmicc_cx_type *rec, const cx_declarator *decl, int is_const, int rq, wasmicc_span sp)
{
    size_t i;
    if (!cx_require_class(p, rec, sp)) return NULL;
    for (i = 0u; i < rec->cls->member_count; ++i) {
        const wasmicc_cx_member *m = &rec->cls->members[i];
        if (m->name == NULL || strcmp(m->name, decl->name) != 0) continue;
        if (m->kind == WASMICC_CXMEM_STATIC_VAR && decl->type->kind != WASMICC_CX_FUNC) return m->sym;
        if (m->kind == WASMICC_CXMEM_METHOD && m->is_const_method == is_const && m->ref_qual == rq &&
            wasmicc_cx_type_equal_unqual(m->type, decl->type)) return m->sym;
    }
    return NULL;
}

/* Finds what "R name<args>(params)", "T name<args>" or a member named like that stands for, or NULL. */
static wasmicc_cx_sym *find_explicit_target(cx_parser *p, const cx_declarator *decl, int is_const, int rq, wasmicc_span sp)
{
    wasmicc_cx_targ_desc *args = NULL;
    size_t cnt = 0u;
    cx_template_def *list = decl->qual_rec != NULL
        ? cx_lookup_template_in_scope_rec((cx_scope *)decl->qual_rec->cls->scope, decl->name, 0)
        : decl->qual_ns != NULL ? cx_lookup_template_in(decl->qual_ns->scope, decl->name) : cx_lookup_template(p, decl->name);
    if (list == NULL) {
        return decl->qual_rec != NULL && decl->qual_rec->tmpl_def != NULL && decl->targs_at == 0u
            ? find_declared_member(p, decl->qual_rec, decl, is_const, rq, sp) : NULL;
    }
    if (decl->targs_at != 0u) {
        const size_t end = p->pos;
        const int end_gt = p->pending_gt;
        p->pos = decl->targs_at;
        p->pending_gt = 0;
        (void)cx_parse_tmpl_arg_list(p, list->next_overload == NULL ? list : NULL, &args, &cnt, sp);
        p->pos = end;
        p->pending_gt = end_gt;
    }
    if (list->kind == CXTMPL_VAR && decl->targs_at != 0u) return cx_instantiate_var_template(p, list, args, cnt, sp);
    if (list->kind != CXTMPL_FUNC || decl->type->kind != WASMICC_CX_FUNC) return NULL;
    list = match_explicit_spec(p, list, decl->type, &args, &cnt, sp);
    return list != NULL ? cx_declare_func_template(p, list, args, cnt, sp) : NULL;
}

/* Finds the constructor that a constructor template of rec gives for the type of decl, or NULL. */
static wasmicc_cx_sym *find_ctor_template(cx_parser *p, const wasmicc_cx_type *rec, const cx_declarator *decl, wasmicc_span sp)
{
    size_t i;
    if (decl->type == NULL || rec->cls == NULL) return NULL;
    for (i = 0u; i < rec->cls->member_count; ++i) {
        cx_template_def *td = (cx_template_def *)rec->cls->members[i].tmpl_def;
        wasmicc_cx_targ_desc *args = NULL;
        size_t cnt = 0u;
        if (rec->cls->members[i].kind != WASMICC_CXMEM_TEMPLATE || td == NULL || !td->is_ctor) continue;
        td = match_explicit_spec(p, td, decl->type, &args, &cnt, sp);
        if (td != NULL) return cx_declare_func_template(p, td, args, cnt, sp);
    }
    return NULL;
}

/* Keeps what an explicit instantiation asks for; a second one of the same is an error. */
static void add_explicit_inst(cx_parser *p, const cx_explicit_inst *e)
{
    size_t i;
    for (i = 0u; i < p->explicit_inst_count; ++i) {
        const cx_explicit_inst *old = &p->explicit_insts[i];
        if (old->rec != e->rec || old->sym != e->sym) continue;
        cx_error_with(p, e->span, "'%1' is already instantiated", "remove this line", e->rec != NULL ? cx_type_text(p, e->rec) : e->sym->name, NULL, NULL);
        return;
    }
    p->explicit_insts = (cx_explicit_inst *)wasmicc_arena_grow(
        p->arena, p->explicit_insts, p->explicit_inst_count, &p->explicit_inst_cap, sizeof(*e), 4u);
    p->explicit_insts[p->explicit_inst_count++] = *e;
}

/* Parses "template class Box<int>;", "template int twice<int>(int);" and the same after "extern", which asks for nothing. */
static void parse_explicit_inst(cx_parser *p, int is_extern)
{
    cx_explicit_inst e;
    cx_declarator decl;
    wasmicc_cx_type *home;
    memset(&e, 0, sizeof(e));
    e.span = cx_peek(p)->span;
    p->holds_access = 1; /* it may name private types */
    if (cx_match_kw(p, WASMICC_CPPKW_STRUCT) || cx_match_kw(p, WASMICC_CPPKW_CLASS) || cx_match_kw(p, WASMICC_CPPKW_UNION)) {
        const wasmicc_cx_type *ty;
        cx_skip_class_head_attrs(p);
        e.span = cx_peek(p)->span;
        ty = cx_parse_typename(p);
        if (ty != NULL && ty->unqual_self != NULL) ty = ty->unqual_self;
        if (ty != NULL && ty->cls != NULL && ty->tmpl_def != NULL) e.rec = (wasmicc_cx_type *)ty;
        else if (p->panic == 0) cx_error_at(p, e.span, "this names no class template with its arguments", NULL);
    } else if (cx_find_special_outside(p, &home, &decl, &e.sym)) {
        if (e.sym == NULL) e.sym = find_ctor_template(p, home, &decl, decl.span);
        if (e.sym == NULL) cx_error_types(p, decl.span, "'%1' declares no such function", NULL, home, NULL);
        e.span = decl.span;
    } else {
        cx_decl_specs ds;
        cx_place place;
        int is_const = 0, rq;
        cx_save_place(p, &place);
        cx_parse_decl_specs(p, &ds);
        p->names_friend = 1;
        (void)cx_parse_declarator(p, ds.type, 0, &decl);
        p->names_friend = 0;
        rq = decl.ref_qual;
        if (decl.type != NULL && decl.type->kind == WASMICC_CX_FUNC) {
            if (decl.type->is_const) {
                is_const = 1;
                decl.type = wasmicc_cx_type_unqual(p->arena, decl.type);
            }
            for (;;) {
                if (cx_match_kw(p, WASMICC_CPPKW_CONST)) is_const = 1;
                else if (cx_match_punct(p, WASMICC_CPPPUNCT_ANDAND)) rq = 2;
                else if (cx_match_punct(p, WASMICC_CPPPUNCT_AMP)) rq = 1;
                else if (cx_match_kw(p, WASMICC_CPPKW_NOEXCEPT)) {
                    if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) cx_skip_balanced_parens(p);
                } else break;
            }
        }
        if (decl.name != NULL && decl.type != NULL) {
            e.span = decl.span;
            e.sym = find_explicit_target(p, &decl, is_const, rq, decl.span);
            if (e.sym == NULL) cx_error_with(p, decl.span, "no template named '%1' matches this instantiation", NULL, decl.name, NULL, NULL);
            else if (e.sym->kind == WASMICC_CXSYM_GLOBAL && !ds.is_auto && !cx_check_variable_type(p, e.sym->type, &decl)) e.sym = NULL;
        } else {
            cx_error_at(p, e.span, "expected a class, function or variable to instantiate", NULL);
        }
        cx_restore_place(p, &place);
    }
    cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';' after the instantiation", "insert ';'");
    p->holds_access = 0;
    p->held = NULL;
    if (!is_extern && (e.rec != NULL || e.sym != NULL)) add_explicit_inst(p, &e);
}

void cx_parse_template_decl(cx_parser *p, wasmicc_cx_tu *tu, size_t *tu_cap)
{
    const int is_extern = cx_match_kw(p, WASMICC_CPPKW_EXTERN);
    if (is_extern || !cx_punct_at(p, p->pos + 1u, WASMICC_CPPPUNCT_LT)) {
        cx_advance(p); /* 'template' */
        parse_explicit_inst(p, is_extern);
        return;
    }
    parse_template_decl_ex(p, tu, tu_cap, NULL, WASMICC_CXACC_PUBLIC);
}

void cx_parse_template_in_class(cx_parser *p, wasmicc_cx_type *rec, wasmicc_cx_access access)
{
    parse_template_decl_ex(p, p->cur_tu, p->cur_tu_cap, rec, access);
}

const wasmicc_cx_type *cx_deduce_auto_type(
    cx_parser *p, const cx_decl_specs *ds, const wasmicc_cx_type *decl_ty, const wasmicc_cx_expr *init)
{
    const wasmicc_cx_type *it = (init != NULL && init->type != NULL)
        ? init->type : wasmicc_cx_type_prim(WASMICC_CX_INT);
    if (ds->is_decltype_auto) {
        return init != NULL ? cx_decltype_of(p, init) : it;
    }
    if (decl_ty != NULL && decl_ty->kind == WASMICC_CX_RREF) {
        const wasmicc_cx_type *pt = wasmicc_cx_type_strip_ref(it);
        if (ds->auto_const || ds->auto_vol) {
            pt = wasmicc_cx_type_qual(p->arena, pt, ds->auto_const, ds->auto_vol);
        }
        return cx_is_lvalue_expr(init) ? wasmicc_cx_type_lref(p->arena, pt) : wasmicc_cx_type_rref(p->arena, pt);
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

