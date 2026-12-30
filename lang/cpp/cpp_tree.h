#ifndef WASMICC_CPP_TREE_H
#define WASMICC_CPP_TREE_H

#include "c_ast.h"
#include "cpp_types.h"
#include "source/arena.h"
#include "source/source.h"

#include <stddef.h>
#include <stdint.h>

typedef struct wasmicc_cx_expr wasmicc_cx_expr;
typedef struct wasmicc_cx_stmt wasmicc_cx_stmt;

typedef enum wasmicc_cx_sym_kind {
    WASMICC_CXSYM_LOCAL = 0,
    WASMICC_CXSYM_PARAM,
    WASMICC_CXSYM_GLOBAL,
    WASMICC_CXSYM_FUNC,
    WASMICC_CXSYM_TYPEDEF,
    WASMICC_CXSYM_ENUM_CONST
} wasmicc_cx_sym_kind;

/* A pointer inside constant data: the address of sym or lit plus addend. */
typedef struct wasmicc_cx_const_ref {
    uint32_t offset;
    const struct wasmicc_cx_sym *sym;
    const struct wasmicc_cx_expr *lit;
    uint32_t addend;
} wasmicc_cx_const_ref;

/* The bytes of a constexpr object, for constant expressions that use it. */
typedef struct wasmicc_cx_const_data {
    uint8_t *bytes;
    uint8_t *state; /* what is known about each byte */
    uint32_t size;
    wasmicc_cx_const_ref *refs;
    size_t ref_count;
} wasmicc_cx_const_data;

typedef struct wasmicc_cx_sym {
    const char *name;
    const char *mangled_name;
    const char *debug_type; /* the text of its type for debug data, else NULL */
    const wasmicc_cx_type *type;
    wasmicc_cx_sym_kind kind;
    int is_static;
    int is_extern;
    int is_inline;
    int is_extern_c;
    int is_noreturn;
    int is_missing; /* stands for a name that nothing declares, which was reported */
    int is_constexpr;
    int is_startup; /* a function that runs before main */
    size_t declared_at; /* the token that was next then */
    int is_member_func;
    int is_const_method;
    int ref_qual; /* 0=none, 1=&, 2=&& */
    int is_explicit;
    int is_conversion;
    int is_virtual;
    int is_deleted;
    int is_tparam_nontype;
    int tparam_idx;
    int vslot; /* 1-based? no, 0-based vslot + 1 so 0 means non-virtual, or use vslot_plus1; use is_virtual + vslot */
    const wasmicc_cx_type *owner_class;
    int has_const_int;
    int64_t const_int_val;
    const wasmicc_cx_const_data *const_data; /* the value of a constexpr object, when it is known */
    const wasmicc_cx_const_data *start_data; /* the value of a const object that is known before the program starts */
    int is_list_array; /* holds the values of an initializer list with static storage */
    struct wasmicc_cx_sym *static_copy; /* holds a local constant for the functions inside its own, else NULL */
    const struct wasmicc_cx_decl *constexpr_decl;
    int64_t enum_val;
    wasmicc_cx_access access; /* of an enumerator of a class */
    const wasmicc_cx_type *binding_type; /* what decltype gives for a structured binding, else NULL */
    uint32_t explicit_align; /* from alignas, else 0 */
    wasmicc_span span;
    wasmicc_cx_expr **default_args;
    size_t default_arg_count;
    void *fn_body; /* the frontend's record for a body parsed on first use */
    int is_defined;       /* a function or variable of a namespace whose definition was seen */
    int is_declared;      /* the file's declaration list has it */
    int is_used;          /* code that is kept refers to it */
    int is_elided;        /* a temporary that is built directly in the object it initialises */
    int nrvo;             /* a local built in the caller's result: 1 = yes, -1 = cannot be */
    const struct wasmicc_cx_expr *home; /* elaboration: the object this one is built in */
    wasmicc_c_sym *c_sym; /* populated during elaboration */
} wasmicc_cx_sym;

