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
    wasmicc_span span;
    const wasmicc_cx_type *nontype_ty;
    size_t def_start;
    size_t def_end;
    const struct cx_tparam *def_params; /* the parameters the default names, when another declaration gave it */
    int has_default;
    int is_pack;
    size_t tmpl_param_count;
    size_t ty_start;     /* tokens of a non-type parameter's type */
    int ty_dependent;    /* its type uses earlier parameters */
    int is_auto;         /* template <auto V> */
} cx_tparam;

typedef struct cx_tmpl_spec {
    cx_tparam *params;
    size_t param_count;
    size_t pat_start;
    size_t pat_end;
    size_t decl_start;
    size_t decl_end;
    int is_explicit_full;
    int has_body;
    wasmicc_cx_targ_desc *args; /* the arguments of one without parameters */
    size_t arg_count;
} cx_tmpl_spec;

typedef struct cx_tmpl_oom {
    cx_tparam *params;
    size_t param_count;
    size_t pat_start;
    size_t pat_end;
    size_t decl_start;
    struct cx_scope *scope; /* holds outer template parameters, else NULL */
} cx_tmpl_oom;

typedef struct cx_tmpl_inst {
    wasmicc_cx_targ_desc *args;
    size_t arg_count;
    wasmicc_cx_type *cls_type;
    wasmicc_cx_sym *func_sym;
    int from_spec;  /* made from, or for a function given by, a specialisation */
    int spec_score; /* how closely that one matched */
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
    const char **ns_parts;
    size_t ns_count;
    cx_namespace *def_ns;
    cx_scope *def_scope;
    const wasmicc_cx_type *enclosing_class;
    size_t spec_start;
    size_t spec_end;
    size_t decl_start;
    size_t decl_end;
    int has_body;
    size_t head_start; /* the '<' after "template" */
    size_t body_at;    /* the '{' of a function template */
    wasmicc_span span;
    wasmicc_span name_span;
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
    cx_template_def *canon; /* the original definition when this is a copy, else NULL */
    int is_generic_lambda;
    int lambda_is_const;
    int is_ctor; /* a constructor template */
    int is_constexpr; /* recorded for constructors only */
    int is_outside; /* the definition of a member template, written outside the class */
    cx_template_def *outside; /* such definitions, kept by the first member of that name */
    cx_template_def *guides; /* the deduction guides of a class template */
    struct cx_tmpl_sig *sigs; /* what deduction reads from the declaration, for each list of explicit arguments */
    cx_tmpl_inst *misfits;    /* arguments that do not fit the declaration */
    size_t misfit_count;
    size_t misfit_cap;
    size_t misfit_epoch;      /* the call that they were found for */
};

#define CX_INST_DEPTH_MAX 256u
#define CX_INST_CHAIN_MAX 1024u /* like Clang's limit */
#define CX_INIT_DEPTH_MAX 200u
#define CX_NESTING_MAX 800u     /* fits in the stack that browsers give */
#define CX_ATEXIT_NAME "__wasmicc_atexit" /* the linked name of atexit in C++, which has no limit */

/* The limit that ended a constant evaluation, if one did. */
typedef struct cx_eval_stop {
    const char *why;
    wasmicc_span at;
} cx_eval_stop;

/* Something made from a template, and where it is used. */
typedef struct cx_inst_frame {
    const wasmicc_cx_type *rec; /* the class itself, or the class of the member name; else NULL */
    const char *name;           /* the function or variable, or NULL for a class */
    const cx_template_def *td;  /* its own template, or NULL */
    const wasmicc_cx_targ_desc *args;
    size_t arg_count;
    wasmicc_span span;
    const struct cx_inst_frame *outer; /* what was being read there */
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
    wasmicc_cx_stmt *active_stmt; /* sets active_sym, or declares sym when it is no longer owned */
    const wasmicc_cx_type *ty;
} cx_temp_item;

/* A growing statement list that belongs to someone else. */
typedef struct cx_stmt_list {
    wasmicc_cx_stmt ***stmts;
    size_t *cnt;
    size_t *cap;
} cx_stmt_list;

/* How the program wrote an initialiser. */
typedef enum cx_init_form {
    CXINIT_DEFAULT = 0, /* T x; */
    CXINIT_DIRECT,      /* T x(a, b) */
    CXINIT_COPY,        /* T x = a */
    CXINIT_LIST,        /* T x{a, b} */
    CXINIT_COPY_LIST    /* T x = {a, b} */
} cx_init_form;

/* Where to parse a default argument or default member initialiser again. */
typedef struct cx_deferred {
    int is_open; /* it is being parsed */
    size_t pos;
    struct cx_scope *scope;
    cx_namespace *ns;
    const wasmicc_cx_type *cls;
} cx_deferred;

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

/* A local variable that gets its value where it is declared, so no jump may pass it. */
typedef struct cx_started_var {
    const char *name;
    size_t pos;      /* the token after its declaration */
    int is_reported; /* a jump past it was reported */
} cx_started_var;

/* A label or goto of a function. */
/* Facts about a class that depend on all classes inside it. */
typedef enum cx_fact {
    CXFACT_COPIES = 0,       /* copying runs code */
    CXFACT_MOVES,            /* moving runs code */
    CXFACT_COPY_ASSIGNS,     /* copy assignment runs code */
    CXFACT_MOVE_ASSIGNS,     /* move assignment runs code */
    CXFACT_PLAIN_DEFAULT,    /* making one without arguments runs no code */
    CXFACT_PLAIN,            /* it can be stored without running constructors */
    CXFACT_NO_DEFAULT,       /* it cannot be made without arguments */
    CXFACT_DESTRUCTIBLE,
    CXFACT_PLAIN_DESTROY,    /* destroying it runs no code */
    CXFACT_TRIVIALLY_COPYABLE,
    CXFACT_STANDARD_LAYOUT,
    CXFACT_LITERAL,
    CXFACT_CONSTEXPR_CTOR,
    CXFACT_UNIQUE_BYTES,
    CXFACT_PARTS_DIE,        /* its destructor can destroy its base class and members */
    CXFACT_HOLDS_LIST,       /* an aggregate with an initializer list inside */
    CXFACT_PLAIN_COPY        /* the first of four, one for each cx_special_op */
} cx_fact;

/* An array behind an initializer list with static storage, and its declaration. */
typedef struct cx_static_array {
    wasmicc_cx_sym *sym;
    wasmicc_cx_stmt *decl;
    struct cx_static_array *next;
} cx_static_array;

typedef struct cx_jump_point {
    size_t *alive;         /* how many objects each scope from here to the function had to destroy */
    wasmicc_cx_stmt *jump; /* the block of a goto, which gets the destructors once its label is known */
    const char *name;
    size_t pos;
    const struct cx_scope *scope;
    wasmicc_span span;
} cx_jump_point;

/* A member pointer &rec::name that was read before the end of class rec. */
typedef struct cx_open_offset {
    wasmicc_cx_expr *expr;
    const wasmicc_cx_type *rec;
    const char *name;
    struct cx_open_offset *next;
} cx_open_offset;

typedef enum cx_name_list { CXNAMES_SYMS, CXNAMES_TAGS, CXNAMES_TEMPLATES, CXNAMES_COUNT } cx_name_list;

/* Finds the entries of a long list by name; an entry counts from 1, and 0 means none. */
typedef struct cx_name_index {
    uint32_t *slots;  /* the newest entry with each name */
    size_t slot_count; /* a power of two */
    uint32_t *before; /* for each entry, the one before it with the same name */
    size_t before_cap;
} cx_name_index;

