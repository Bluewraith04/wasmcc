#ifndef WASMCC_CPP_TREE_H
#define WASMCC_CPP_TREE_H

#include "c_ast.h"
#include "cpp_types.h"
#include "source/arena.h"
#include "source/source.h"

#include <stddef.h>
#include <stdint.h>

typedef struct wasmcc_cx_stmt wasmcc_cx_stmt;

typedef enum wasmcc_cx_sym_kind {
    WASMCC_CXSYM_LOCAL = 0,
    WASMCC_CXSYM_PARAM,
    WASMCC_CXSYM_GLOBAL,
    WASMCC_CXSYM_FUNC,
    WASMCC_CXSYM_TYPEDEF,
    WASMCC_CXSYM_ENUM_CONST
} wasmcc_cx_sym_kind;

/* A pointer inside constant data: the address of sym or lit plus addend. */
typedef struct wasmcc_cx_const_ref {
    uint32_t offset;
    const struct wasmcc_cx_sym *sym;
    const struct wasmcc_cx_expr *lit;
    uint32_t addend;
} wasmcc_cx_const_ref;

/* The bytes of a constexpr object, for constant expressions that use it. */
typedef struct wasmcc_cx_const_data {
    uint8_t *bytes;
    uint8_t *state; /* what is known about each byte */
    uint32_t size;
    wasmcc_cx_const_ref *refs;
    size_t ref_count;
} wasmcc_cx_const_data;

struct wasmcc_cx_sym {
    const char *name;
    const char *mangled_name;
    const char *debug_type; /* the text of its type for debug data, else NULL */
    const wasmcc_cx_type *type;
    wasmcc_cx_sym_kind kind;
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
    const wasmcc_cx_type *owner_class;
    int has_const_int;
    int64_t const_int_val;
    const wasmcc_cx_const_data *const_data; /* the value of a constexpr object, when it is known */
    const wasmcc_cx_const_data *start_data; /* the value of a const object that is known before the program starts */
    int is_list_array; /* holds the values of an initializer list with static storage */
    struct wasmcc_cx_sym *static_copy; /* holds a local constant for the functions inside its own, else NULL */
    const struct wasmcc_cx_decl *constexpr_decl;
    int64_t enum_val;
    wasmcc_cx_access access; /* of an enumerator of a class */
    const wasmcc_cx_type *binding_type; /* what decltype gives for a structured binding, else NULL */
    uint32_t explicit_align; /* from alignas, else 0 */
    wasmcc_span span;
    wasmcc_cx_expr **default_args;
    size_t default_arg_count;
    void *fn_body; /* the frontend's record for a body parsed on first use */
    int is_defined;       /* a function or variable of a namespace whose definition was seen */
    int is_declared;      /* the file's declaration list has it */
    int is_used;          /* code that is kept refers to it */
    int is_elided;        /* a temporary that is built directly in the object it initialises */
    int nrvo;             /* a local built in the caller's result: 1 = yes, -1 = cannot be */
    const struct wasmcc_cx_expr *home; /* elaboration: the object this one is built in */
    wasmcc_c_sym *c_sym; /* populated during elaboration */
};

typedef enum wasmcc_cx_expr_kind {
    WASMCC_CXEXPR_INT_LIT = 0,
    WASMCC_CXEXPR_FLOAT_LIT,
    WASMCC_CXEXPR_STR_LIT,
    WASMCC_CXEXPR_IDENT,
    WASMCC_CXEXPR_UNARY,
    WASMCC_CXEXPR_BINARY,
    WASMCC_CXEXPR_TERNARY,
    WASMCC_CXEXPR_CAST,
    WASMCC_CXEXPR_SIZEOF_TYPE,
    WASMCC_CXEXPR_SIZEOF_EXPR,
    WASMCC_CXEXPR_CALL,
    WASMCC_CXEXPR_INDEX,
    WASMCC_CXEXPR_MEMBER,
    WASMCC_CXEXPR_VA_START,
    WASMCC_CXEXPR_VA_ARG,
    WASMCC_CXEXPR_VA_END,
    WASMCC_CXEXPR_VA_COPY,
    WASMCC_CXEXPR_INIT_LIST,
    WASMCC_CXEXPR_BUILTIN_TRAP,
    WASMCC_CXEXPR_BUILTIN_MEM_SIZE,
    WASMCC_CXEXPR_BUILTIN_MEM_GROW,
    WASMCC_CXEXPR_BUILTIN_MEM_COPY,
    WASMCC_CXEXPR_BUILTIN_MEM_FILL,
    WASMCC_CXEXPR_BUILTIN_FP,
    WASMCC_CXEXPR_MAT_TEMP,
    WASMCC_CXEXPR_STMT_EXPR,
    WASMCC_CXEXPR_RET_SLOT, /* the object a function returns, which its caller provides */
    WASMCC_CXEXPR_DEFERRED, /* a default argument or initialiser parsed again at each use */
    WASMCC_CXEXPR_BRACED_INIT,
    WASMCC_CXEXPR_OVERLOAD_SET
} wasmcc_cx_expr_kind;

