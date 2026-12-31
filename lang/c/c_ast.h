#ifndef WASMICC_C_AST_H
#define WASMICC_C_AST_H

#include "c_type.h"
#include "source/arena.h"
#include "source/source.h"

#include <stddef.h>
#include <stdint.h>

/*
 * The C tree: what wasmicc_c_parse produces and wasmicc_c_lower consumes. Other producers build it with
 * the builders in c_build.h. What wasmicc_c_lower relies on:
 *
 * - Every expression has its result type set (the builders do this). Implicit conversions are not
 *   nodes; lowering converts from each operand's type to what the operator or context needs.
 * - Symbols: name, type and kind are required. is_static and is_extern give linkage; explicit_align
 *   raises alignment; addr_taken puts a local or parameter in memory (set by '&' and array decay);
 *   vla_len_expr gives the length of a variable-length array, and vla_outer the one its storage lies
 *   under; on a parameter vla_len_expr is only evaluated, on entry to the function. local_index is the parser's own and is
 *   not read by lowering.
 * - Locals are introduced by WASMICC_CSTMT_VAR_DECL before use; parameters by wasmicc_c_decl.params.
 *   Symbol names are the names in the output (no mangling is done here); a function or global needs a
 *   name unique in the program unless it is static.
 * - Functions: kind WASMICC_CDECL_FUNC, sym of function type, params, and a body (a block), or no body
 *   for a declaration. export_name exports it; import_module and import_name import it.
 * - Globals: kind WASMICC_CDECL_GLOBAL_VAR, with an optional constant init (an expression or init list).
 * - case statements hold their constant value; switch bodies contain them. goto names a label in the
 *   same function.
 */

typedef struct wasmicc_c_expr wasmicc_c_expr;
typedef struct wasmicc_c_stmt wasmicc_c_stmt;

typedef enum wasmicc_c_sym_kind {
    WASMICC_CSYM_LOCAL = 0,
    WASMICC_CSYM_PARAM,
    WASMICC_CSYM_GLOBAL,
    WASMICC_CSYM_FUNC,
    WASMICC_CSYM_TYPEDEF,
    WASMICC_CSYM_ENUM_CONST
} wasmicc_c_sym_kind;

typedef struct wasmicc_c_sym {
    const char *name;
    const char *type_text; /* its type for debug data when that is not taken from type, else NULL */
    const wasmicc_c_type *type;
    wasmicc_c_sym_kind kind;
    int is_static;
    int is_extern;
    int is_startup; /* a function that runs before main */
    int is_weak;
    int is_noreturn; /* a call to this function never comes back */
    int is_internal; /* made by the compiler, so no warning names it */
    int is_const;
    int is_constexpr;
    int has_const_int;
    int64_t const_int_val;
    uint32_t explicit_align;
    int addr_taken;
    uint32_t local_index;
    int64_t enum_val;
    wasmicc_c_expr *vla_len_expr;
    const struct wasmicc_c_sym *vla_outer; /* the variable-length array declared last before this one, still in scope */
    wasmicc_span span;
} wasmicc_c_sym;

typedef enum wasmicc_c_expr_kind {
    WASMICC_CEXPR_INT_LIT = 0,
    WASMICC_CEXPR_FLOAT_LIT,
    WASMICC_CEXPR_STR_LIT,
    WASMICC_CEXPR_IDENT,
    WASMICC_CEXPR_UNARY,
    WASMICC_CEXPR_BINARY,
    WASMICC_CEXPR_TERNARY,
    WASMICC_CEXPR_CAST,
    WASMICC_CEXPR_SIZEOF_TYPE,
    WASMICC_CEXPR_SIZEOF_EXPR,
    WASMICC_CEXPR_CALL,
    WASMICC_CEXPR_INDEX,
    WASMICC_CEXPR_MEMBER,
    WASMICC_CEXPR_VA_START,
    WASMICC_CEXPR_VA_ARG,
    WASMICC_CEXPR_VA_END,
    WASMICC_CEXPR_VA_COPY,
    WASMICC_CEXPR_INIT_LIST,
    WASMICC_CEXPR_COMPOUND_LIT,
    WASMICC_CEXPR_BUILTIN_MEM_SIZE,
    WASMICC_CEXPR_BUILTIN_MEM_GROW,
    WASMICC_CEXPR_BUILTIN_MEM_COPY,
    WASMICC_CEXPR_BUILTIN_MEM_FILL,
    WASMICC_CEXPR_BUILTIN_TRAP,
    WASMICC_CEXPR_BUILTIN_FP, /* one wasm float instruction: sqrt, floor, ceil, trunc, nearest, abs, copysign */
    WASMICC_CEXPR_SIMD,
    WASMICC_CEXPR_STMT_EXPR
} wasmicc_c_expr_kind;