typedef struct cx_scope {
    cx_name_index *index[CXNAMES_COUNT]; /* NULL while a list is short */
    cx_scope_kind kind;
    int is_tparams; /* holds the arguments of a template */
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
    int64_t *cases; /* the values that the switch of this scope has */
    size_t case_count;
    size_t case_cap;
    int has_default;
    cx_started_var *started;
    size_t started_count;
    size_t started_cap;
    cx_jump_point *fn_labels; /* of the function that this scope starts */
    size_t fn_label_count;
    size_t fn_label_cap;
    cx_jump_point *fn_gotos;
    size_t fn_goto_count;
    size_t fn_goto_cap;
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

/* What an error means while template code is parsed for its types only. */
typedef enum cx_soft_mode {
    CXSOFT_NONE = 0,    /* a real error: report it */
    CXSOFT_PLACEHOLDER, /* parameters are still unknown: ignore it */
    CXSOFT_SUBST        /* substitution failure: the candidate is dropped */
} cx_soft_mode;

/* Which definition outside a class template is being read for one of its classes. */
typedef enum cx_outside_kind {
    CXOUT_NONE = 0,
    CXOUT_GENERIC, /* template <typename T> void Box<T>::f() {} */
    CXOUT_EXPLICIT /* template <> void Box<int>::f() {} */
} cx_outside_kind;

/* State put back when a soft parse ends. */
typedef struct cx_soft_ctx {
    cx_soft_mode mode;
    int failed;
    int panic;
    int is_quiet;
    size_t pos;
    int pending_gt;
    cx_scope *scope;
    size_t full_temp_count;
    size_t count;
} cx_soft_ctx;

/* A refused access that is checked again once the declaration's own class is known. */
typedef struct cx_held_access {
    const wasmicc_cx_type *named_in;
    const wasmicc_cx_member *member;
    wasmicc_span span;
    struct cx_held_access *next;
} cx_held_access;

typedef struct cx_parser {
    wasmicc_arena *arena;
    const wasmicc_source_mgr *src;
    wasmicc_diag_list *diags;
    wasmicc_span error_at; /* where the last error was shown */
    int is_moved;          /* that is where a library is used, not the place inside it */
    wasmicc_tok *toks;
    size_t count; /* tokens to read: all of them, or up to the end of a pattern */
    size_t total;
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
    wasmicc_cx_sym **used_syms;  /* functions and globals that kept code refers to */
    size_t used_sym_count;
    size_t used_sym_cap;
    struct cx_explicit_inst *explicit_insts; /* what "template class Box<int>;" and the like ask for */
    size_t explicit_inst_count;
    size_t explicit_inst_cap;
    int alloc_fns_declared;
    wasmicc_cx_sym *sym_atexit;
    int in_static_list; /* initializer lists made now belong to an object with static storage */
    cx_static_array *static_arrays; /* the arrays behind those lists */
    cx_open_offset *open_offsets;
    size_t open_offset_count; /* made so far */
    cx_temp_item *full_temps;
    size_t full_temp_count;
    size_t full_temp_cap;
    uint32_t temp_counter;
    int pending_gt;
    wasmicc_span pending_gt_span;
    int in_tmpl_args;
    int in_unevaluated;
    int deduce_ret_auto;
    const wasmicc_cx_type *deduce_ret_shape; /* the result as declared, such as "const auto &" */
    const wasmicc_cx_type *deduced_ret_type;
    const cx_inst_frame *inst; /* what is being read, when it is made from a template */
    size_t inst_depth;
    size_t inst_chain;   /* the chain of the body being read */
    size_t deduce_depth; /* deductions waiting for an inner one */
    size_t deduce_epoch; /* counts the outermost ones */
    const cx_template_def *sig_td; /* the function template whose declaration is being read, which cannot name itself */
    size_t init_depth;   /* objects being initialised inside each other */
    size_t nesting;      /* the blocks, statements and expressions being read, in all templates together */
    int is_too_deep;     /* one of these was reported, so later errors would only follow from it */
    cx_eval_stop eval_stop; /* from the last expression that had to be constant */
    cx_soft_mode soft_mode;
    int soft_failed;
    int pack_elem_cursor;
    int panic;    /* the parser lost its place: skip to the end of this statement */
    int is_unbalanced; /* the braces of the file do not match */
    size_t body_pos; /* where the body of the function being read starts */
    int names_friend; /* the next declarator is a friend, whose name may have template arguments */
    int is_quiet; /* this statement has an error already; more would only follow from it */
    wasmicc_cx_sym **unused_vars;  /* reported at the end, when nothing else is wrong */
    size_t unused_var_count, unused_var_cap;
    struct cx_unused_mark *unused_marks;
    unsigned reported_features;   /* a bit for each cx_feature that was reported */
    int is_over;                  /* a missing feature makes further errors meaningless */
    const char **missing_headers; /* reported once each */
    size_t missing_header_count;
    wasmicc_cx_sym **hidden_friends; /* functions known only from friend declarations */
    size_t hidden_friend_count;
    cx_outside_kind in_outside;
    int holds_access;    /* the class a declaration belongs to is not known yet, so a refused access waits */
    cx_held_access *held;
    int debug_info;
    int names_scopes; /* the text of a type also names the user's own namespaces and tells lambdas apart */
    wasmicc_cx_sym **debug_vars; /* the user's local variables */
    size_t debug_var_count, debug_var_cap;
} cx_parser;

/* A name whose declaration says [[maybe_unused]] after it. */
typedef struct cx_unused_mark {
    wasmicc_span span;
    struct cx_unused_mark *next;
} cx_unused_mark;

/* What __attribute__ says about the host side of a function; NULL where it says nothing. */
typedef struct cx_attrs {
    const char *export_name;
    const char *import_module;
    const char *import_name;
    int is_noreturn;
    int is_constructor; /* runs before main */
    int is_packed;
    uint32_t align;     /* from aligned(n), or 0 */
} cx_attrs;

typedef struct cx_decl_specs {
    const wasmicc_cx_type *type;
    cx_template_def *ctad_td; /* a class template named without its arguments */
    wasmicc_span ctad_span;
    int has_no_type;     /* nothing in the specifiers names a type */
    int lacks_semi;      /* a class or enum ends here, and the next line starts another declaration */
    int is_static;
    int is_extern;
    int is_inline;
    int is_typedef;
    int is_constexpr;
    int is_explicit;
    int is_virtual;
    int is_mutable;
    int is_thread_local;
    int is_auto;
    int is_decltype_auto;
    int auto_const;
    int auto_vol;
    uint32_t explicit_align;
    cx_attrs attrs;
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
    int ref_qual; /* 1 for "&" and 2 for "&&" before a trailing return type */
    int pack_param_idx;
    const char *pack_param_name;
    const char *ppack_name;
    size_t ppack_start;
    size_t ppack_count;
    cx_namespace *qual_ns; /* the namespace or class named in front, as in Outer::f, else NULL */
    wasmicc_cx_type *qual_rec;
    size_t targs_at;       /* the '<' of template arguments after the name of a friend, else 0 */
} cx_declarator;

typedef enum cx_capture_mode { CXCAP_NONE = 0, CXCAP_COPY, CXCAP_REF } cx_capture_mode;

/* One field of a closure. */
typedef struct cx_capture {
    const char *name;
    const wasmicc_cx_type *type;
    wasmicc_cx_expr *value;
} cx_capture;

/* What the brackets of a lambda capture. */
typedef struct cx_captures {
    cx_capture *v;
    size_t count;
    size_t cap;
    const char **named; /* the names written there */
    size_t named_count;
    size_t named_cap;
    cx_capture_mode mode; /* for the variables that are not named */
} cx_captures;

/* Where names are looked up and declared. */
typedef struct cx_place {
    cx_scope *scope;
    cx_namespace *ns;
    const wasmicc_cx_type *cls;
} cx_place;

/* The tokens of a qualified name that a template declares. */
typedef struct cx_outside_name {
    size_t start; /* of the qualifier */
    size_t end;   /* the name after it */
    int is_ctor;
    int is_fn;
} cx_outside_name;

/* A function whose body is parsed or written only when it is used. */
typedef struct cx_fn_body {
    wasmicc_cx_sym *sym;
    cx_template_def *td; /* NULL for a member of a class template */
    wasmicc_cx_type *rec;       /* class of a member function, else NULL */
    wasmicc_cx_member *member;  /* the member function itself, else NULL */
    cx_scope *scope;
    cx_namespace *ns;
    cx_declarator decl;
    int is_auto;
    int is_decltype_auto;
    int has_body;
    int is_var;  /* a static data member; body_pos is where its initialiser starts */
    int is_copy; /* a generated copy or move function, described by is_init and is_move */
    int is_init;
    int is_move;
    wasmicc_cx_sym *inherited; /* the base constructor that an inherited one passes its arguments to */
    struct cx_fn_body *next_inherited;
    size_t body_pos;
    size_t chain; /* how many bodies, each used by the one before, led to this one */
    int done;
    int is_chosen;   /* a call or address outside sizeof and decltype has selected it */
    int is_explicit; /* a specialisation of a member function gave this body */
    wasmicc_span span;
    const wasmicc_cx_targ_desc *args; /* the arguments of td */
    size_t arg_count;
    const cx_inst_frame *user;        /* what was being read where the function is used first */
    wasmicc_span used_at;
} cx_fn_body;

/* One explicit instantiation: of a whole class, else of one function or variable. */
typedef struct cx_explicit_inst {
    wasmicc_cx_type *rec;
    wasmicc_cx_sym *sym;
    wasmicc_span span;
} cx_explicit_inst;

/* Parser state put back when an instantiation ends. */
typedef struct cx_inst_ctx {
    cx_soft_ctx soft;
    cx_namespace *cur_ns;
    int in_extern_c;
    const wasmicc_cx_type *cur_ret_type;
    const wasmicc_cx_type *cur_class;
    wasmicc_cx_sym *cur_this_sym;
    const char *cur_func_name;
    int in_tmpl_args;
    int in_unevaluated;
    int deduce_ret_auto;
    const wasmicc_cx_type *deduce_ret_shape; /* the result as declared, such as "const auto &" */
    const wasmicc_cx_type *deduced_ret_type;
    size_t inst_depth;
    const cx_inst_frame *inst;
    int pack_elem_cursor;
    cx_outside_kind in_outside;
    int holds_access;
    int in_static_list;
    cx_static_array *static_arrays;
    const cx_template_def *sig_td;
} cx_inst_ctx;

/* Array length index of a bound that uses template parameters but cannot be deduced. */
#define CX_DEPENDENT_LEN 0x7fffffff

typedef enum cx_ics_rank_fwd {
    CX_ICS_EXACT = 0,
    CX_ICS_PROMO = 1,
    CX_ICS_CONV  = 2,
    CX_ICS_USER  = 3,
    CX_ICS_ELLIP = 4,
    CX_ICS_BAD   = 5
} cx_ics_rank_fwd;

/* cpp_parse.c */
const wasmicc_tok *cx_peek_n(const cx_parser *p, size_t off);
const wasmicc_tok *cx_peek(const cx_parser *p);
const wasmicc_tok *cx_advance(cx_parser *p);
int cx_at_eof(const cx_parser *p);
int cx_at_kw(const cx_parser *p, wasmicc_cpp_kw_id kw);
int cx_match_kw(cx_parser *p, wasmicc_cpp_kw_id kw);
int cx_at_punct(const cx_parser *p, wasmicc_cpp_punct_id pu);
int cx_match_punct(cx_parser *p, wasmicc_cpp_punct_id pu);
int cx_at_tmpl_gt(const cx_parser *p);
int cx_match_tmpl_gt(cx_parser *p);
void cx_expect_punct(cx_parser *p, wasmicc_cpp_punct_id pu, const char *msg, const char *fix);
size_t cx_later_tmpl_gt(const cx_parser *p);
void cx_expect_tmpl_gt(cx_parser *p, const char *msg, const char *fix);
void cx_sync_stmt(cx_parser *p, size_t start);
wasmicc_cx_expr *cx_alloc_expr(cx_parser *p, wasmicc_cx_expr_kind kind, wasmicc_span sp);
wasmicc_cx_stmt *cx_alloc_stmt(cx_parser *p, wasmicc_cx_stmt_kind kind, wasmicc_span sp);
void cx_skip_balanced_parens(cx_parser *p);
void cx_skip_class_head_attrs(cx_parser *p);
void cx_set_align(cx_parser *p, wasmicc_cx_sym *sym, const cx_decl_specs *ds);
int cx_is_type_start(const cx_parser *p);
const wasmicc_cx_type *cx_decltype_of(cx_parser *p, const wasmicc_cx_expr *e);
const wasmicc_cx_type *cx_parse_decltype(cx_parser *p);
int cx_decltype_scope_at(const cx_parser *p, size_t pos, size_t *after);
const wasmicc_cx_type *cx_decltype_scope(cx_parser *p, size_t pos);
void cx_begin_result(cx_parser *p, const wasmicc_cx_type *ret, int is_auto, int is_decltype_auto);
int cx_is_type_start_at(const cx_parser *p, size_t off);
void cx_skip_braced_range(cx_parser *p, size_t *out_start, size_t *out_end);
const wasmicc_cx_type *cx_parse_record_spec_into(
    cx_parser *p, int is_union, int is_class, wasmicc_cx_type *pre_rec);
void cx_parse_member_body_range(cx_parser *p, wasmicc_cx_member *m);
void cx_parse_method_body(
    cx_parser *p, wasmicc_cx_type *rec, wasmicc_cx_member *m, const cx_declarator *decl);
void cx_parse_decl_specs(cx_parser *p, cx_decl_specs *ds);
const char *cx_parse_operator_name(cx_parser *p);

/* cpp_literal.c */
wasmicc_cx_expr *cx_parse_string(cx_parser *p);
wasmicc_cx_expr *cx_parse_literal(cx_parser *p);
const char *cx_literal_operator_name(cx_parser *p, const char *suffix);

const wasmicc_cx_type *cx_parse_declarator(
    cx_parser *p, const wasmicc_cx_type *base, int allow_abstract, cx_declarator *out);
const wasmicc_cx_type *cx_parse_typename(cx_parser *p);
wasmicc_cx_expr *cx_decay(cx_parser *p, wasmicc_cx_expr *e);
void cx_check_assign_types(
    cx_parser *p, const wasmicc_cx_type *dst, wasmicc_cx_expr *rhs, wasmicc_span sp);
wasmicc_cx_expr *cx_make_cast(cx_parser *p, const wasmicc_cx_type *ty, wasmicc_cx_expr *e, wasmicc_span sp);
wasmicc_cx_expr *cx_parse_cond(cx_parser *p);
wasmicc_cx_expr *cx_parse_assign(cx_parser *p);
wasmicc_cx_expr *cx_build_assign(
    cx_parser *p, wasmicc_c_binop op, wasmicc_cx_expr *lhs, wasmicc_cx_expr *rhs, wasmicc_span sp);
wasmicc_cx_expr *cx_parse_expr(cx_parser *p);
wasmicc_cx_expr *cx_parse_cast(cx_parser *p);
int cx_parse_init_clause(cx_parser *p, wasmicc_cx_expr ***out_args, size_t *out_cnt, cx_init_form *out_form);
void cx_append_stmt(cx_parser *p, wasmicc_cx_stmt ***arr, size_t *cnt, size_t *cap, wasmicc_cx_stmt *s);
wasmicc_cx_stmt *cx_parse_block(cx_parser *p);
void cx_append_tu_decl(cx_parser *p, wasmicc_cx_tu *tu, wasmicc_cx_decl *d, size_t *cap);
wasmicc_cx_expr *cx_use_deferred(cx_parser *p, wasmicc_cx_expr *e, wasmicc_cx_sym *this_sym);
void cx_parse_arg_list(
    cx_parser *p, wasmicc_cpp_punct_id close_p, wasmicc_cx_expr ***out_args, size_t *out_cnt);
void cx_finish_method_body(cx_parser *p, wasmicc_cx_type *rec, wasmicc_cx_member *m);
void cx_keep_bodies_so_far(cx_parser *p, wasmicc_cx_type *rec);
void cx_keep_fn_pack(cx_parser *p, wasmicc_cx_member *m, const cx_declarator *decl);
const wasmicc_cx_type *cx_parse_conversion_type(cx_parser *p);
void cx_parse_top_decl(cx_parser *p, wasmicc_cx_tu *tu, size_t *tu_cap);

/* cpp_diag.c */
void cx_error_at(cx_parser *p, wasmicc_span sp, const char *msg, const char *fix);
void cx_error_always(cx_parser *p, wasmicc_span sp, const char *msg, const char *fix);
void cx_error_with(
    cx_parser *p, wasmicc_span sp, const char *msg, const char *fix, const char *a, const char *b, const char *c);
void cx_error_types(
    cx_parser *p, wasmicc_span sp, const char *msg, const char *fix, const wasmicc_cx_type *a, const wasmicc_cx_type *b);
void cx_error_undeclared(cx_parser *p, const char *name, wasmicc_span sp);
int cx_error_missing_header(cx_parser *p, const char *name, int is_qualified, wasmicc_span sp);
void cx_warn(cx_parser *p, wasmicc_span sp, const char *msg, const char *fix, const wasmicc_cx_type *a, const wasmicc_cx_type *b);
void cx_warn_use(cx_parser *p, wasmicc_span sp, const char *msg, const char *fix, const wasmicc_cx_type *a, const wasmicc_cx_type *b);
void cx_warn_sliced(cx_parser *p, const wasmicc_cx_type *to, const wasmicc_cx_expr *from);
int cx_is_broken_type(const wasmicc_cx_type *ty);
void cx_error_operands(
    cx_parser *p, wasmicc_span sp, const char *op, const wasmicc_cx_type *a, const wasmicc_cx_type *b);
void cx_error_constant(cx_parser *p, const wasmicc_cx_expr *e, wasmicc_span sp, const char *msg);
int cx_is_broken_member(const wasmicc_cx_type *rec, const char *name);
void cx_error_no_member(cx_parser *p, const wasmicc_cx_type *rec, const char *name, wasmicc_span sp);
void cx_error_abstract(cx_parser *p, const wasmicc_cx_type *ty, wasmicc_span sp);
void cx_error_const(cx_parser *p, const wasmicc_cx_expr *e, wasmicc_span sp);
void cx_error_convert(cx_parser *p, const wasmicc_cx_type *to, const wasmicc_cx_expr *e, wasmicc_span sp);
const char *cx_number_text(const cx_parser *p, uint32_t n);
const wasmicc_cx_type *cx_unknown_type(const cx_parser *p);
const char *cx_find_similar_in_ns(const cx_namespace *ns, const char *name);
const char *cx_find_similar_member(const wasmicc_cx_type *rec, const char *name, int only_virtual);
const char *cx_join(const cx_parser *p, const char *a, const char *b, const char *c);
const char *cx_type_text(const cx_parser *p, const wasmicc_cx_type *ty);
const char *cx_full_type_text(const cx_parser *p, const wasmicc_cx_type *ty);
const char *cx_name_with_args(const cx_parser *p, const char *name, const wasmicc_cx_targ_desc *args, size_t acnt);
void cx_begin_step(cx_parser *p, const cx_template_def *td, const wasmicc_cx_targ_desc *args, size_t acnt, wasmicc_span sp);
int cx_in_library(const cx_parser *p, wasmicc_span sp);
int cx_hides(const cx_parser *p, wasmicc_span sp);
cx_namespace *cx_ns_of_type(const cx_parser *p, const wasmicc_cx_type *ty, size_t *out_used);
int cx_is_default_targ(cx_parser *p, const wasmicc_cx_type *cls, size_t k);
void cx_soft_enter(cx_parser *p, cx_soft_ctx *ctx, cx_soft_mode mode);
int cx_soft_leave(cx_parser *p, const cx_soft_ctx *ctx);

/* cpp_std_names.c */
/* Parts of C++ that wasmicc++ leaves out. */
typedef enum cx_feature {
    CXFEAT_NONE,
    CXFEAT_EXCEPTIONS,
    CXFEAT_RTTI,
    CXFEAT_MULTIPLE_BASES,
    CXFEAT_VIRTUAL_BASES,
    CXFEAT_THREADS,
    CXFEAT_COROUTINES,
    CXFEAT_CONCEPTS,
    CXFEAT_MODULES,
    CXFEAT_ASM,
    CXFEAT_COMPLEX,
    CXFEAT_NOEXCEPT /* as an operator; the specifier is read */
} cx_feature;

typedef enum cx_std_use {
    CXSTD_ANYWHERE,
    CXSTD_CALLED,   /* without "std::", only in front of '(', '<' or another name */
    CXSTD_QUALIFIED /* only with "std::", because programs use such names themselves */
} cx_std_use;

typedef struct cx_std_names {
    const char *header;
    int is_global;     /* a C header, whose names also work without "std::" */
    cx_std_use use;    /* where a missing name is taken to be one of these */
    const char *names; /* with a space before and after each */
} cx_std_names;

const cx_std_names *cx_find_std_name(const char *name);
cx_feature cx_feature_of_std_name(const char *name);
cx_feature cx_feature_of_word(const char *name);
void cx_error_unsupported(cx_parser *p, cx_feature feature, wasmicc_span sp);
void cx_settle_exception_heads(cx_parser *p);
void cx_settle_name_attributes(cx_parser *p);
void cx_note_unused(cx_parser *p, wasmicc_cx_sym *sym);
void cx_warn_unused(cx_parser *p);

/* ---------- cpp_debug.c ---------- */

void cx_note_debug_var(cx_parser *p, wasmicc_cx_sym *sym);
void cx_finish_debug(cx_parser *p, wasmicc_cx_tu *tu);

/* cpp_lambda.c */
int cx_has_this(const cx_parser *p);
const char *cx_captured_element(const cx_parser *p, const char *name);
void cx_parse_captures(cx_parser *p, cx_captures *caps);
void cx_check_capture_params(cx_parser *p, const cx_captures *caps, size_t lparen);
void cx_add_default_captures(cx_parser *p, cx_captures *caps, size_t lparen, size_t body_start, size_t body_end);

/* cpp_check.c */
void cx_check_member_specs(cx_parser *p, const wasmicc_cx_type *rec, cx_decl_specs *ds, const cx_declarator *decl);
int cx_read_dtor_start(cx_parser *p, const wasmicc_cx_type *rec, size_t tilde);
void cx_check_friend_spec(cx_parser *p, const cx_declarator *decl);
void cx_read_no_params(cx_parser *p, const char *msg);
void cx_check_outside_specs(cx_parser *p, const cx_decl_specs *ds, const cx_declarator *decl);
int cx_check_variable_type(cx_parser *p, const wasmicc_cx_type *known, const cx_declarator *decl);
int cx_check_operator_count(cx_parser *p, const char *name, size_t count, int is_member, wasmicc_span sp);
void cx_check_operator(cx_parser *p, const cx_decl_specs *ds, const cx_declarator *decl, int is_member);
void cx_check_tparam_list(cx_parser *p, const cx_tparam *params, size_t count);
void cx_check_tparam_order(cx_parser *p, const cx_tparam *params, size_t count);
void cx_check_tparam_names(cx_parser *p, const cx_tparam *params, size_t count, size_t start);
void cx_check_operator_template(cx_parser *p, const char *name, size_t name_at, size_t lparen, int is_member);
int cx_check_template_again(cx_parser *p, const cx_scope *s, const cx_template_def *td);

/* cpp_lookup.c */
cx_template_def *cx_visible_tmpls(cx_parser *p, cx_template_def *list);
const wasmicc_cx_member *cx_find_plain_member(
    const wasmicc_cx_type *rec, const char *name, const wasmicc_cx_type **out_owner, wasmicc_cx_access *out_access);
void cx_push_scope_kind(cx_parser *p, cx_scope_kind kind);
void cx_push_scope(cx_parser *p);
void cx_pop_scope(cx_parser *p);
wasmicc_cx_sym *cx_lookup_sym_in(const cx_scope *s, const char *name);
void cx_scope_bind_tpack(
    cx_parser *p, cx_scope *s, const char *name, const wasmicc_cx_targ_desc *elems, size_t count);
void cx_scope_bind_ppack(
    cx_parser *p, cx_scope *s, const char *name, wasmicc_cx_sym **syms, size_t count);
const cx_tpack_binding *cx_lookup_tpack(const cx_parser *p, const char *name);
const cx_ppack_binding *cx_lookup_ppack(const cx_parser *p, const char *name);
int cx_is_expanded_inside(const cx_parser *p, size_t k, size_t end);
int cx_find_pack_len(const cx_parser *p, const char *name, size_t *out_len);
int cx_find_pack_len_in_range(const cx_parser *p, size_t start, size_t end, size_t *out_len);
wasmicc_cx_sym *cx_lookup_sym(const cx_parser *p, const char *name);
void cx_scope_add_using_ns(cx_parser *p, cx_scope *s, cx_namespace *ns);
void cx_scope_add_alias(cx_parser *p, cx_scope *s, const char *name, cx_namespace *target);
cx_namespace *cx_find_child_ns(const cx_namespace *ns, const char *name, int check_inline, int depth);
cx_namespace *cx_lookup_ns_unqual(const cx_parser *p, const char *name);
cx_namespace *cx_get_or_create_ns(cx_parser *p, cx_namespace *parent, const char *name, int is_inline, int is_anon);
int cx_ns_has_anon_ancestor(const cx_namespace *ns);
/* The names of ns and the namespaces around it, outermost first; NULL when there are none. */
const char **cx_collect_ns_parts(cx_parser *p, const cx_namespace *ns, size_t *out_cnt);
int cx_resolve_qualified_at(
    const cx_parser *p, size_t start_pos, size_t *out_end_pos,
    wasmicc_cx_sym **out_sym, const wasmicc_cx_type **out_enum_ty,
    int64_t *out_enum_val, int *out_is_enum_val);
wasmicc_cx_sym *cx_insert_sym_in(
    cx_parser *p, cx_scope *s, const char *name, const wasmicc_cx_type *ty,
    wasmicc_cx_sym_kind kind, wasmicc_span sp);
wasmicc_cx_sym *cx_insert_sym(
    cx_parser *p, const char *name, const wasmicc_cx_type *ty,
    wasmicc_cx_sym_kind kind, wasmicc_span sp);
void cx_insert_existing_sym(cx_parser *p, cx_scope *s, wasmicc_cx_sym *sym);
wasmicc_cx_type *cx_lookup_tag(const cx_parser *p, const char *name);
const wasmicc_cx_type *cx_base_named(const wasmicc_cx_type *rec, const char *name);
void cx_insert_tag(cx_parser *p, const char *name, wasmicc_cx_type *ty, wasmicc_span sp);
cx_template_def *cx_tmpl_canon(cx_template_def *td);
void cx_tmpl_list_add(cx_parser *p, cx_template_def **list, cx_template_def *src);
void cx_insert_template(cx_parser *p, cx_template_def *td);
int cx_import_name(cx_parser *p, const cx_namespace *ns, const char *name);
int cx_punct_at(const cx_parser *p, size_t k, wasmicc_cpp_punct_id id);
cx_template_def *cx_lookup_template_in(const cx_scope *s, const char *name);
cx_template_def *cx_lookup_template_in_scope_rec(const cx_scope *s, const char *name, int depth);
cx_template_def *cx_lookup_template(const cx_parser *p, const char *name);
cx_template_def *cx_find_class_member_template(const wasmicc_cx_type *rec, const char *name);
wasmicc_cx_member *cx_find_class_member(const wasmicc_cx_type *rec, const char *name, int kind_filter);
const wasmicc_cx_sym *cx_find_class_enumerator(const wasmicc_cx_type *rec, const char *name);
wasmicc_cx_member *cx_find_member_in_hierarchy(
    const wasmicc_cx_type *rec, const char *name, int kind_filter,
    const wasmicc_cx_type **out_owner, wasmicc_cx_access *out_comb_acc);
void cx_check_member_access(
    cx_parser *p, const wasmicc_cx_type *rec, const wasmicc_cx_member *m, wasmicc_span sp);
void cx_check_base_access(cx_parser *p, const wasmicc_cx_type *from, const wasmicc_cx_type *to, wasmicc_span sp);
void cx_check_enumerator_access(cx_parser *p, const wasmicc_cx_type *rec, const wasmicc_cx_sym *es, wasmicc_span sp);
void cx_check_held_access(cx_parser *p, const char *fn_name);
void cx_check_object_access(cx_parser *p, const wasmicc_cx_type *obj, const wasmicc_cx_member *m, wasmicc_span sp);
void cx_check_dtor(cx_parser *p, const wasmicc_cx_type *ty, wasmicc_span sp);
void cx_check_parts_dtor(cx_parser *p, const wasmicc_cx_type *rec, wasmicc_span sp);
void cx_check_type_name_access(cx_parser *p, const wasmicc_cx_sym *sym, wasmicc_span sp);
void cx_check_member_access_combined(
    cx_parser *p, const wasmicc_cx_type *named_in, const wasmicc_cx_type *owner, const wasmicc_cx_member *m,
    wasmicc_cx_access comb_acc, wasmicc_span sp);
void cx_check_fn_access(
    cx_parser *p, const wasmicc_cx_type *rec, const wasmicc_cx_sym *fn, const cx_template_def *td, int on_object, wasmicc_span sp);
int cx_resolve_qualified_mut_ex(
    cx_parser *p, size_t start_pos, size_t *out_end_pos, int *out_end_gt,
    wasmicc_cx_sym **out_sym, const wasmicc_cx_type **out_enum_ty,
    int64_t *out_enum_val, int *out_is_enum_val,
    cx_namespace **out_ns, cx_template_def **out_ftd,
    wasmicc_cx_targ_desc **out_ea, size_t *out_ecnt);
int cx_resolve_qualified_mut(
    cx_parser *p, size_t start_pos, size_t *out_end_pos, int *out_end_gt,
    wasmicc_cx_sym **out_sym, const wasmicc_cx_type **out_enum_ty,
    int64_t *out_enum_val, int *out_is_enum_val);
int cx_operator_name_at(const cx_parser *p, size_t pos, size_t *op);
int cx_resolve_operator_scope(cx_parser *p, size_t op, cx_namespace **out_ns, const wasmicc_cx_type **out_rec);
void cx_add_cand_sym(wasmicc_cx_sym ***cands, size_t *cnt, size_t *cap, wasmicc_arena *arena, wasmicc_cx_sym *sym);
void cx_collect_scope_cands_rec(
    const cx_scope *s, const char *name, wasmicc_cx_sym ***cands, size_t *cnt, size_t *cap,
    wasmicc_arena *arena, int depth);
void cx_collect_lexical_cands(
    cx_parser *p, const char *name, wasmicc_cx_sym ***cands, size_t *cnt, size_t *cap,
    cx_template_def **tmpls);
void cx_collect_adl_cands_for_type(
    cx_parser *p, const wasmicc_cx_type *ty, const char *name,
    wasmicc_cx_sym ***cands, size_t *cnt, size_t *cap, cx_template_def **tmpls);
wasmicc_cx_sym *cx_find_conv_op_sym(
    const wasmicc_cx_type *src_cls, const wasmicc_cx_type *dst, int allow_explicit);
wasmicc_cx_sym *cx_lookup_local_above_class(const cx_parser *p, const char *name);
int cx_has_local_template(const cx_parser *p, const char *name);
const wasmicc_cx_type *cx_member_type(
    cx_parser *p, const wasmicc_cx_type *obj, const wasmicc_cx_type *owner, const char *name, const wasmicc_cx_type *ty);
wasmicc_cx_sym *cx_lookup_func_by_mangled(const cx_scope *s, const char *mname);
wasmicc_cx_sym *cx_find_declared_fn(cx_parser *p, const char *mname);
void cx_add_friend_name(cx_parser *p, wasmicc_cx_class_info *ci, const char *name);
void cx_add_friend_tmpl(cx_parser *p, wasmicc_cx_class_info *ci, cx_template_def *td);
const char *cx_class_short_name(const wasmicc_cx_type *rec);
int cx_error_call(cx_parser *p, wasmicc_span sp, const char *msg, const char *a, const char *b, const char *c);
void cx_note_with(const cx_parser *p, wasmicc_span sp, const char *msg, const char *a, const char *b, const char *c);
const char *cx_fill_in(const cx_parser *p, const char *text, const char *a, const char *b, const char *c);
void cx_error_too_deep(cx_parser *p, wasmicc_span sp, uint32_t max);
int cx_is_nested_too_deep(const cx_parser *p);
int cx_range_names_tparam(const cx_parser *p, size_t start, size_t end);

/* cpp_constexpr.c */
const wasmicc_cx_const_data *cx_eval_data(
    cx_parser *p, wasmicc_cx_sym *sym, const wasmicc_cx_expr *init,
    wasmicc_cx_stmt *const *stmts, size_t stmt_count, int is_start);
int cx_eval_object(
    cx_parser *p, wasmicc_cx_sym *sym, const wasmicc_cx_expr *init,
    wasmicc_cx_stmt *const *stmts, size_t stmt_count);
int cx_const_data_word(const wasmicc_cx_const_data *d, uint32_t at, uint32_t size, uint32_t *out);
int cx_eval_int(const wasmicc_cx_expr *e, int64_t *out);
int cx_eval_const(cx_parser *p, const wasmicc_cx_expr *e, int64_t *out);
int cx_eval_number(const wasmicc_cx_expr *e, int64_t *out_int, double *out_float);
const wasmicc_c_field *cx_bitfield_of(const wasmicc_cx_expr *e);
void cx_check_narrowing(cx_parser *p, const wasmicc_cx_type *ty, wasmicc_cx_expr *e);
wasmicc_c_binop cx_binop_of_assign(wasmicc_c_binop op);
int cx_is_assign(wasmicc_c_binop op);

/* cpp_overload.c */
wasmicc_cx_expr *cx_scalar_operand(
    cx_parser *p, wasmicc_cx_expr *e, const wasmicc_cx_type *other, wasmicc_span sp);
void cx_fit_operands(cx_parser *p, wasmicc_c_binop op, wasmicc_cx_expr **io_l, wasmicc_cx_expr **io_r, wasmicc_span sp);
wasmicc_cx_expr *cx_fit_operand(cx_parser *p, wasmicc_c_unop op, wasmicc_cx_expr *e, wasmicc_span sp);
void cx_error_no_ctor(
    cx_parser *p, const wasmicc_cx_type *rec, wasmicc_cx_expr *const *args, size_t acnt, int allow_explicit, wasmicc_span sp);
wasmicc_cx_member *cx_select_class_ctor_ex(
    cx_parser *p, const wasmicc_cx_type *rec, wasmicc_cx_expr ***io_args, size_t *io_acnt,
    int allow_explicit, int std_only, wasmicc_span sp);
wasmicc_cx_member *cx_find_list_ctor(
    cx_parser *p, const wasmicc_cx_type *rec, wasmicc_cx_expr **args, size_t acnt,
    int allow_explicit, const wasmicc_cx_type **out_elem, wasmicc_span sp);
void cx_add_default_args(
    cx_parser *p, const wasmicc_cx_type *fty, const wasmicc_cx_sym *sym, wasmicc_cx_expr ***io_args, size_t *io_acnt);
int cx_can_convert(cx_parser *p, wasmicc_cx_expr *arg, const wasmicc_cx_type *dst);
const wasmicc_cx_type *cx_pick_guide(
    cx_parser *p, cx_template_def *guides, wasmicc_cx_expr *const *args, size_t acnt, wasmicc_span sp);
wasmicc_cx_sym *cx_find_conv_to_class(
    cx_parser *p, const wasmicc_cx_type *ty, wasmicc_cx_expr *arg, int allow_explicit, wasmicc_span sp);
wasmicc_cx_member *cx_select_class_ctor(
    cx_parser *p, const wasmicc_cx_type *rec, wasmicc_cx_expr ***io_args, size_t *io_acnt, wasmicc_span sp);
wasmicc_cx_expr *cx_coerce_overload_for_target(
    cx_parser *p, wasmicc_cx_expr *e, const wasmicc_cx_type *target_ty);
int cx_is_lvalue_expr(const wasmicc_cx_expr *e);
wasmicc_cx_expr *cx_bind_ref_arg(
    cx_parser *p, const wasmicc_cx_type *ref_ty, wasmicc_cx_expr *rhs, wasmicc_span sp);
wasmicc_cx_expr *cx_materialize_braced_arg(
    cx_parser *p, const wasmicc_cx_expr *b, const wasmicc_cx_type *target_ty);
wasmicc_cx_expr *cx_finish_call(cx_parser *p, wasmicc_cx_expr *call);
wasmicc_cx_expr *cx_apply_conv_op(
    cx_parser *p, wasmicc_cx_sym *conv_sym, wasmicc_cx_expr *obj, wasmicc_span sp);
wasmicc_cx_expr *cx_resolve_and_build_call_tmpl(
    cx_parser *p, wasmicc_cx_sym *const *in_cands, size_t in_cnt,
    void *tmpl_cands, const wasmicc_cx_targ_desc *exp_targs, size_t exp_cnt,
    wasmicc_cx_expr *bound_this, const wasmicc_cx_type *obj_ty, int obj_is_lval,
    int is_qualified, wasmicc_cx_expr **raw_args, size_t raw_acnt, wasmicc_span sp);
wasmicc_cx_expr *cx_convert_arg(cx_parser *p, const wasmicc_cx_type *pt, wasmicc_cx_expr *a);
wasmicc_cx_expr *cx_resolve_and_build_call(
    cx_parser *p, wasmicc_cx_sym *const *cands, size_t cand_cnt,
    wasmicc_cx_expr *bound_this, const wasmicc_cx_type *obj_ty, int obj_is_lval,
    wasmicc_cx_expr **raw_args, size_t raw_acnt, wasmicc_span sp);
wasmicc_cx_expr *cx_try_overloaded_op(
    cx_parser *p, const char *opname, wasmicc_cx_expr **args, size_t acnt, wasmicc_span sp);
wasmicc_cx_expr *cx_coerce_for_target(
    cx_parser *p, const wasmicc_cx_type *dst_ty, wasmicc_cx_expr *e, wasmicc_span sp);
wasmicc_cx_expr *cx_coerce_contextual_bool(cx_parser *p, wasmicc_cx_expr *e, wasmicc_span sp);
const char *cx_binop_to_opname(wasmicc_c_binop op);

/* cpp_template.c */
int cx_skip_tmpl_angle_pos(const cx_parser *p, size_t start_lt, size_t *out_after);
int cx_skip_tmpl_angles(const cx_parser *p, size_t start_lt, size_t *out_after, int *half);
int cx_parse_tmpl_arg_list(
    cx_parser *p, const cx_template_def *td,
    wasmicc_cx_targ_desc **out_args, size_t *out_cnt, wasmicc_span sp);
int cx_parse_guide(cx_parser *p, cx_tparam *params, size_t pcnt);
void cx_inst_enter(
    cx_parser *p, cx_inst_ctx *ctx, cx_namespace *ns, const wasmicc_cx_type *cls, cx_soft_mode mode);
int cx_inst_leave(cx_parser *p, const cx_inst_ctx *ctx);
void cx_bind_fn_pack(cx_parser *p, const cx_declarator *decl, wasmicc_cx_sym **params);
cx_scope *cx_push_tmpl_scope(
    cx_parser *p, const cx_template_def *td, const cx_tparam *params, size_t pcnt,
    const wasmicc_cx_targ_desc *args, size_t acnt, wasmicc_span sp);
void cx_bind_tparam(
    cx_parser *p, const cx_tparam *tp, const wasmicc_cx_targ_desc *arg, wasmicc_span sp);
int cx_parse_tmpl_default(
    cx_parser *p, const cx_template_def *td, size_t idx, const wasmicc_cx_targ_desc *args,
    wasmicc_cx_targ_desc *out, wasmicc_span sp);
void cx_parse_tmpl_signature(
    cx_parser *p, const cx_template_def *td, cx_decl_specs *ds, cx_declarator *decl, int *out_const, int *out_rq);
void cx_init_class_info(cx_parser *p, wasmicc_cx_type *ty, int is_class);
void cx_complete_class(cx_parser *p, const wasmicc_cx_type *ty, wasmicc_span sp);
int cx_require_class(cx_parser *p, const wasmicc_cx_type *ty, wasmicc_span sp);
wasmicc_cx_type *cx_instantiate_class_template(
    cx_parser *p, cx_template_def *td, const wasmicc_cx_targ_desc *args, size_t acnt, wasmicc_span sp);
wasmicc_cx_sym *cx_declare_func_template(
    cx_parser *p, cx_template_def *td, const wasmicc_cx_targ_desc *args, size_t acnt, wasmicc_span sp);
void cx_complete_fn(cx_parser *p, wasmicc_cx_sym *sym);
cx_fn_body *cx_new_fn_body(const cx_parser *p);
void cx_use_fn(cx_parser *p, wasmicc_cx_sym *sym, wasmicc_span sp);
void cx_complete_used_fns(cx_parser *p, const wasmicc_cx_tu *tu);
wasmicc_cx_type *cx_parse_and_instantiate_tmpl_type(
    cx_parser *p, cx_template_def *td, wasmicc_span sp);
wasmicc_cx_sym *cx_instantiate_var_template(
    cx_parser *p, cx_template_def *td, const wasmicc_cx_targ_desc *args, size_t acnt, wasmicc_span sp);
void cx_parse_template_decl(cx_parser *p, wasmicc_cx_tu *tu, size_t *tu_cap);
void cx_parse_template_in_class(cx_parser *p, wasmicc_cx_type *rec, wasmicc_cx_access access);
const wasmicc_cx_type *cx_deduce_auto_type(
    cx_parser *p, const cx_decl_specs *ds, const wasmicc_cx_type *decl_ty, const wasmicc_cx_expr *init);

/* cpp_deduce.c */
int cx_targ_equal(const wasmicc_cx_targ_desc *a, const wasmicc_cx_targ_desc *b);
int cx_targs_equal(
    const wasmicc_cx_targ_desc *a, size_t acnt, const wasmicc_cx_targ_desc *b, size_t bcnt);
int cx_type_is_dependent(const wasmicc_cx_type *t);
int cx_targ_is_dependent(const wasmicc_cx_targ_desc *a);
int cx_range_is_dependent(const cx_parser *p, size_t start, size_t end);
size_t cx_skip_tmpl_arg(const cx_parser *p, size_t start, int *out_half_gt);
void cx_bind_placeholder(cx_parser *p, const cx_tparam *tp, size_t idx, wasmicc_span sp);
cx_scope *cx_push_placeholder_scope(
    cx_parser *p, const cx_template_def *td, const cx_tparam *params, size_t pcnt,
    const wasmicc_cx_targ_desc *exp_args, size_t exp_cnt, wasmicc_span sp);
int cx_match_spec_pattern(
    cx_parser *p, cx_template_def *primary, const cx_tmpl_spec *spec,
    const wasmicc_cx_targ_desc *concrete, size_t ccnt,
    wasmicc_cx_targ_desc **out_deduced, int *out_score, wasmicc_span sp);
/* Why a function template gives no function for a call. */
typedef enum cx_deduce_reason {
    CXFAIL_TYPES = 0, /* no other reason: the types it makes are not valid */
    CXFAIL_TARGS,     /* more template arguments than parameters: high */
    CXFAIL_COUNT,     /* the number of arguments: low to high, or no limit when is_open */
    CXFAIL_ARG,       /* argument at does not have the form of type first */
    CXFAIL_CLASH,     /* parameter name would be both first and second */
    CXFAIL_UNKNOWN    /* nothing tells what parameter name is */
} cx_deduce_reason;

typedef struct cx_deduce_fail {
    cx_deduce_reason kind;
    size_t at, low, high;
    int is_open;
    const char *name;
    const wasmicc_cx_type *first, *second;
} cx_deduce_fail;

int cx_deduce_func_template(
    cx_parser *p, cx_template_def *td,
    const wasmicc_cx_targ_desc *exp_args, size_t exp_cnt,
    wasmicc_cx_expr *const *raw_args, size_t raw_acnt,
    wasmicc_cx_targ_desc **out_args, size_t *out_cnt, cx_deduce_fail *why, wasmicc_span sp);
int cx_deduce_from_func_type(
    cx_parser *p, cx_template_def *td, const wasmicc_cx_targ_desc *exp_args, size_t exp_cnt,
    const wasmicc_cx_type *fty, wasmicc_cx_targ_desc **out_args, size_t *out_cnt, wasmicc_span sp);
int cx_tmpl_differ(cx_parser *p, const cx_template_def *a, const cx_template_def *b);
int cx_tmpl_compare(cx_parser *p, const cx_template_def *a, const cx_template_def *b, size_t nargs);
int cx_resolve_nontype_type(
    cx_parser *p, const cx_template_def *td, size_t idx, const wasmicc_cx_targ_desc *args,
    size_t acnt, const wasmicc_cx_type **out, wasmicc_span sp);
const wasmicc_cx_type *cx_deduce_ctad_class(
    cx_parser *p, cx_template_def *td, wasmicc_cx_expr **cargs, size_t cacnt, int listed, wasmicc_span sp);

/* cpp_class.c */
int cx_type_strict_equal(const wasmicc_cx_type *a, const wasmicc_cx_type *b);
int cx_is_trivially_destructible_ty(const wasmicc_cx_type *t);
int cx_is_own_field(const wasmicc_cx_type *t, const wasmicc_cx_member *m);
int cx_default_is_trivial(const wasmicc_cx_type *t);
int cx_known_fact(const wasmicc_cx_type *ty, int fact, int *out);
int cx_keep_fact(const wasmicc_cx_type *ty, int fact, int value);
int cx_is_trivially_copyable_ty(const wasmicc_cx_type *t);
wasmicc_cx_member *cx_add_class_member(cx_parser *p, wasmicc_cx_class_info *ci);
wasmicc_cx_expr *cx_emit_vptr_store_expr(
    cx_parser *p, wasmicc_cx_expr *this_ptr, const wasmicc_cx_type *rec, wasmicc_span sp);
wasmicc_cx_expr *cx_emit_virtual_call_expr(
    cx_parser *p, int vslot, const wasmicc_cx_type *fty, wasmicc_cx_expr **args, size_t acnt, wasmicc_span sp);
int cx_type_is_record(const wasmicc_cx_type *ty);
int cx_is_derived(cx_parser *p, const wasmicc_cx_type *derived, const wasmicc_cx_type *base);
void cx_build_class_vtable(cx_parser *p, wasmicc_cx_type *rec, int has_vt, wasmicc_span sp);
void cx_ensure_implicit_dtor(cx_parser *p, wasmicc_cx_type *rec, wasmicc_span sp);
uint32_t cx_compute_base_offset(const wasmicc_cx_type *derived, const wasmicc_cx_type *base);
uint32_t cx_compute_member_offset_in_class(const wasmicc_cx_type *rec, const char *name);
void cx_collect_hierarchy_methods(
    const wasmicc_cx_type *rec, const char *name,
    wasmicc_cx_sym ***cands, size_t *cnt, size_t *cap, wasmicc_arena *arena);
void cx_populate_implicit_dtor_body(cx_parser *p, wasmicc_cx_type *rec, wasmicc_span sp);
void cx_emit_ctor_prologue(
    cx_parser *p, wasmicc_cx_type *rec, wasmicc_cx_sym *this_sym,
    size_t init_start, size_t init_end, wasmicc_cx_expr *base_call,
    wasmicc_cx_stmt ***stmts, size_t *cnt, size_t *cap, wasmicc_span sp);
wasmicc_cx_member *cx_inherited_ctor(
    cx_parser *p, const wasmicc_cx_type *rec, const wasmicc_cx_member *from, wasmicc_span sp);
wasmicc_cx_member *cx_inherited_from_tmpl(
    cx_parser *p, const wasmicc_cx_type *rec, const wasmicc_cx_member *from, const cx_template_def *td, wasmicc_span sp);
void cx_write_inherited_ctor(cx_parser *p, const cx_fn_body *b);
void cx_inherit_ctors(cx_parser *p, wasmicc_cx_type *rec, wasmicc_span sp);
void cx_drop_hidden_members(wasmicc_cx_class_info *ci);
int cx_lacks_default_ctor(cx_parser *p, const wasmicc_cx_type *t);
int cx_parts_lack_default_ctor(cx_parser *p, const wasmicc_cx_type *t);
void cx_ensure_implicit_ctor(cx_parser *p, wasmicc_cx_type *rec, wasmicc_span sp);
int cx_type_needs_copy_move_ctor(const wasmicc_cx_type *ty, int is_move);

uint32_t cx_data_size(const wasmicc_cx_type *t);
void cx_layout_class(
    cx_parser *p, wasmicc_cx_type *ty, wasmicc_c_field *fields, const wasmicc_cx_type **types, size_t count);

/* What a copy or move of one part of an object uses. */
typedef enum cx_special_op { CXOP_COPY_INIT, CXOP_MOVE_INIT, CXOP_COPY_ASSIGN, CXOP_MOVE_ASSIGN } cx_special_op;

const wasmicc_cx_member *cx_find_special(const wasmicc_cx_type *rec, cx_special_op op, int by_rref);
int cx_copy_is_trivial(const wasmicc_cx_type *t, cx_special_op op);
int cx_lives_with(const wasmicc_cx_type *rec, const wasmicc_cx_member *m);
int cx_type_is_nontrivial(const wasmicc_cx_type *ty);
int cx_is_bits(const wasmicc_cx_expr *place);
int cx_check_pointee_size(cx_parser *p, const wasmicc_cx_type *t, wasmicc_span sp);
wasmicc_cx_expr *cx_make_xvalue_wrap(cx_parser *p, wasmicc_cx_expr *lval, wasmicc_span sp);
wasmicc_cx_expr *cx_object_of_rvalue(cx_parser *p, wasmicc_cx_expr *e, wasmicc_span sp);
int cx_holds_list(const wasmicc_cx_type *ty);
void cx_ensure_implicit_special_members(cx_parser *p, wasmicc_cx_type *rec, wasmicc_span sp);
wasmicc_cx_member *cx_match_class_ctor_decl(const wasmicc_cx_type *rec, const wasmicc_cx_type *fty);
wasmicc_cx_member *cx_match_class_method_decl(
    const wasmicc_cx_type *rec, const char *name, const wasmicc_cx_type *fty,
    int is_const_m, int rq, int is_conv);
void cx_default_member(cx_parser *p, wasmicc_cx_type *rec, wasmicc_cx_member *m, wasmicc_span sp);
void cx_need_named_assign(cx_parser *p, const wasmicc_cx_type *rec, const char *name, wasmicc_span sp);
void cx_write_special_body(cx_parser *p, const cx_fn_body *b);

/* cpp_elab.c */
const char *cx_fmt_temp_name(cx_parser *p, const char *prefix, uint32_t id);
wasmicc_cx_sym *cx_get_rt_atexit(cx_parser *p);
void cx_add_init_stmt(cx_parser *p, wasmicc_cx_stmt *s);
wasmicc_cx_expr *cx_make_call_expr(
    cx_parser *p, wasmicc_cx_sym *fn, wasmicc_cx_expr **args, size_t acnt, wasmicc_span sp);
wasmicc_cx_expr *cx_make_addr_of(cx_parser *p, wasmicc_cx_expr *lv, wasmicc_span sp);
wasmicc_cx_expr *cx_as_object(cx_parser *p, wasmicc_cx_expr *e);
wasmicc_cx_expr *cx_adjust_ptr_offset(
    cx_parser *p, wasmicc_cx_expr *ptr, const wasmicc_cx_type *target_ptr_ty, int32_t delta, wasmicc_span sp);
wasmicc_cx_expr *cx_step_to_owner_expr(
    cx_parser *p, wasmicc_cx_expr *base_expr, int is_arrow, const wasmicc_cx_type *derived_ty,
    const wasmicc_cx_type *target_owner, wasmicc_span sp);
wasmicc_cx_stmt *cx_emit_dtor_call_stmt(
    cx_parser *p, wasmicc_cx_expr *addr_expr, const wasmicc_cx_type *ty, wasmicc_span sp);
void cx_register_scope_dtor(cx_parser *p, wasmicc_cx_sym *sym, const wasmicc_cx_type *ty);
void cx_emit_dtor_var_list(
    cx_parser *p, const cx_scope *s, wasmicc_cx_stmt ***stmts, size_t *cnt, size_t *cap, wasmicc_span sp);
int cx_has_active_dtors_to_func(const cx_parser *p);
wasmicc_cx_stmt *cx_unless_nrvo(cx_parser *p, const wasmicc_cx_sym *sym, wasmicc_cx_stmt *s);
void cx_emit_unwind_dtors_skip(
    cx_parser *p, int target_mask, const wasmicc_cx_sym *returned,
    wasmicc_cx_stmt ***stmts, size_t *cnt, size_t *cap, wasmicc_span sp);
void cx_emit_unwind_dtors(
    cx_parser *p, int target_mask, wasmicc_cx_stmt ***stmts, size_t *cnt, size_t *cap, wasmicc_span sp);
wasmicc_cx_expr *cx_make_ctor_call_with_this(
    cx_parser *p, wasmicc_cx_sym *ctor_sym, const wasmicc_cx_type *ctor_ty,
    wasmicc_cx_expr *this_ptr, wasmicc_cx_expr **args, size_t acnt, wasmicc_span sp);
wasmicc_cx_sym *cx_synth_global_dtor_fn(
    cx_parser *p, wasmicc_cx_sym *var_sym, const wasmicc_cx_type *ty, wasmicc_span sp);
int cx_is_static_init_const(const wasmicc_cx_expr *e);

/* cpp_outside.c */
int cx_at_outside_name(const cx_parser *p, size_t *end);
int cx_at_member_star(const cx_parser *p, size_t pos, size_t *end);
const wasmicc_cx_type *cx_qualifier_class(cx_parser *p, size_t end);
int cx_repeats_qualifier(const cx_parser *p, size_t end);
void cx_save_place(const cx_parser *p, cx_place *pl);
void cx_restore_place(cx_parser *p, const cx_place *pl);
void cx_enter_place(cx_parser *p, cx_namespace *ns, wasmicc_cx_type *rec);
int cx_enter_qualifier(cx_parser *p, size_t end, cx_namespace **out_ns, wasmicc_cx_type **out_rec);
int cx_define_special_outside(cx_parser *p);
int cx_define_member_outside(cx_parser *p, cx_decl_specs *ds, cx_declarator *decl);
void cx_define_waiting_vars(cx_parser *p, cx_template_def *td);
int cx_is_extern_template(const cx_parser *p, const cx_template_def *td);
int cx_find_special_outside(cx_parser *p, wasmicc_cx_type **out_rec, cx_declarator *decl, wasmicc_cx_sym **out);
int cx_find_outside_name(const cx_parser *p, size_t start, cx_outside_name *out);
cx_template_def *cx_find_qualifier_template(
    cx_parser *p, size_t start, size_t end, const cx_tparam *params, size_t pcnt, int any,
    size_t *pat_start, size_t *pat_end);
cx_template_def *cx_outside_holder(const wasmicc_cx_type *rec, const char *name, int is_ctor);

/* cpp_new.c */
int cx_is_alloc_name(const char *name);
void cx_declare_alloc_fns(cx_parser *p);
wasmicc_cx_expr *cx_parse_new(cx_parser *p, int global, wasmicc_span sp);
wasmicc_cx_expr *cx_parse_delete(cx_parser *p, int global, wasmicc_span sp);
wasmicc_cx_sym *cx_make_deleting_dtor(cx_parser *p, const wasmicc_cx_type *rec, wasmicc_span sp);

/* cpp_traits.c */
int cx_is_destructible_ty(const wasmicc_cx_type *t);
int cx_is_aggregate_ty(const wasmicc_cx_type *t);
int cx_is_empty_ty(const wasmicc_cx_type *t);
int cx_is_pod_ty(const wasmicc_cx_type *t);
int cx_shares_first(const wasmicc_cx_type *t, const wasmicc_cx_type *base);
int cx_needs_value(const wasmicc_cx_type *t);
wasmicc_cx_expr *cx_parse_type_trait(cx_parser *p);

/* cpp_init.c */
wasmicc_cx_sym *cx_new_local(cx_parser *p, const char *prefix, const wasmicc_cx_type *ty);
wasmicc_cx_expr *cx_ident_of(cx_parser *p, wasmicc_cx_sym *sym, wasmicc_span sp);
wasmicc_cx_expr *cx_int_lit(cx_parser *p, int64_t v, const wasmicc_cx_type *ty, wasmicc_span sp);
wasmicc_cx_expr *cx_this_expr(cx_parser *p, wasmicc_span sp);
wasmicc_cx_expr *cx_name_expr(cx_parser *p, const char *name, wasmicc_span sp);
wasmicc_cx_expr *cx_assign_expr(cx_parser *p, wasmicc_cx_expr *lhs, wasmicc_cx_expr *rhs, wasmicc_span sp);
void cx_append_expr(cx_parser *p, const cx_stmt_list *out, wasmicc_cx_expr *e, wasmicc_span sp);
wasmicc_cx_stmt *cx_var_decl(cx_parser *p, wasmicc_cx_sym *sym, wasmicc_cx_expr *init, wasmicc_span sp);
wasmicc_cx_expr *cx_stmt_expr(
    cx_parser *p, wasmicc_cx_stmt **stmts, size_t cnt, wasmicc_cx_expr *value, wasmicc_span sp);
int cx_is_class_prvalue(const wasmicc_cx_expr *e);
wasmicc_cx_expr *cx_take_prvalue(cx_parser *p, wasmicc_cx_expr *e);
void cx_swap_temps(cx_parser *p, size_t left, size_t right, size_t end);
wasmicc_cx_expr *cx_own_result(cx_parser *p, wasmicc_cx_expr *e);
void cx_finish_temps(cx_parser *p, size_t mark, const cx_stmt_list *out, size_t start, wasmicc_span sp);
wasmicc_cx_expr *cx_wrap_full_expr_temps(
    cx_parser *p, wasmicc_cx_expr *expr, size_t mark, int discard, wasmicc_span sp);
void cx_extend_temp(cx_parser *p, const wasmicc_cx_expr *init);
void cx_extend_list_arrays(cx_parser *p, size_t mark);
int cx_has_default_init(const wasmicc_cx_type *t);
int cx_type_is_plain(const wasmicc_cx_type *t);
wasmicc_cx_expr *cx_element_of(cx_parser *p, wasmicc_cx_expr *arr, wasmicc_cx_expr *idx, wasmicc_span sp);
void cx_append_loop(
    cx_parser *p, const cx_stmt_list *out, wasmicc_cx_sym *at, uint64_t first, wasmicc_cx_expr *limit,
    cx_stmt_list *body, size_t *body_cap, wasmicc_span sp);
wasmicc_cx_expr *cx_assign_data(cx_parser *p, wasmicc_cx_expr *lhs, wasmicc_cx_expr *rhs, wasmicc_span sp);
void cx_copy_block(
    cx_parser *p, const cx_stmt_list *out, wasmicc_cx_expr *dst, wasmicc_cx_expr *src, wasmicc_span sp);
void cx_init_elements(
    cx_parser *p, const cx_stmt_list *out, wasmicc_cx_expr *arr, uint64_t first, wasmicc_cx_expr *limit,
    wasmicc_cx_expr *src, cx_init_form form, wasmicc_span sp);
void cx_init_object(
    cx_parser *p, const cx_stmt_list *out, wasmicc_cx_expr *obj,
    wasmicc_cx_expr **args, size_t acnt, cx_init_form form, wasmicc_span sp);
wasmicc_cx_expr *cx_make_object(
    cx_parser *p, const wasmicc_cx_type *ty, wasmicc_cx_expr **args, size_t acnt, cx_init_form form, wasmicc_span sp);
void cx_init_variable(
    cx_parser *p, const cx_stmt_list *out, wasmicc_cx_sym *sym,
    wasmicc_cx_expr **args, size_t acnt, cx_init_form form, wasmicc_span sp);
void cx_init_member_default(
    cx_parser *p, const cx_stmt_list *out, wasmicc_cx_expr *part, wasmicc_cx_expr *di,
    wasmicc_cx_sym *this_sym, wasmicc_span sp);
const wasmicc_cx_type *cx_complete_array(
    cx_parser *p, const wasmicc_cx_type *ty, wasmicc_cx_expr **args, size_t acnt);
wasmicc_cx_expr *cx_init_static(
    cx_parser *p, const cx_stmt_list *out, wasmicc_cx_sym *sym,
    wasmicc_cx_expr **args, size_t acnt, cx_init_form form, wasmicc_span sp);
wasmicc_cx_expr *cx_list_value(cx_parser *p, const wasmicc_cx_expr *list, wasmicc_span sp);
const wasmicc_cx_type *cx_complete_decl_type(
    cx_parser *p, const cx_decl_specs *ds, const wasmicc_cx_type *ty,
    wasmicc_cx_expr ***io_args, size_t *io_acnt, cx_init_form *io_form, wasmicc_span sp);
const wasmicc_cx_type *cx_const_object(cx_parser *p, const wasmicc_cx_type *ty);
wasmicc_cx_expr *cx_record_constant(
    cx_parser *p, wasmicc_cx_sym *sym, wasmicc_cx_expr *init, const cx_stmt_list *out, size_t start, wasmicc_span sp);
void cx_init_local_static(
    cx_parser *p, const cx_stmt_list *out, wasmicc_cx_sym *sym,
    wasmicc_cx_expr **args, size_t acnt, cx_init_form form, size_t mark, wasmicc_span sp);
wasmicc_cx_expr *cx_outer_constant(cx_parser *p, wasmicc_cx_sym *sym, wasmicc_span sp);
void cx_declare_global(cx_parser *p, wasmicc_cx_sym *sym, wasmicc_span sp);
void cx_define_global(
    cx_parser *p, wasmicc_cx_sym *sym, wasmicc_cx_expr **args, size_t acnt, cx_init_form form, wasmicc_span sp);
void cx_add_static_object(cx_parser *p, wasmicc_cx_sym *sym, wasmicc_cx_expr *init, wasmicc_span sp);
void cx_register_exit_dtor(cx_parser *p, const cx_stmt_list *out, wasmicc_cx_sym *sym, wasmicc_span sp);
const wasmicc_cx_type *cx_std_class(
    cx_parser *p, const char *name, const wasmicc_cx_targ_desc *args, size_t acnt, wasmicc_span sp);
int cx_is_std_class(const cx_parser *p, const wasmicc_cx_type *ty, const char *name);
const wasmicc_cx_type *cx_init_list_of(cx_parser *p, const wasmicc_cx_type *elem, wasmicc_span sp);
wasmicc_cx_stmt *cx_emit_object_init_stmts_ex(
    cx_parser *p, wasmicc_cx_expr *obj_addr, const wasmicc_cx_type *ty,
    wasmicc_cx_expr **args, size_t acnt, int allow_explicit, wasmicc_span sp);
wasmicc_cx_stmt *cx_emit_object_init_stmts(
    cx_parser *p, wasmicc_cx_expr *obj_addr, const wasmicc_cx_type *ty,
    wasmicc_cx_expr **args, size_t acnt, wasmicc_span sp);
int cx_is_init_list_type(const wasmicc_cx_type *ty, const wasmicc_cx_type **out_elem);
wasmicc_cx_expr *cx_build_initializer_list_expr(
    cx_parser *p, const wasmicc_cx_type *il_ty, const wasmicc_cx_type *elem_ty,
    wasmicc_cx_expr *const *elems, size_t ecnt, wasmicc_span sp);

#endif /* WASMICC_CPP_INTERNAL_H */
