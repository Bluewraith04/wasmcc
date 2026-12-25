/* Shared by the C++ frontend's own files; nothing outside lang/cpp includes it. */
#ifndef WASMICC_CPP_INTERNAL_H
#define WASMICC_CPP_INTERNAL_H

#include "cpp_lex_tables.h"
#include "cpp_tree.h"
#include "pp/token.h"
#include "source/arena.h"
#include "source/diag.h"

#include <stddef.h>
#include <stdint.h>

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

typedef enum cx_ics_rank_fwd {
    CX_ICS_EXACT = 0,
    CX_ICS_PROMO = 1,
    CX_ICS_CONV  = 2,
    CX_ICS_USER  = 3,
    CX_ICS_ELLIP = 4,
    CX_ICS_BAD   = 5
} cx_ics_rank_fwd;

/* cpp_diag.c */
void cx_error_at(cx_parser *p, wasmicc_span sp, const char *msg, const char *fix);
void cx_error_always(cx_parser *p, wasmicc_span sp, const char *msg, const char *fix);
const char *cx_find_similar_sym(const cx_parser *p, const char *name);

#endif /* WASMICC_CPP_INTERNAL_H */
