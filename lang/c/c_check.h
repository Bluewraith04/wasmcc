#ifndef WASMCC_C_CHECK_H
#define WASMCC_C_CHECK_H

#include "c_ast.h"
#include "source/diag.h"

#include <stddef.h>

/* The rules of C that a parsed expression must keep. Each check reports what breaks one of them. */

/* Appends src to the fixed buffer dst (cap bytes); always NUL-terminated. */
void wasmcc_c_append(char *dst, size_t cap, const char *src);

/* Says whether e names an object that is const. */
int wasmcc_c_is_const(const wasmcc_c_expr *e);

/* Checks the operands of a unary or binary operator, and that what it changes can be changed. */
void wasmcc_c_check_operator(wasmcc_diag_list *diags, const wasmcc_c_expr *e);

/* Checks that a value converts to a type without a cast. */
void wasmcc_c_check_convert(wasmcc_diag_list *diags, const wasmcc_c_type *to, const wasmcc_c_expr *from);

/* Checks that a call calls a function, with arguments it takes. */
void wasmcc_c_check_call(wasmcc_diag_list *diags, const wasmcc_c_expr *call);

/* Checks that a condition is a number or a pointer. */
void wasmcc_c_check_condition(wasmcc_diag_list *diags, const wasmcc_c_expr *cond);

#endif /* WASMCC_C_CHECK_H */
