#ifndef WASMCC_C_AST_H
#define WASMCC_C_AST_H

#include "c_type.h"
#include "source/arena.h"
#include "source/source.h"

#include <stddef.h>
#include <stdint.h>

/*
 * The C tree: what wasmcc_c_parse produces and wasmcc_c_lower consumes. Other producers build it with
 * the builders in c_build.h. What wasmcc_c_lower relies on:
 *
 * - Every expression has its result type set (the builders do this). Implicit conversions are not
 *   nodes; lowering converts from each operand's type to what the operator or context needs.
 * - Symbols: name, type and kind are required. is_static and is_extern give linkage; explicit_align
 *   raises alignment; addr_taken puts a local or parameter in memory (set by '&' and array decay);
 *   vla_len_expr gives the length of a variable-length array, and vla_outer the one its storage lies
 *   under; on a parameter vla_len_expr is only evaluated, on entry to the function. local_index is the parser's own and is
 *   not read by lowering.
 * - Locals are introduced by WASMCC_CSTMT_VAR_DECL before use; parameters by wasmcc_c_decl.params.
 *   Symbol names are the names in the output (no mangling is done here); a function or global needs a
 *   name unique in the program unless it is static.
 * - Functions: kind WASMCC_CDECL_FUNC, sym of function type, params, and a body (a block), or no body
 *   for a declaration. export_name exports it; import_module and import_name import it.
 * - Globals: kind WASMCC_CDECL_GLOBAL_VAR, with an optional constant init (an expression or init list).
 * - case statements hold their constant value; switch bodies contain them. goto names a label in the
 *   same function.
 */

typedef struct wasmcc_c_expr wasmcc_c_expr;
typedef struct wasmcc_c_stmt wasmcc_c_stmt;

typedef enum wasmcc_c_sym_kind {
    WASMCC_CSYM_LOCAL = 0,
    WASMCC_CSYM_PARAM,
    WASMCC_CSYM_GLOBAL,
    WASMCC_CSYM_FUNC,
    WASMCC_CSYM_TYPEDEF,
    WASMCC_CSYM_ENUM_CONST
} wasmcc_c_sym_kind;

typedef struct wasmcc_c_sym {
    const char *name;
    const char *type_text; /* its type for debug data when that is not taken from type, else NULL */
    const wasmcc_c_type *type;
    wasmcc_c_sym_kind kind;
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
    wasmcc_c_expr *vla_len_expr;
    const struct wasmcc_c_sym *vla_outer; /* the variable-length array declared last before this one, still in scope */
    wasmcc_span span;
} wasmcc_c_sym;

typedef enum wasmcc_c_expr_kind {
    WASMCC_CEXPR_INT_LIT = 0,
    WASMCC_CEXPR_FLOAT_LIT,
    WASMCC_CEXPR_STR_LIT,
    WASMCC_CEXPR_IDENT,
    WASMCC_CEXPR_UNARY,
    WASMCC_CEXPR_BINARY,
    WASMCC_CEXPR_TERNARY,
    WASMCC_CEXPR_CAST,
    WASMCC_CEXPR_SIZEOF_TYPE,
    WASMCC_CEXPR_SIZEOF_EXPR,
    WASMCC_CEXPR_CALL,
    WASMCC_CEXPR_INDEX,
    WASMCC_CEXPR_MEMBER,
    WASMCC_CEXPR_VA_START,
    WASMCC_CEXPR_VA_ARG,
    WASMCC_CEXPR_VA_END,
    WASMCC_CEXPR_VA_COPY,
    WASMCC_CEXPR_INIT_LIST,
    WASMCC_CEXPR_COMPOUND_LIT,
    WASMCC_CEXPR_BUILTIN_MEM_SIZE,
    WASMCC_CEXPR_BUILTIN_MEM_GROW,
    WASMCC_CEXPR_BUILTIN_MEM_COPY,
    WASMCC_CEXPR_BUILTIN_MEM_FILL,
    WASMCC_CEXPR_BUILTIN_TRAP,
    WASMCC_CEXPR_BUILTIN_FP, /* one wasm float instruction: sqrt, floor, ceil, trunc, nearest, abs, copysign */
    WASMCC_CEXPR_SIMD,
    WASMCC_CEXPR_STMT_EXPR
} wasmcc_c_expr_kind;