typedef struct wasmcc_cx_init_item {
    uint32_t offset;
    const wasmcc_c_field *field;
    const wasmcc_cx_type *target_type;
    wasmcc_cx_expr *value;
    int is_address;  /* the value is the address of value, which is a name, plus addend */
    uint32_t addend;
} wasmcc_cx_init_item;

struct wasmcc_cx_expr {
    wasmcc_cx_expr_kind kind;
    const wasmcc_cx_type *type;
    wasmcc_span span;
    int is_null_const;
    int is_xvalue;
    int is_init; /* an assignment that initialises its left side */
    int right_first; /* an assignment, whose right side is evaluated before its left side */
    int in_parens; /* written as (e), which decltype treats differently from a name */
    const struct wasmcc_cx_type *name_type; /* the declared type of a named member of an rvalue */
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
            wasmcc_cx_sym *sym;
        } ident;
        struct {
            wasmcc_c_unop op;
            wasmcc_cx_expr *operand;
        } unary;
        struct {
            wasmcc_c_binop op;
            wasmcc_cx_expr *lhs;
            wasmcc_cx_expr *rhs;
        } binary;
        struct {
            wasmcc_cx_expr *cond;
            wasmcc_cx_expr *then_expr;
            wasmcc_cx_expr *else_expr;
        } ternary;
        struct {
            const wasmcc_cx_type *target_type;
            wasmcc_cx_expr *expr;
        } cast;
        struct {
            const wasmcc_cx_type *target_type;
            wasmcc_cx_expr *expr;
        } sizeof_op;
        struct {
            wasmcc_cx_expr *callee;
            wasmcc_cx_expr **args;
            size_t arg_count;
        } call;
        struct {
            wasmcc_cx_expr *base;
            wasmcc_cx_expr *index;
        } index_op;
        struct {
            wasmcc_cx_expr *base;
            const char *field_name;
            const wasmcc_c_field *field;
            wasmcc_cx_sym *method_sym;
            int is_arrow;
            const struct wasmcc_cx_type *decl_type; /* the type the member was declared with */
        } member;
        struct {
            wasmcc_cx_expr *ap;
            wasmcc_cx_expr *arg2;
            const wasmcc_cx_type *arg_type;
        } va_op;
        struct {
            wasmcc_cx_init_item *items;
            size_t item_count;
        } init_list;
        struct {
            wasmcc_cx_expr *dst;
            wasmcc_cx_expr *src;
            wasmcc_cx_expr *len;
        } mem_op;
        struct {
            wasmcc_cx_expr *a;
            wasmcc_cx_expr *b;
            int op;
        } fp_op;
        struct {
            wasmcc_cx_expr *expr;
            const wasmcc_cx_type *val_type;
        } mat_temp;
        struct {
            wasmcc_cx_stmt **stmts;
            size_t count;
            wasmcc_cx_expr *value;
        } stmt_expr;
        struct {
            wasmcc_cx_expr **elems;
            size_t elem_count;
        } braced_init;
        void *deferred; /* the frontend's record of where the tokens are */
        struct {
            wasmcc_cx_sym **syms;
            size_t count;
            const char *fn_name;
            wasmcc_cx_expr *bound_this;
            wasmcc_cx_expr *memptr_expr;
            const wasmcc_cx_type *obj_type;
            int obj_is_lval;
            int is_qualified;
            int is_addr_of_member;
            const wasmcc_cx_type *owner_class;
            void *tmpl_cands;
            const wasmcc_cx_targ_desc *explicit_targs;
            size_t explicit_targ_count;
        } overload_set;
    } as;
};

