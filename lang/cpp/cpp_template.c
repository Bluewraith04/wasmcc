/* Template declarations, argument deduction, specialisation and instantiation. */
#include "cpp_internal.h"
#include "cpp_mangle.h"

#include <string.h>

int cx_skip_tmpl_angle_pos(const cx_parser *p, size_t start_lt, size_t *out_after)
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

static int cx_is_dependent_tmpl_ctx(const cx_parser *p)
{
    size_t k;
    for (k = 0u; k < (p->scope != NULL ? p->scope->template_count : 0u); ++k) {
        if (p->scope->templates[k]->has_body == -1) return 1;
    }
    return 0;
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
    while (!cx_at_eof(p)) {
        if (p->pending_gt) {
            if (pdepth == 0 && adepth == 0) break;
            p->pending_gt = 0;
            if (adepth > 0) adepth--;
            continue;
        }
        {
            const wasmicc_tok *t = cx_peek(p);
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
                            cx_advance(p);
                            p->pending_gt = 1;
                            p->pending_gt_span = t->span;
                            break;
                        }
                        adepth -= 2;
                    }
                }
            }
            cx_advance(p);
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
    cx_expect_punct(p, WASMICC_CPPPUNCT_LT, "expected '<' in template parameter list", "insert '<'");
    if (cx_match_tmpl_gt(p)) return;
    cx_push_scope(p);
    while (!cx_at_eof(p) && !cx_at_tmpl_gt(p)) {
        cx_tparam tp;
        wasmicc_span psp = cx_peek(p)->span;
        memset(&tp, 0, sizeof(tp));
        if (cx_match_kw(p, WASMICC_CPPKW_TEMPLATE)) {
            size_t sub_cnt = 1u;
            int ad = 1;
            tp.kind = CXTP_TMPL;
            cx_expect_punct(p, WASMICC_CPPPUNCT_LT, "expected '<'", "insert '<'");
            while (!cx_at_eof(p) && ad > 0) {
                if (cx_at_punct(p, WASMICC_CPPPUNCT_LT)) { ad++; cx_advance(p); }
                else if (cx_at_punct(p, WASMICC_CPPPUNCT_GT)) { ad--; cx_advance(p); }
                else if (cx_at_punct(p, WASMICC_CPPPUNCT_RSHIFT)) {
                    if (ad <= 2) { cx_advance(p); break; }
                    ad -= 2; cx_advance(p);
                } else {
                    if (ad == 1 && cx_at_punct(p, WASMICC_CPPPUNCT_COMMA)) sub_cnt++;
                    cx_advance(p);
                }
            }
            tp.tmpl_param_count = sub_cnt;
            if (!cx_match_kw(p, WASMICC_CPPKW_CLASS)) cx_match_kw(p, WASMICC_CPPKW_TYPENAME);
            if (cx_match_punct(p, WASMICC_CPPPUNCT_ELLIPSIS)) tp.is_pack = 1;
            if (cx_peek(p)->kind == WASMICC_TOK_IDENT) tp.name = cx_advance(p)->text;
        } else if (cx_match_kw(p, WASMICC_CPPKW_TYPENAME) || cx_match_kw(p, WASMICC_CPPKW_CLASS)) {
            tp.kind = CXTP_TYPE;
            if (cx_match_punct(p, WASMICC_CPPPUNCT_ELLIPSIS)) tp.is_pack = 1;
            if (cx_peek(p)->kind == WASMICC_TOK_IDENT) tp.name = cx_advance(p)->text;
            if (tp.name != NULL) {
                cx_insert_sym(p, tp.name, wasmicc_cx_type_tparam(p->arena, (int)cnt, tp.name),
                           WASMICC_CXSYM_TYPEDEF, psp);
            }
        } else {
            cx_decl_specs ds;
            cx_declarator decl;
            int saved_ita = p->in_tmpl_args;
            tp.kind = CXTP_NONTYPE;
            p->in_tmpl_args++;
            cx_parse_decl_specs(p, &ds);
            if (cx_match_punct(p, WASMICC_CPPPUNCT_ELLIPSIS)) tp.is_pack = 1;
            cx_parse_declarator(p, ds.type, 1, &decl);
            p->in_tmpl_args = saved_ita;
            tp.nontype_ty = decl.type;
            tp.name = decl.name;
        }
        if (cx_match_punct(p, WASMICC_CPPPUNCT_ASSIGN)) {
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
        if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
    }
    cx_pop_scope(p);
    cx_expect_tmpl_gt(p, "expected '>' closing template parameter list", "insert '>'");
    *out_params = arr;
    *out_cnt = cnt;
}