typedef struct wasmcc_c_init_item {
    uint32_t offset;
    const wasmcc_c_field *field;
    const wasmcc_c_type *target_type;
    wasmcc_c_expr *value;
} wasmcc_c_init_item;

typedef enum wasmcc_c_unop {
    WASMCC_CUNOP_POS = 0,
    WASMCC_CUNOP_NEG,
    WASMCC_CUNOP_NOT,
    WASMCC_CUNOP_BITNOT,
    WASMCC_CUNOP_ADDR,
    WASMCC_CUNOP_DEREF,
    WASMCC_CUNOP_PRE_INC,
    WASMCC_CUNOP_PRE_DEC,
    WASMCC_CUNOP_POST_INC,
    WASMCC_CUNOP_POST_DEC
} wasmcc_c_unop;

typedef enum wasmcc_c_binop {
    WASMCC_CBIN_ADD = 0,
    WASMCC_CBIN_SUB,
    WASMCC_CBIN_MUL,
    WASMCC_CBIN_DIV,
    WASMCC_CBIN_MOD,
    WASMCC_CBIN_SHL,
    WASMCC_CBIN_SHR,
    WASMCC_CBIN_LT,
    WASMCC_CBIN_LE,
    WASMCC_CBIN_GT,
    WASMCC_CBIN_GE,
    WASMCC_CBIN_EQ,
    WASMCC_CBIN_NE,
    WASMCC_CBIN_BITAND,
    WASMCC_CBIN_BITXOR,
    WASMCC_CBIN_BITOR,
    WASMCC_CBIN_LOGAND,
    WASMCC_CBIN_LOGOR,
    WASMCC_CBIN_ASSIGN,
    WASMCC_CBIN_ADD_ASSIGN,
    WASMCC_CBIN_SUB_ASSIGN,
    WASMCC_CBIN_MUL_ASSIGN,
    WASMCC_CBIN_DIV_ASSIGN,
    WASMCC_CBIN_MOD_ASSIGN,
    WASMCC_CBIN_SHL_ASSIGN,
    WASMCC_CBIN_SHR_ASSIGN,
    WASMCC_CBIN_AND_ASSIGN,
    WASMCC_CBIN_XOR_ASSIGN,
    WASMCC_CBIN_OR_ASSIGN,
    WASMCC_CBIN_COMMA
} wasmcc_c_binop;

typedef enum wasmcc_c_simd_kind {
    WASMCC_CSIMD_UNARY = 0,
    WASMCC_CSIMD_BINARY,
    WASMCC_CSIMD_TERNARY,
    WASMCC_CSIMD_SPLAT,
    WASMCC_CSIMD_SHIFT,
    WASMCC_CSIMD_EXTRACT,
    WASMCC_CSIMD_REPLACE,
    WASMCC_CSIMD_LOAD,
    WASMCC_CSIMD_STORE,
    WASMCC_CSIMD_LOAD_LANE,
    WASMCC_CSIMD_STORE_LANE,
    WASMCC_CSIMD_CONST16,
    WASMCC_CSIMD_SHUFFLE
} wasmcc_c_simd_kind;

struct wasmcc_c_expr {
    wasmcc_c_expr_kind kind;
    const wasmcc_c_type *type;
    wasmcc_span span;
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
            wasmcc_c_sym *sym;
        } ident;
        struct {
            wasmcc_c_unop op;
            wasmcc_c_expr *operand;
        } unary;
        struct {
            wasmcc_c_binop op;
            wasmcc_c_expr *lhs;
            wasmcc_c_expr *rhs;
        } binary;
        struct {
            wasmcc_c_expr *cond;
            wasmcc_c_expr *then_expr;
            wasmcc_c_expr *else_expr;
        } ternary;
        struct {
            const wasmcc_c_type *target_type;
            wasmcc_c_expr *expr;
        } cast;
        struct {
            const wasmcc_c_type *target_type;
            wasmcc_c_expr *expr;
        } sizeof_op;
        struct {
            wasmcc_c_expr *callee;
            wasmcc_c_expr **args;
            size_t arg_count;
        } call;
        struct {
            wasmcc_c_expr *base;
            wasmcc_c_expr *index;
        } index_op;
        struct {
            wasmcc_c_expr *base;
            const wasmcc_c_field *field;
            int is_arrow;
        } member;
        struct {
            wasmcc_c_expr *ap;
            wasmcc_c_expr *arg2;
            const wasmcc_c_type *arg_type;
        } va_op;
        struct {
            wasmcc_c_init_item *items;
            size_t item_count;
        } init_list;
        struct {
            const wasmcc_c_type *target_type;
            wasmcc_c_expr *init;
        } compound_lit;
        struct {
            wasmcc_c_expr *dst;
            wasmcc_c_expr *src;
            wasmcc_c_expr *len;
        } mem_op;
        struct {
            wasmcc_c_expr *a;
            wasmcc_c_expr *b; /* second operand (copysign) or NULL */
            int op;            /* 0 sqrt, 1 floor, 2 ceil, 3 trunc, 4 rint, 5 nearbyint, 6 fabs, 7 copysign */
        } fp_op;
        struct {
            wasmcc_c_simd_kind kind;
            uint16_t sub_op;
            uint8_t align_log2;
            uint8_t lane;
            wasmcc_c_expr *a;
            wasmcc_c_expr *b;
            wasmcc_c_expr *c;
            const uint8_t *bytes16;
        } simd;
        struct {
            wasmcc_c_stmt **stmts;
            size_t stmt_count;
            wasmcc_c_expr *result;
        } stmt_expr;
    } as;
};