typedef struct wasmicc_c_init_item {
    uint32_t offset;
    const wasmicc_c_field *field;
    const wasmicc_c_type *target_type;
    wasmicc_c_expr *value;
} wasmicc_c_init_item;

typedef enum wasmicc_c_unop {
    WASMICC_CUNOP_POS = 0,
    WASMICC_CUNOP_NEG,
    WASMICC_CUNOP_NOT,
    WASMICC_CUNOP_BITNOT,
    WASMICC_CUNOP_ADDR,
    WASMICC_CUNOP_DEREF,
    WASMICC_CUNOP_PRE_INC,
    WASMICC_CUNOP_PRE_DEC,
    WASMICC_CUNOP_POST_INC,
    WASMICC_CUNOP_POST_DEC
} wasmicc_c_unop;

typedef enum wasmicc_c_binop {
    WASMICC_CBIN_ADD = 0,
    WASMICC_CBIN_SUB,
    WASMICC_CBIN_MUL,
    WASMICC_CBIN_DIV,
    WASMICC_CBIN_MOD,
    WASMICC_CBIN_SHL,
    WASMICC_CBIN_SHR,
    WASMICC_CBIN_LT,
    WASMICC_CBIN_LE,
    WASMICC_CBIN_GT,
    WASMICC_CBIN_GE,
    WASMICC_CBIN_EQ,
    WASMICC_CBIN_NE,
    WASMICC_CBIN_BITAND,
    WASMICC_CBIN_BITXOR,
    WASMICC_CBIN_BITOR,
    WASMICC_CBIN_LOGAND,
    WASMICC_CBIN_LOGOR,
    WASMICC_CBIN_ASSIGN,
    WASMICC_CBIN_ADD_ASSIGN,
    WASMICC_CBIN_SUB_ASSIGN,
    WASMICC_CBIN_MUL_ASSIGN,
    WASMICC_CBIN_DIV_ASSIGN,
    WASMICC_CBIN_MOD_ASSIGN,
    WASMICC_CBIN_SHL_ASSIGN,
    WASMICC_CBIN_SHR_ASSIGN,
    WASMICC_CBIN_AND_ASSIGN,
    WASMICC_CBIN_XOR_ASSIGN,
    WASMICC_CBIN_OR_ASSIGN,
    WASMICC_CBIN_COMMA
} wasmicc_c_binop;

typedef enum wasmicc_c_simd_kind {
    WASMICC_CSIMD_UNARY = 0,
    WASMICC_CSIMD_BINARY,
    WASMICC_CSIMD_TERNARY,
    WASMICC_CSIMD_SPLAT,
    WASMICC_CSIMD_SHIFT,
    WASMICC_CSIMD_EXTRACT,
    WASMICC_CSIMD_REPLACE,
    WASMICC_CSIMD_LOAD,
    WASMICC_CSIMD_STORE,
    WASMICC_CSIMD_LOAD_LANE,
    WASMICC_CSIMD_STORE_LANE,
    WASMICC_CSIMD_CONST16,
    WASMICC_CSIMD_SHUFFLE
} wasmicc_c_simd_kind;

