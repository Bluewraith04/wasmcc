#ifndef WASMCC_C_BUILD_H
#define WASMCC_C_BUILD_H

/*
 * Typed C tree builders. The C parser builds every expression through these functions, and any other
 * producer of C trees (for example a frontend that translates another language into C trees before
 * lowering) can use them to get the same result types as C.
 *
 * Each builder allocates the node in the arena, fills in its operands and sets its result type by the
 * C rules. Implicit conversions are not stored as nodes: wasmcc_c_lower applies them from the operand
 * and result types. Where C turns an array operand into a pointer to its first element, the builder
 * does it (wasmcc_c_decay); where C does not (the operand of '&', 'sizeof', the left side of an
 * assignment, the operands of ','), neither does the builder.
 *
 * Builders that can find an error take `const char **err`: on error they still return a usable node
 * (typed int) and set *err to the message; the caller reports it. err may be NULL.
 */

#include "c_ast.h"
#include "source/arena.h"
#include "source/source.h"

#include <stddef.h>
#include <stdint.h>

/* Allocation. Nodes and symbols are zeroed. */
wasmcc_c_expr *wasmcc_c_new_expr(wasmcc_arena *arena, wasmcc_c_expr_kind kind, wasmcc_span span);
wasmcc_c_stmt *wasmcc_c_new_stmt(wasmcc_arena *arena, wasmcc_c_stmt_kind kind, wasmcc_span span);
wasmcc_c_sym *wasmcc_c_new_sym(
    wasmcc_arena *arena, const char *name, const wasmcc_c_type *type, wasmcc_c_sym_kind kind, wasmcc_span span);

/* Marks the variable an lvalue names as having its address taken (it then lives in memory). */
void wasmcc_c_mark_addr_taken(wasmcc_c_expr *e);
/* Array to pointer conversion: an array-typed expression becomes a pointer to its first element. */
wasmcc_c_expr *wasmcc_c_decay(wasmcc_arena *arena, wasmcc_c_expr *e);

/* Integer promotion of a bit-field value (C11 6.3.1.1): int, or unsigned when it needs all 32 bits. */
wasmcc_c_expr *wasmcc_c_promote_bitfield(wasmcc_arena *arena, wasmcc_c_expr *e);

/* Literals and names. */
wasmcc_c_expr *wasmcc_c_build_int(wasmcc_arena *arena, int64_t val, const wasmcc_c_type *type, wasmcc_span span);
wasmcc_c_expr *wasmcc_c_build_float(wasmcc_arena *arena, double val, const wasmcc_c_type *type, wasmcc_span span);
wasmcc_c_expr *wasmcc_c_build_string(
    wasmcc_arena *arena, const char *bytes, size_t len, const wasmcc_c_type *type, wasmcc_span span);
/* A use of a symbol; an enumeration constant becomes an int literal. */
wasmcc_c_expr *wasmcc_c_build_ident(wasmcc_arena *arena, wasmcc_c_sym *sym, wasmcc_span span);

/* Operators. */
wasmcc_c_expr *wasmcc_c_build_unary(
    wasmcc_arena *arena, wasmcc_c_unop op, wasmcc_c_expr *operand, wasmcc_span span, const char **err);
wasmcc_c_expr *wasmcc_c_build_binary(
    wasmcc_arena *arena, wasmcc_c_binop op, wasmcc_c_expr *lhs, wasmcc_c_expr *rhs, wasmcc_span span);
wasmcc_c_expr *wasmcc_c_build_ternary(
    wasmcc_arena *arena, wasmcc_c_expr *cond, wasmcc_c_expr *then_expr, wasmcc_c_expr *else_expr, wasmcc_span span);
wasmcc_c_expr *wasmcc_c_build_cast(
    wasmcc_arena *arena, const wasmcc_c_type *type, wasmcc_c_expr *operand, wasmcc_span span);
wasmcc_c_expr *wasmcc_c_build_sizeof_type(wasmcc_arena *arena, const wasmcc_c_type *type, wasmcc_span span);
wasmcc_c_expr *wasmcc_c_build_sizeof_expr(wasmcc_arena *arena, wasmcc_c_expr *operand, wasmcc_span span);

/* Postfix forms. args is kept (not copied); each argument is decayed. */
wasmcc_c_expr *wasmcc_c_build_call(
    wasmcc_arena *arena, wasmcc_c_expr *callee, wasmcc_c_expr **args, size_t arg_count, wasmcc_span span);
wasmcc_c_expr *wasmcc_c_build_index(
    wasmcc_arena *arena, wasmcc_c_expr *base, wasmcc_c_expr *index, wasmcc_span span, const char **err);
/* base.name or base->name. name may be NULL (a parse error the caller has reported): field stays NULL. */
wasmcc_c_expr *wasmcc_c_build_member(
    wasmcc_arena *arena, wasmcc_c_expr *base, const char *name, int is_arrow, wasmcc_span span, const char **err);
/* Block-valued expression: executes stmts[0..stmt_count-1], then yields result (or void if NULL). */
wasmcc_c_expr *wasmcc_c_build_stmt_expr(
    wasmcc_arena *arena, wasmcc_c_stmt **stmts, size_t stmt_count, wasmcc_c_expr *result, wasmcc_span span);

/* A constant value: an integer (or a plain number used as an address), or a floating value. */
typedef struct wasmcc_c_const {
    int is_float;
    int64_t i;
    double f;
} wasmcc_c_const;

/*
 * Constant evaluation by the rules of the expression types: every step is done in, and cut to, the type
 * C gives it. Returns 1 and sets *out when e is an arithmetic constant; 0 otherwise. Addresses are not
 * arithmetic constants.
 */
int wasmcc_c_eval_const(const wasmcc_c_expr *e, wasmcc_c_const *out);
/* The same for an integer constant (array bounds, case labels, enumerators, bit-field widths). */
int wasmcc_c_eval_int(const wasmcc_c_expr *e, int64_t *out);
/* Converts c from type from to type to; 0 when to is not arithmetic or a pointer. */
int wasmcc_c_const_convert(wasmcc_c_const *c, const wasmcc_c_type *from, const wasmcc_c_type *to);

#endif /* WASMCC_C_BUILD_H */