typedef enum wasmcc_cx_stmt_kind {
    WASMCC_CXSTMT_EMPTY = 0,
    WASMCC_CXSTMT_EXPR,
    WASMCC_CXSTMT_BLOCK,
    WASMCC_CXSTMT_VAR_DECL,
    WASMCC_CXSTMT_IF,
    WASMCC_CXSTMT_WHILE,
    WASMCC_CXSTMT_DO_WHILE,
    WASMCC_CXSTMT_FOR,
    WASMCC_CXSTMT_BREAK,
    WASMCC_CXSTMT_CONTINUE,
    WASMCC_CXSTMT_RETURN,
    WASMCC_CXSTMT_SWITCH,
    WASMCC_CXSTMT_CASE,
    WASMCC_CXSTMT_LABEL,
    WASMCC_CXSTMT_GOTO
} wasmcc_cx_stmt_kind;

struct wasmcc_cx_stmt {
    wasmcc_cx_stmt_kind kind;
    wasmcc_span span;
    union {
        struct {
            wasmcc_cx_expr *expr;
        } expr_stmt;
        struct {
            wasmcc_cx_stmt **stmts;
            size_t count;
        } block;
        struct {
            wasmcc_cx_sym *sym;
            wasmcc_cx_expr *init;
        } var_decl;
        struct {
            const wasmcc_cx_sym *unless_nrvo; /* leaves the statement out when this local is built in the result */
            wasmcc_cx_expr *cond;
            wasmcc_cx_stmt *then_branch;
            wasmcc_cx_stmt *else_branch;
        } if_stmt;
        struct {
            wasmcc_cx_expr *cond;
            wasmcc_cx_stmt *body;
        } while_stmt;
        struct {
            wasmcc_cx_stmt *init;
            wasmcc_cx_expr *cond;
            wasmcc_cx_expr *step;
            wasmcc_cx_stmt *body;
        } for_stmt;
        struct {
            wasmcc_cx_expr *expr;
        } ret_stmt;
        struct {
            wasmcc_cx_expr *expr;
            wasmcc_cx_stmt *body;
            int covers_all; /* the cases name every value of the enum */
        } switch_stmt;
        struct {
            int64_t val;
            int is_default;
            wasmcc_cx_stmt *stmt;
        } case_stmt;
        struct {
            const char *name;
            wasmcc_cx_stmt *stmt;
        } label_stmt;
        struct {
            const char *label;
        } goto_stmt;
    } as;
};

typedef enum wasmcc_cx_decl_kind {
    WASMCC_CXDECL_FUNC = 0,
    WASMCC_CXDECL_GLOBAL_VAR
} wasmcc_cx_decl_kind;

typedef struct wasmcc_cx_decl {
    wasmcc_cx_decl_kind kind;
    wasmcc_cx_sym *sym;
    wasmcc_span span;
    const char *export_name;
    const char *import_module;
    const char *import_name;
    wasmcc_cx_sym **params;
    size_t param_count;
    wasmcc_cx_stmt *body;
    wasmcc_cx_expr *init;
    int is_init;
} wasmcc_cx_decl;

typedef enum wasmcc_cx_debug_kind {
    WASMCC_CXDEBUG_LANGUAGE = 0, /* type names are written as in a C++ program */
    WASMCC_CXDEBUG_CLASS = 1,
    WASMCC_CXDEBUG_ENUM = 2
} wasmcc_cx_debug_kind;

/* What tools need to show a value; cpp_debug.c describes the text of detail. */
typedef struct wasmcc_cx_debug_record {
    wasmcc_cx_debug_kind kind;
    const char *name;
    const char *detail;
} wasmcc_cx_debug_record;

typedef struct wasmcc_cx_tu {
    wasmcc_arena *arena;
    wasmcc_cx_decl **decls;
    size_t decl_count;
    wasmcc_cx_debug_record *records; /* only with debug data */
    size_t record_count;
    wasmcc_cx_sym *call_place; /* the library's variable for the place of a call of operator[], else NULL */
} wasmcc_cx_tu;

#endif /* WASMCC_CPP_TREE_H */