static void bind_single_tparam(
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
    cx_push_scope(p);
    for (i = 0u; i < pcnt && i < acnt; ++i) {
        bind_single_tparam(p, &params[i], &args[i], sp);
    }
    return saved_scope;
}

int cx_parse_tmpl_arg_list(
    cx_parser *p, const cx_template_def *td,
    wasmicc_cx_targ_desc **out_args, size_t *out_cnt, wasmicc_span sp)
{
    wasmicc_cx_targ_desc *args = NULL;
    size_t cnt = 0u, cap = 0u;
    size_t idx = 0u;
    cx_expect_punct(p, WASMICC_CPPPUNCT_LT, "expected '<' for template arguments", "insert '<'");
    if (!cx_at_tmpl_gt(p)) {
        for (;;) {
            wasmicc_cx_targ_desc targ;
            int expect_tmpl = (td != NULL && idx < td->param_count && td->params[idx].kind == CXTP_TMPL);
            int expect_nontype = (td != NULL && idx < td->param_count && td->params[idx].kind == CXTP_NONTYPE);
            memset(&targ, 0, sizeof(targ));
            targ.tparam_idx = -1;

            if (expect_tmpl) {
                if (cx_peek(p)->kind == WASMICC_TOK_IDENT) {
                    const char *tname = cx_advance(p)->text;
                    cx_template_def *arg_td = cx_lookup_template(p, tname);
                    targ.kind = 2;
                    targ.tmpl_def = arg_td;
                    targ.tmpl_name = tname;
                    if (arg_td != NULL && arg_td->has_body == -1) {
                        targ.tparam_idx = (int)(arg_td->spec_start - 1u);
                    }
                } else {
                    cx_error_at(p, cx_peek(p)->span, "expected template name argument", NULL);
                    return 0;
                }
            } else if (expect_nontype || (!cx_is_type_start(p) &&
                                          !(cx_peek(p)->kind == WASMICC_TOK_IDENT &&
                                            cx_lookup_template(p, cx_peek(p)->text) != NULL &&
                                            !(cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                                              cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LT) &&
                                            (cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                                             (cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_COMMA ||
                                              cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_GT ||
                                              cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_RSHIFT))))) {
                wasmicc_cx_expr *ce;
                int64_t val = 0;
                p->in_tmpl_args++;
                ce = cx_parse_cond(p);
                p->in_tmpl_args--;
                targ.kind = 1;
                targ.val_ty = (td != NULL && idx < td->param_count && td->params[idx].nontype_ty != NULL)
                    ? td->params[idx].nontype_ty : (ce->type != NULL ? ce->type : wasmicc_cx_type_prim(WASMICC_CX_INT));
                if (ce->kind == WASMICC_CXEXPR_IDENT && ce->as.ident.sym != NULL &&
                    ce->as.ident.sym->is_tparam_nontype) {
                    targ.tparam_idx = ce->as.ident.sym->tparam_idx;
                } else if (!cx_eval_int(ce, &val) && !cx_is_dependent_tmpl_ctx(p)) {
                    cx_error_always(p, ce->span, "non-type template argument is not a constant expression", NULL);
                }
                targ.val = val;
            } else if (td == NULL && cx_peek(p)->kind == WASMICC_TOK_IDENT &&
                       cx_lookup_template(p, cx_peek(p)->text) != NULL &&
                       !(cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                         cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_LT) &&
                       cx_peek_n(p, 1u)->kind == WASMICC_TOK_PUNCT &&
                       (cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_COMMA ||
                        cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_GT ||
                        cx_peek_n(p, 1u)->subkind == WASMICC_CPPPUNCT_RSHIFT)) {
                const char *tname = cx_advance(p)->text;
                cx_template_def *arg_td = cx_lookup_template(p, tname);
                targ.kind = 2;
                targ.tmpl_def = arg_td;
                targ.tmpl_name = tname;
                if (arg_td != NULL && arg_td->has_body == -1) {
                    targ.tparam_idx = (int)(arg_td->spec_start - 1u);
                }
            } else {
                p->in_tmpl_args++;
                targ.kind = 0;
                targ.type = cx_parse_typename(p);
                p->in_tmpl_args--;
            }

            if (cx_match_punct(p, WASMICC_CPPPUNCT_ELLIPSIS) && p->pack_elem_cursor < 0) {
                /* Pack expansion inside template argument list: Tmpl<Ts...> */
                const char *pk_name = NULL;
                size_t pk_len = 0u, pk_i;
                size_t back = p->pos >= 2u ? p->pos - 2u : 0u;
                while (back > 0u) {
                    if (p->toks[back].kind == WASMICC_TOK_IDENT &&
                        cx_lookup_tpack(p, p->toks[back].text) != NULL) {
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
                if (pk_name != NULL && cx_find_pack_len(p, pk_name, &pk_len)) {
                    const cx_tpack_binding *tb = cx_lookup_tpack(p, pk_name);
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
                        if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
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
            if (!cx_match_punct(p, WASMICC_CPPPUNCT_COMMA)) break;
        }
    }
    cx_expect_tmpl_gt(p, "expected '>' closing template argument list", "insert '>'");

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
                targ.type = cx_parse_typename(p);
                p->in_tmpl_args--;
            } else if (tp->kind == CXTP_NONTYPE) {
                wasmicc_cx_expr *ce;
                int64_t val = 0;
                p->in_tmpl_args++;
                ce = cx_parse_cond(p);
                p->in_tmpl_args--;
                (void)cx_eval_int(ce, &val);
                targ.kind = 1;
                targ.val = val;
                targ.val_ty = tp->nontype_ty != NULL ? tp->nontype_ty : wasmicc_cx_type_prim(WASMICC_CX_INT);
            } else if (tp->kind == CXTP_TMPL && cx_peek(p)->kind == WASMICC_TOK_IDENT) {
                const char *tname = cx_advance(p)->text;
                targ.kind = 2;
                targ.tmpl_def = cx_lookup_template(p, tname);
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
    cx_push_scope(p);
    for (i = 0u; i < pcnt; ++i) {
        if (exp_args != NULL && i < exp_cnt) {
            bind_single_tparam(p, &params[i], &exp_args[i], sp);
        } else if (params[i].name != NULL) {
            if (params[i].kind == CXTP_TYPE) {
                wasmicc_cx_type *tt = wasmicc_cx_type_tparam(p->arena, (int)i, params[i].name);
                if (tt != NULL) tt->is_pack = params[i].is_pack;
                cx_insert_sym(p, params[i].name, tt, WASMICC_CXSYM_TYPEDEF, sp);
            } else if (params[i].kind == CXTP_NONTYPE) {
                const wasmicc_cx_type *nt = params[i].nontype_ty != NULL
                    ? params[i].nontype_ty : wasmicc_cx_type_prim(WASMICC_CX_INT);
                wasmicc_cx_sym *sym = cx_insert_sym(p, params[i].name, nt, WASMICC_CXSYM_ENUM_CONST, sp);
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
                    cx_insert_template(p, ptd);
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
    if (!cx_parse_tmpl_arg_list(p, primary, &pats, &pat_cnt, sp) || pat_cnt != ccnt) {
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
        cx_error_always(p, sp, "template instantiation depth exceeded", NULL);
        p->pos = saved_pos;
        p->pending_gt = saved_pg;
        return rec;
    }

    p->cur_ns = td->def_ns != NULL ? td->def_ns : p->cur_ns;
    saved_sc = push_tmpl_scope(p, td, use_params, use_pcnt, use_args, use_acnt, sp);
    p->pos = body_start;
    p->pending_gt = 0;
    cx_parse_record_spec_into(p, use_union, use_class, rec);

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
            cx_parse_top_decl(p, p->cur_tu, p->cur_tu_cap);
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

wasmicc_cx_sym *cx_instantiate_func_template(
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
        cx_parse_declarator(p, wasmicc_cx_type_prim(WASMICC_CX_VOID), 1, &decl);
        p->auto_param_types = NULL;
        p->auto_param_count = 0u;
        p->auto_param_cursor = 0u;
        memset(&ds, 0, sizeof(ds));
        ds.type = wasmicc_cx_type_prim(WASMICC_CX_VOID);
        if (cx_match_kw(p, WASMICC_CPPKW_MUTABLE)) {}
        if (cx_match_kw(p, WASMICC_CPPKW_NOEXCEPT)) {
            if (cx_at_punct(p, WASMICC_CPPPUNCT_LPAREN)) cx_skip_balanced_parens(p);
        }
        if (cx_match_punct(p, WASMICC_CPPPUNCT_ARROW)) {
            const wasmicc_cx_type *trt = cx_parse_typename(p);
            if (decl.type != NULL && decl.type->kind == WASMICC_CX_FUNC) {
                decl.type = wasmicc_cx_type_func(
                    p->arena, trt, decl.type->params, decl.type->param_count, decl.type->is_variadic);
                decl.has_trailing_ret = 1;
            }
        }
        ds.is_auto = !decl.has_trailing_ret;
        is_const_m = td->lambda_is_const;
    } else {
        cx_parse_decl_specs(p, &ds);
        cx_parse_declarator(p, ds.type, 0, &decl);
        if (rec != NULL && cx_match_kw(p, WASMICC_CPPKW_CONST)) is_const_m = 1;
        if (rec != NULL) {
            if (cx_match_punct(p, WASMICC_CPPPUNCT_ANDAND)) rq = 2;
            else if (cx_match_punct(p, WASMICC_CPPPUNCT_AMP)) rq = 1;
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

    if (td->is_generic_lambda || cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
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
            cx_push_scope_kind(p, CXSCOPE_FUNC);
            if (sym->is_member_func) {
                wasmicc_cx_sym *ts = cx_insert_sym(p, "this", c_fty->params[0], WASMICC_CXSYM_PARAM, sym->span);
                d->params[0] = ts;
                p->cur_this_sym = ts;
                for (k = 0u; k < decl.param_count; ++k) {
                    const char *pn = decl.param_names != NULL ? decl.param_names[k] : NULL;
                    if (pn == NULL) pn = cx_fmt_temp_name(p, "_arg", p->temp_counter++);
                    d->params[k + 1u] = cx_insert_sym(p, pn, c_fty->params[k + 1u], WASMICC_CXSYM_PARAM, sym->span);
                }
            } else {
                p->cur_this_sym = NULL;
                for (k = 0u; k < decl.param_count; ++k) {
                    const char *pn = decl.param_names != NULL ? decl.param_names[k] : NULL;
                    if (pn == NULL) pn = cx_fmt_temp_name(p, "_arg", p->temp_counter++);
                    d->params[k] = cx_insert_sym(p, pn, c_fty->params[k], WASMICC_CXSYM_PARAM, sym->span);
                }
            }
            if (decl.ppack_name != NULL && decl.ppack_start + decl.ppack_count <= decl.param_count) {
                size_t poff = sym->is_member_func ? 1u : 0u;
                cx_scope_bind_ppack(p, p->scope, decl.ppack_name, &d->params[poff + decl.ppack_start], decl.ppack_count);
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
                d->body = cx_parse_block(p);
                if (ds.is_auto && !decl.has_trailing_ret) {
                    const wasmicc_cx_type *rt = p->deduced_ret_type != NULL
                        ? p->deduced_ret_type : wasmicc_cx_type_prim(WASMICC_CX_VOID);
                    sym->type = wasmicc_cx_type_func(
                        p->arena, rt, c_fty->params, c_fty->param_count, c_fty->is_variadic);
                }
                p->deduce_ret_auto = saved_da;
                p->deduced_ret_type = saved_drt;
            }
            cx_pop_scope(p);
        } else {
            p->cur_func_name = td->name;
            cx_push_scope_kind(p, CXSCOPE_FUNC);
            if (decl.ppack_name != NULL) {
                cx_scope_bind_ppack(p, p->scope, decl.ppack_name, NULL, 0u);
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
                d->body = cx_parse_block(p);
                if (ds.is_auto && !decl.has_trailing_ret) {
                    const wasmicc_cx_type *rt = p->deduced_ret_type != NULL
                        ? p->deduced_ret_type : wasmicc_cx_type_prim(WASMICC_CX_VOID);
                    sym->type = wasmicc_cx_type_func(
                        p->arena, rt, c_fty->params, c_fty->param_count, c_fty->is_variadic);
                }
                p->deduce_ret_auto = saved_da;
                p->deduced_ret_type = saved_drt;
            }
            cx_pop_scope(p);
        }
        if (sym->is_constexpr) sym->constexpr_decl = d;
        if (p->cur_tu != NULL && p->cur_tu_cap != NULL) cx_append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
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

int cx_deduce_func_template(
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
        cx_parse_declarator(p, wasmicc_cx_type_prim(WASMICC_CX_VOID), 1, &decl);
        p->auto_param_types = NULL;
        p->auto_param_count = 0u;
        p->auto_param_cursor = 0u;
    } else {
        cx_parse_decl_specs(p, &ds);
        cx_parse_declarator(p, ds.type, 0, &decl);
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
                if (!unify_cx_type(p, pt, at, raw_args[k] != NULL && cx_is_lvalue_expr(raw_args[k]),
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
                                       raw_args[pk_start + pk_idx] != NULL && cx_is_lvalue_expr(raw_args[pk_start + pk_idx]),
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
                        ded[k].type = cx_parse_typename(p);
                        p->in_tmpl_args--;
                        ded[k].tparam_idx = -1;
                        has[k] = 1;
                    } else if (td->params[k].kind == CXTP_NONTYPE) {
                        int64_t val = 0;
                        p->in_tmpl_args++;
                        (void)cx_eval_int(cx_parse_cond(p), &val);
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

wasmicc_cx_type *cx_parse_and_instantiate_tmpl_type(
    cx_parser *p, cx_template_def *td, wasmicc_span sp)
{
    wasmicc_cx_targ_desc *args = NULL;
    size_t acnt = 0u, i;
    int is_dep = 0;
    if (td == NULL || !cx_at_punct(p, WASMICC_CPPPUNCT_LT)) return NULL;
    if (!cx_parse_tmpl_arg_list(p, td, &args, &acnt, sp)) return NULL;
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
        res = cx_parse_typename(p);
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

wasmicc_cx_sym *cx_instantiate_var_template(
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
                filled[i].type = cx_parse_typename(p);
                p->in_tmpl_args--;
            } else if (td->params[i].kind == CXTP_NONTYPE) {
                int64_t val = 0;
                p->in_tmpl_args++;
                (void)cx_eval_int(cx_parse_cond(p), &val);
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
    cx_parse_decl_specs(p, &ds);
    cx_parse_declarator(p, ds.type, 0, &decl);
    if (cx_match_punct(p, WASMICC_CPPPUNCT_ASSIGN) || cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
        init = cx_parse_initializer(p, &decl.type);
    }
    if (ds.is_auto) {
        decl.type = cx_deduce_auto_type(p, &ds, decl.type, init);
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
            wasmicc_cx_expr *lit = cx_alloc_expr(p, WASMICC_CXEXPR_INT_LIT, sp);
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
        vd->init = cx_is_static_init_const(init) ? init : NULL;
        cx_append_tu_decl(p, p->cur_tu, vd, p->cur_tu_cap);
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

static void parse_template_decl_ex(
    cx_parser *p, wasmicc_cx_tu *tu, size_t *tu_cap,
    wasmicc_cx_type *enclosing_rec, wasmicc_cx_access access)
{
    wasmicc_span sp = cx_advance(p)->span; /* 'template' */
    cx_tparam *params = NULL;
    size_t pcnt = 0u;
    (void)tu; (void)tu_cap;

    parse_tmpl_param_list(p, &params, &pcnt);

    if (cx_at_kw(p, WASMICC_CPPKW_FRIEND)) {
        size_t dummy = 0u;
        cx_advance(p);
        skip_until_semi_or_brace_top(p, 1, &dummy);
        return;
    }

    if (cx_at_kw(p, WASMICC_CPPKW_STRUCT) || cx_at_kw(p, WASMICC_CPPKW_CLASS) || cx_at_kw(p, WASMICC_CPPKW_UNION)) {
        int is_u = cx_at_kw(p, WASMICC_CPPKW_UNION);
        int is_s = cx_at_kw(p, WASMICC_CPPKW_STRUCT);
        const char *tag;
        size_t spec_start, bs = 0u, be = 0u;
        cx_advance(p);
        if (cx_peek(p)->kind != WASMICC_TOK_IDENT) {
            cx_error_at(p, cx_peek(p)->span, "expected template tag name", NULL);
            cx_sync_stmt(p);
            return;
        }
        tag = cx_advance(p)->text;
        if (cx_at_punct(p, WASMICC_CPPPUNCT_LT)) {
            cx_template_def *primary = cx_lookup_template(p, tag);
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
            spec.decl_start = p->pos;
            while (!cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE) && !cx_at_punct(p, WASMICC_CPPPUNCT_SEMI)) {
                cx_advance(p);
            }
            if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
                cx_skip_braced_range(p, &bs, &be);
                spec.decl_end = be;
                cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
            } else {
                cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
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
        while (!cx_at_eof(p) && !cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE) && !cx_at_punct(p, WASMICC_CPPPUNCT_SEMI)) {
            cx_advance(p);
        }
        if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
            cx_skip_braced_range(p, &bs, &be);
            cx_expect_punct(p, WASMICC_CPPPUNCT_SEMI, "expected ';'", "insert ';'");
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
            cx_collect_ns_parts(p->cur_ns, td->ns_parts, &td->ns_count);
            td->spec_start = spec_start;
            td->spec_end = be;
            td->has_body = (be > bs);
            td->span = sp;
            cx_insert_template(p, td);
        }
        return;
    }

    if (cx_match_kw(p, WASMICC_CPPKW_USING)) {
        const char *aname = (cx_peek(p)->kind == WASMICC_TOK_IDENT) ? cx_advance(p)->text : NULL;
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
            cx_collect_ns_parts(p->cur_ns, td->ns_parts, &td->ns_count);
            td->spec_start = rhs_start;
            td->spec_end = rhs_end;
            td->has_body = 1;
            td->span = sp;
            cx_insert_template(p, td);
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
                    fn_name = cx_parse_operator_name(p);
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
                    cx_template_def *cand_ctd = cx_lookup_template(p, tk->text);
                    size_t after_gt = 0u;
                    if (cand_ctd != NULL && cand_ctd->kind == CXTMPL_CLASS &&
                        cx_skip_tmpl_angle_pos(p, scan + 1u, &after_gt) &&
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
                    cx_parse_top_decl(p, p->cur_tu, p->cur_tu_cap);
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
            cx_collect_ns_parts(p->cur_ns, vtd->ns_parts, &vtd->ns_count);
            vtd->decl_start = sig_start;
            vtd->decl_end = p->pos;
            vtd->spec_start = first_eq_pos + 1u;
            vtd->spec_end = stop_pos;
            vtd->has_body = 1;
            vtd->span = sp;
            cx_insert_template(p, vtd);
            return;
        }

        if (fn_name != NULL && pcnt == 0u) {
            cx_template_def *ftd = cx_lookup_template(p, fn_name);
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
                cx_parse_decl_specs(p, &ds);
                ret_ty = ds.type;
                while (cx_at_punct(p, WASMICC_CPPPUNCT_STAR) || cx_at_punct(p, WASMICC_CPPPUNCT_AMP) ||
                       cx_at_punct(p, WASMICC_CPPPUNCT_ANDAND)) {
                    if (cx_match_punct(p, WASMICC_CPPPUNCT_AMP)) ret_ty = wasmicc_cx_type_lref(p->arena, ret_ty);
                    else if (cx_match_punct(p, WASMICC_CPPPUNCT_ANDAND)) ret_ty = wasmicc_cx_type_rref(p->arena, ret_ty);
                    else { cx_advance(p); ret_ty = wasmicc_cx_type_ptr(p->arena, ret_ty); }
                }
                if (cx_peek(p)->kind == WASMICC_TOK_IDENT) cx_advance(p);
                if (cx_at_punct(p, WASMICC_CPPPUNCT_LT)) {
                    (void)cx_parse_tmpl_arg_list(p, ftd, &sargs, &sacnt, sp);
                }
                cx_parse_declarator(p, ret_ty, 1, &decl);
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
                if (cx_at_punct(p, WASMICC_CPPPUNCT_LBRACE)) {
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
                    cx_push_scope_kind(p, CXSCOPE_FUNC);
                    for (k = 0u; k < d->param_count; ++k) {
                        const char *pn = (decl.param_names != NULL && decl.param_names[k] != NULL)
                            ? decl.param_names[k] : cx_fmt_temp_name(p, "_arg", p->temp_counter++);
                        d->params[k] = cx_insert_sym(p, pn, u_fty->params[k], WASMICC_CXSYM_PARAM, sp);
                    }
                    p->cur_ret_type = u_fty != NULL ? u_fty->ret : wasmicc_cx_type_prim(WASMICC_CX_VOID);
                    d->body = cx_parse_block(p);
                    cx_pop_scope(p);
                    p->cur_ret_type = s_ret;
                    p->cur_func_name = s_fn;
                    if (p->cur_tu != NULL && p->cur_tu_cap != NULL) cx_append_tu_decl(p, p->cur_tu, d, p->cur_tu_cap);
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
            cx_collect_ns_parts(p->cur_ns, td->ns_parts, &td->ns_count);
            td->decl_start = sig_start;
            td->decl_end = p->pos;
            td->has_body = (stop_pos > sig_start && stop_pos < p->count &&
                            p->toks[stop_pos].kind == WASMICC_TOK_PUNCT &&
                            p->toks[stop_pos].subkind == WASMICC_CPPPUNCT_LBRACE);
            td->span = sp;
            cx_insert_template(p, td);
            if (enclosing_rec != NULL && enclosing_rec->cls != NULL) {
                wasmicc_cx_member *cm = cx_add_class_member(p, enclosing_rec->cls);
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

void cx_parse_template_decl(cx_parser *p, wasmicc_cx_tu *tu, size_t *tu_cap)
{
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
        if (init != NULL && init->is_xvalue) return wasmicc_cx_type_rref(p->arena, wasmicc_cx_type_strip_ref(it));
        if (init != NULL && cx_is_lvalue_expr(init)) return wasmicc_cx_type_lref(p->arena, wasmicc_cx_type_strip_ref(it));
        return wasmicc_cx_type_decay(p->arena, it);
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

wasmicc_cx_type *cx_deduce_ctad_class(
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
            cx_parse_declarator(p, wasmicc_cx_type_prim(WASMICC_CX_VOID), 0, &cdecl);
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
                            if (!unify_cx_type(p, pt, at, cx_is_lvalue_expr(cargs[k]),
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
