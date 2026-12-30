#ifndef WASMICC_C_BUILD_H
#define WASMICC_C_BUILD_H

/*
 * Typed C tree builders. The C parser builds every expression through these functions, and any other
 * producer of C trees (for example a frontend that translates another language into C trees before
 * lowering) can use them to get the same result types as C.
 *
 * Each builder allocates the node in the arena, fills in its operands and sets its result type by the
 * C rules. Implicit conversions are not stored as nodes: wasmicc_c_lower applies them from the operand
 * and result types. Where C turns an array operand into a pointer to its first element, the builder
 * does it (wasmicc_c_decay); where C does not (the operand of '&', 'sizeof', the left side of an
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
wasmicc_c_expr *wasmicc_c_new_expr(wasmicc_arena *arena, wasmicc_c_expr_kind kind, wasmicc_span span);
wasmicc_c_stmt *wasmicc_c_new_stmt(wasmicc_arena *arena, wasmicc_c_stmt_kind kind, wasmicc_span span);
wasmicc_c_sym *wasmicc_c_new_sym(
    wasmicc_arena *arena, const char *name, const wasmicc_c_type *type, wasmicc_c_sym_kind kind, wasmicc_span span);

/* Marks the variable an lvalue names as having its address taken (it then lives in memory). */
void wasmicc_c_mark_addr_taken(wasmicc_c_expr *e);
/* Array to pointer conversion: an array-typed expression becomes a pointer to its first element. */
wasmicc_c_expr *wasmicc_c_decay(wasmicc_arena *arena, wasmicc_c_expr *e);

/* Integer promotion of a bit-field value (C11 6.3.1.1): int, or unsigned when it needs all 32 bits. */
wasmicc_c_expr *wasmicc_c_promote_bitfield(wasmicc_arena *arena, wasmicc_c_expr *e);

/* Literals and names. */
wasmicc_c_expr *wasmicc_c_build_int(wasmicc_arena *arena, int64_t val, const wasmicc_c_type *type, wasmicc_span span);
wasmicc_c_expr *wasmicc_c_build_float(wasmicc_arena *arena, double val, const wasmicc_c_type *type, wasmicc_span span);
wasmicc_c_expr *wasmicc_c_build_string(
    wasmicc_arena *arena, const char *bytes, size_t len, const wasmicc_c_type *type, wasmicc_span span);
/* A use of a symbol; an enumeration constant becomes an int literal. */
wasmicc_c_expr *wasmicc_c_build_ident(wasmicc_arena *arena, wasmicc_c_sym *sym, wasmicc_span span);

/* Operators. */
wasmicc_c_expr *wasmicc_c_build_unary(
    wasmicc_arena *arena, wasmicc_c_unop op, wasmicc_c_expr *operand, wasmicc_span span, const char **err);
wasmicc_c_expr *wasmicc_c_build_binary(
    wasmicc_arena *arena, wasmicc_c_binop op, wasmicc_c_expr *lhs, wasmicc_c_expr *rhs, wasmicc_span span);
wasmicc_c_expr *wasmicc_c_build_ternary(
    wasmicc_arena *arena, wasmicc_c_expr *cond, wasmicc_c_expr *then_expr, wasmicc_c_expr *else_expr, wasmicc_span span);
wasmicc_c_expr *wasmicc_c_build_cast(
    wasmicc_arena *arena, const wasmicc_c_type *type, wasmicc_c_expr *operand, wasmicc_span span);
wasmicc_c_expr *wasmicc_c_build_sizeof_type(wasmicc_arena *arena, const wasmicc_c_type *type, wasmicc_span span);
wasmicc_c_expr *wasmicc_c_build_sizeof_expr(wasmicc_arena *arena, wasmicc_c_expr *operand, wasmicc_span span);

/* Postfix forms. args is kept (not copied); each argument is decayed. */
wasmicc_c_expr *wasmicc_c_build_call(
    wasmicc_arena *arena, wasmicc_c_expr *callee, wasmicc_c_expr **args, size_t arg_count, wasmicc_span span);
wasmicc_c_expr *wasmicc_c_build_index(
    wasmicc_arena *arena, wasmicc_c_expr *base, wasmicc_c_expr *index, wasmicc_span span, const char **err);
/* base.name or base->name. name may be NULL (a parse error the caller has reported): field stays NULL. */
wasmicc_c_expr *wasmicc_c_build_member(
    wasmicc_arena *arena, wasmicc_c_expr *base, const char *name, int is_arrow, wasmicc_span span, const char **err);
/* Block-valued expression: executes stmts[0..stmt_count-1], then yields result (or void if NULL). */
wasmicc_c_expr *wasmicc_c_build_stmt_expr(
    wasmicc_arena *arena, wasmicc_c_stmt **stmts, size_t stmt_count, wasmicc_c_expr *result, wasmicc_span span);

/* A constant value: an integer (or a plain number used as an address), or a floating value. */
typedef struct wasmicc_c_const {
    int is_float;
    int64_t i;
    double f;
} wasmicc_c_const;

/*
 * Constant evaluation by the rules of the expression types: every step is done in, and cut to, the type
 * C gives it. Returns 1 and sets *out when e is an arithmetic constant; 0 otherwise. Addresses are not
 * arithmetic constants.
 */
int wasmicc_c_eval_const(const wasmicc_c_expr *e, wasmicc_c_const *out);
/* The same for an integer constant (array bounds, case labels, enumerators, bit-field widths). */
int wasmicc_c_eval_int(const wasmicc_c_expr *e, int64_t *out);
/* Converts c from type from to type to; 0 when to is not arithmetic or a pointer. */
int wasmicc_c_const_convert(wasmicc_c_const *c, const wasmicc_c_type *from, const wasmicc_c_type *to);

#endif /* WASMICC_C_BUILD_H */