typedef enum wasmcc_c_stmt_kind {
    WASMCC_CSTMT_EMPTY = 0,
    WASMCC_CSTMT_EXPR,
    WASMCC_CSTMT_BLOCK,
    WASMCC_CSTMT_VAR_DECL,
    WASMCC_CSTMT_IF,
    WASMCC_CSTMT_WHILE,
    WASMCC_CSTMT_DO_WHILE,
    WASMCC_CSTMT_FOR,
    WASMCC_CSTMT_BREAK,
    WASMCC_CSTMT_CONTINUE,
    WASMCC_CSTMT_RETURN,
    WASMCC_CSTMT_SWITCH,
    WASMCC_CSTMT_CASE,
    WASMCC_CSTMT_LABEL,
    WASMCC_CSTMT_GOTO
} wasmcc_c_stmt_kind;

struct wasmcc_c_stmt {
    wasmcc_c_stmt_kind kind;
    wasmcc_span span;
    union {
        struct {
            wasmcc_c_expr *expr;
        } expr_stmt;
        struct {
            wasmcc_c_stmt **stmts;
            size_t count;
        } block;
        struct {
            wasmcc_c_sym *sym;
            wasmcc_c_expr *init;
        } var_decl;
        struct {
            wasmcc_c_expr *cond;
            wasmcc_c_stmt *then_branch;
            wasmcc_c_stmt *else_branch;
        } if_stmt;
        struct {
            wasmcc_c_expr *cond;
            wasmcc_c_stmt *body;
        } while_stmt;
        struct {
            wasmcc_c_stmt *init;
            wasmcc_c_expr *cond;
            wasmcc_c_expr *step;
            wasmcc_c_stmt *body;
        } for_stmt;
        struct {
            wasmcc_c_expr *expr;
        } ret_stmt;
        struct {
            wasmcc_c_expr *expr;
            wasmcc_c_stmt *body;
            int covers_all; /* the cases name every value */
        } switch_stmt;
        struct {
            int64_t val;
            int is_default;
            wasmcc_c_stmt *stmt;
        } case_stmt;
        struct {
            const char *name;
            wasmcc_c_stmt *stmt;
        } label_stmt;
        struct {
            const char *label;
        } goto_stmt;
    } as;
};

typedef enum wasmcc_c_decl_kind {
    WASMCC_CDECL_FUNC = 0,
    WASMCC_CDECL_GLOBAL_VAR
} wasmcc_c_decl_kind;

typedef struct wasmcc_c_decl {
    wasmcc_c_decl_kind kind;
    wasmcc_c_sym *sym;
    wasmcc_span span;
    const char *export_name;
    const char *import_module;
    const char *import_name;
    wasmcc_c_sym **params;
    size_t param_count;
    wasmcc_c_stmt *body;
    wasmcc_c_expr *init;
    int is_noreturn;
    int is_init;
} wasmcc_c_decl;

typedef struct wasmcc_c_tu {
    wasmcc_arena *arena;
    wasmcc_c_decl **decls;
    size_t decl_count;
} wasmcc_c_tu;

#endif /* WASMCC_C_AST_H */