struct wasmicc_c_expr {
    wasmicc_c_expr_kind kind;
    const wasmicc_c_type *type;
    wasmicc_span span;
    union {
        struct {
            int64_t val;
        } int_lit;
        struct {
            double val;
        } float_lit;
        struct {
            const char *bytes;
            size_t len;
        } str_lit;
        struct {
            wasmicc_c_sym *sym;
        } ident;
        struct {
            wasmicc_c_unop op;
            wasmicc_c_expr *operand;
        } unary;
        struct {
            wasmicc_c_binop op;
            wasmicc_c_expr *lhs;
            wasmicc_c_expr *rhs;
        } binary;
        struct {
            wasmicc_c_expr *cond;
            wasmicc_c_expr *then_expr;
            wasmicc_c_expr *else_expr;
        } ternary;
        struct {
            const wasmicc_c_type *target_type;
            wasmicc_c_expr *expr;
        } cast;
        struct {
            const wasmicc_c_type *target_type;
            wasmicc_c_expr *expr;
        } sizeof_op;
        struct {
            wasmicc_c_expr *callee;
            wasmicc_c_expr **args;
            size_t arg_count;
        } call;
        struct {
            wasmicc_c_expr *base;
            wasmicc_c_expr *index;
        } index_op;
        struct {
            wasmicc_c_expr *base;
            const wasmicc_c_field *field;
            int is_arrow;
        } member;
        struct {
            wasmicc_c_expr *ap;
            wasmicc_c_expr *arg2;
            const wasmicc_c_type *arg_type;
        } va_op;
        struct {
            wasmicc_c_init_item *items;
            size_t item_count;
        } init_list;
        struct {
            const wasmicc_c_type *target_type;
            wasmicc_c_expr *init;
        } compound_lit;
        struct {
            wasmicc_c_expr *dst;
            wasmicc_c_expr *src;
            wasmicc_c_expr *len;
        } mem_op;
        struct {
            wasmicc_c_expr *a;
            wasmicc_c_expr *b; /* second operand (copysign) or NULL */
            int op;            /* 0 sqrt, 1 floor, 2 ceil, 3 trunc, 4 rint, 5 nearbyint, 6 fabs, 7 copysign */
        } fp_op;
        struct {
            wasmicc_c_simd_kind kind;
            uint16_t sub_op;
            uint8_t align_log2;
            uint8_t lane;
            wasmicc_c_expr *a;
            wasmicc_c_expr *b;
            wasmicc_c_expr *c;
            const uint8_t *bytes16;
        } simd;
        struct {
            wasmicc_c_stmt **stmts;
            size_t stmt_count;
            wasmicc_c_expr *result;
        } stmt_expr;
    } as;
};

typedef enum wasmicc_c_stmt_kind {
    WASMICC_CSTMT_EMPTY = 0,
    WASMICC_CSTMT_EXPR,
    WASMICC_CSTMT_BLOCK,
    WASMICC_CSTMT_VAR_DECL,
    WASMICC_CSTMT_IF,
    WASMICC_CSTMT_WHILE,
    WASMICC_CSTMT_DO_WHILE,
    WASMICC_CSTMT_FOR,
    WASMICC_CSTMT_BREAK,
    WASMICC_CSTMT_CONTINUE,
    WASMICC_CSTMT_RETURN,
    WASMICC_CSTMT_SWITCH,
    WASMICC_CSTMT_CASE,
    WASMICC_CSTMT_LABEL,
    WASMICC_CSTMT_GOTO
} wasmicc_c_stmt_kind;

struct wasmicc_c_stmt {
    wasmicc_c_stmt_kind kind;
    wasmicc_span span;
    union {
        struct {
            wasmicc_c_expr *expr;
        } expr_stmt;
        struct {
            wasmicc_c_stmt **stmts;
            size_t count;
        } block;
        struct {
            wasmicc_c_sym *sym;
            wasmicc_c_expr *init;
        } var_decl;
        struct {
            wasmicc_c_expr *cond;
            wasmicc_c_stmt *then_branch;
            wasmicc_c_stmt *else_branch;
        } if_stmt;
        struct {
            wasmicc_c_expr *cond;
            wasmicc_c_stmt *body;
        } while_stmt;
        struct {
            wasmicc_c_stmt *init;
            wasmicc_c_expr *cond;
            wasmicc_c_expr *step;
            wasmicc_c_stmt *body;
        } for_stmt;
        struct {
            wasmicc_c_expr *expr;
        } ret_stmt;
        struct {
            wasmicc_c_expr *expr;
            wasmicc_c_stmt *body;
            int covers_all; /* the cases name every value */
        } switch_stmt;
        struct {
            int64_t val;
            int is_default;
            wasmicc_c_stmt *stmt;
        } case_stmt;
        struct {
            const char *name;
            wasmicc_c_stmt *stmt;
        } label_stmt;
        struct {
            const char *label;
        } goto_stmt;
    } as;
};

typedef enum wasmicc_c_decl_kind {
    WASMICC_CDECL_FUNC = 0,
    WASMICC_CDECL_GLOBAL_VAR
} wasmicc_c_decl_kind;

typedef struct wasmicc_c_decl {
    wasmicc_c_decl_kind kind;
    wasmicc_c_sym *sym;
    wasmicc_span span;
    const char *export_name;
    const char *import_module;
    const char *import_name;
    wasmicc_c_sym **params;
    size_t param_count;
    wasmicc_c_stmt *body;
    wasmicc_c_expr *init;
    int is_noreturn;
    int is_init;
} wasmicc_c_decl;

typedef struct wasmicc_c_tu {
    wasmicc_arena *arena;
    wasmicc_c_decl **decls;
    size_t decl_count;
} wasmicc_c_tu;

#endif /* WASMICC_C_AST_H */