typedef enum wasmicc_cx_expr_kind {
    WASMICC_CXEXPR_INT_LIT = 0,
    WASMICC_CXEXPR_FLOAT_LIT,
    WASMICC_CXEXPR_STR_LIT,
    WASMICC_CXEXPR_IDENT,
    WASMICC_CXEXPR_UNARY,
    WASMICC_CXEXPR_BINARY,
    WASMICC_CXEXPR_TERNARY,
    WASMICC_CXEXPR_CAST,
    WASMICC_CXEXPR_SIZEOF_TYPE,
    WASMICC_CXEXPR_SIZEOF_EXPR,
    WASMICC_CXEXPR_CALL,
    WASMICC_CXEXPR_INDEX,
    WASMICC_CXEXPR_MEMBER,
    WASMICC_CXEXPR_VA_START,
    WASMICC_CXEXPR_VA_ARG,
    WASMICC_CXEXPR_VA_END,
    WASMICC_CXEXPR_VA_COPY,
    WASMICC_CXEXPR_INIT_LIST,
    WASMICC_CXEXPR_BUILTIN_TRAP,
    WASMICC_CXEXPR_BUILTIN_MEM_SIZE,
    WASMICC_CXEXPR_BUILTIN_MEM_GROW,
    WASMICC_CXEXPR_BUILTIN_MEM_COPY,
    WASMICC_CXEXPR_BUILTIN_MEM_FILL,
    WASMICC_CXEXPR_BUILTIN_FP,
    WASMICC_CXEXPR_MAT_TEMP,
    WASMICC_CXEXPR_STMT_EXPR,
    WASMICC_CXEXPR_RET_SLOT, /* the object a function returns, which its caller provides */
    WASMICC_CXEXPR_DEFERRED, /* a default argument or initialiser parsed again at each use */
    WASMICC_CXEXPR_BRACED_INIT,
    WASMICC_CXEXPR_OVERLOAD_SET
} wasmicc_cx_expr_kind;

typedef struct wasmicc_cx_init_item {
    uint32_t offset;
    const wasmicc_c_field *field;
    const wasmicc_cx_type *target_type;
    wasmicc_cx_expr *value;
    int is_address;  /* the value is the address of value, which is a name, plus addend */
    uint32_t addend;
} wasmicc_cx_init_item;

struct wasmicc_cx_expr {
    wasmicc_cx_expr_kind kind;
    const wasmicc_cx_type *type;
    wasmicc_span span;
    int is_null_const;
    int is_xvalue;
    int is_init; /* an assignment that initialises its left side */
    int right_first; /* an assignment, whose right side is evaluated before its left side */
    int in_parens; /* written as (e), which decltype treats differently from a name */
    const struct wasmicc_cx_type *name_type; /* the declared type of a named member of an rvalue */
    union {
        struct {
            int64_t val;
            int is_open; /* a member pointer whose class is not laid out yet; its value is set when that class ends */
        } int_lit;
        struct {
            double val;
        } float_lit;
        struct {
            const char *bytes;
            size_t len;
        } str_lit;
        struct {
            wasmicc_cx_sym *sym;
        } ident;
        struct {
            wasmicc_c_unop op;
            wasmicc_cx_expr *operand;
        } unary;
        struct {
            wasmicc_c_binop op;
            wasmicc_cx_expr *lhs;
            wasmicc_cx_expr *rhs;
        } binary;
        struct {
            wasmicc_cx_expr *cond;
            wasmicc_cx_expr *then_expr;
            wasmicc_cx_expr *else_expr;
        } ternary;
        struct {
            const wasmicc_cx_type *target_type;
            wasmicc_cx_expr *expr;
        } cast;
        struct {
            const wasmicc_cx_type *target_type;
            wasmicc_cx_expr *expr;
        } sizeof_op;
        struct {
            wasmicc_cx_expr *callee;
            wasmicc_cx_expr **args;
            size_t arg_count;
        } call;
        struct {
            wasmicc_cx_expr *base;
            wasmicc_cx_expr *index;
        } index_op;
        struct {
            wasmicc_cx_expr *base;
            const char *field_name;
            const wasmicc_c_field *field;
            wasmicc_cx_sym *method_sym;
            int is_arrow;
            const struct wasmicc_cx_type *decl_type; /* the type the member was declared with */
        } member;
        struct {
            wasmicc_cx_expr *ap;
            wasmicc_cx_expr *arg2;
            const wasmicc_cx_type *arg_type;
        } va_op;
        struct {
            wasmicc_cx_init_item *items;
            size_t item_count;
        } init_list;
        struct {
            wasmicc_cx_expr *dst;
            wasmicc_cx_expr *src;
            wasmicc_cx_expr *len;
        } mem_op;
        struct {
            wasmicc_cx_expr *a;
            wasmicc_cx_expr *b;
            int op;
        } fp_op;
        struct {
            wasmicc_cx_expr *expr;
            const wasmicc_cx_type *val_type;
        } mat_temp;
        struct {
            wasmicc_cx_stmt **stmts;
            size_t count;
            wasmicc_cx_expr *value;
        } stmt_expr;
        struct {
            wasmicc_cx_expr **elems;
            size_t elem_count;
        } braced_init;
        void *deferred; /* the frontend's record of where the tokens are */
        struct {
            wasmicc_cx_sym **syms;
            size_t count;
            const char *fn_name;
            wasmicc_cx_expr *bound_this;
            wasmicc_cx_expr *memptr_expr;
            const wasmicc_cx_type *obj_type;
            int obj_is_lval;
            int is_qualified;
            int is_addr_of_member;
            const wasmicc_cx_type *owner_class;
            void *tmpl_cands;
            const wasmicc_cx_targ_desc *explicit_targs;
            size_t explicit_targ_count;
        } overload_set;
    } as;
};

typedef enum wasmicc_cx_stmt_kind {
    WASMICC_CXSTMT_EMPTY = 0,
    WASMICC_CXSTMT_EXPR,
    WASMICC_CXSTMT_BLOCK,
    WASMICC_CXSTMT_VAR_DECL,
    WASMICC_CXSTMT_IF,
    WASMICC_CXSTMT_WHILE,
    WASMICC_CXSTMT_DO_WHILE,
    WASMICC_CXSTMT_FOR,
    WASMICC_CXSTMT_BREAK,
    WASMICC_CXSTMT_CONTINUE,
    WASMICC_CXSTMT_RETURN,
    WASMICC_CXSTMT_SWITCH,
    WASMICC_CXSTMT_CASE,
    WASMICC_CXSTMT_LABEL,
    WASMICC_CXSTMT_GOTO
} wasmicc_cx_stmt_kind;

struct wasmicc_cx_stmt {
    wasmicc_cx_stmt_kind kind;
    wasmicc_span span;
    union {
        struct {
            wasmicc_cx_expr *expr;
        } expr_stmt;
        struct {
            wasmicc_cx_stmt **stmts;
            size_t count;
        } block;
        struct {
            wasmicc_cx_sym *sym;
            wasmicc_cx_expr *init;
        } var_decl;
        struct {
            const wasmicc_cx_sym *unless_nrvo; /* leaves the statement out when this local is built in the result */
            wasmicc_cx_expr *cond;
            wasmicc_cx_stmt *then_branch;
            wasmicc_cx_stmt *else_branch;
        } if_stmt;
        struct {
            wasmicc_cx_expr *cond;
            wasmicc_cx_stmt *body;
        } while_stmt;
        struct {
            wasmicc_cx_stmt *init;
            wasmicc_cx_expr *cond;
            wasmicc_cx_expr *step;
            wasmicc_cx_stmt *body;
        } for_stmt;
        struct {
            wasmicc_cx_expr *expr;
        } ret_stmt;
        struct {
            wasmicc_cx_expr *expr;
            wasmicc_cx_stmt *body;
            int covers_all; /* the cases name every value of the enum */
        } switch_stmt;
        struct {
            int64_t val;
            int is_default;
            wasmicc_cx_stmt *stmt;
        } case_stmt;
        struct {
            const char *name;
            wasmicc_cx_stmt *stmt;
        } label_stmt;
        struct {
            const char *label;
        } goto_stmt;
    } as;
};

typedef enum wasmicc_cx_decl_kind {
    WASMICC_CXDECL_FUNC = 0,
    WASMICC_CXDECL_GLOBAL_VAR
} wasmicc_cx_decl_kind;

typedef struct wasmicc_cx_decl {
    wasmicc_cx_decl_kind kind;
    wasmicc_cx_sym *sym;
    wasmicc_span span;
    const char *export_name;
    const char *import_module;
    const char *import_name;
    wasmicc_cx_sym **params;
    size_t param_count;
    wasmicc_cx_stmt *body;
    wasmicc_cx_expr *init;
    int is_init;
} wasmicc_cx_decl;

typedef enum wasmicc_cx_debug_kind {
    WASMICC_CXDEBUG_LANGUAGE = 0, /* type names are written as in a C++ program */
    WASMICC_CXDEBUG_CLASS = 1,
    WASMICC_CXDEBUG_ENUM = 2
} wasmicc_cx_debug_kind;

/* What tools need to show a value; cpp_debug.c describes the text of detail. */
typedef struct wasmicc_cx_debug_record {
    wasmicc_cx_debug_kind kind;
    const char *name;
    const char *detail;
} wasmicc_cx_debug_record;

typedef struct wasmicc_cx_tu {
    wasmicc_arena *arena;
    wasmicc_cx_decl **decls;
    size_t decl_count;
    wasmicc_cx_debug_record *records; /* only with debug data */
    size_t record_count;
    wasmicc_cx_sym *call_place; /* the library's variable for the place of a call of operator[], else NULL */
} wasmicc_cx_tu;

#endif /* WASMICC_CPP_TREE_H */
