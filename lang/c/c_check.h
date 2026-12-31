#ifndef WASMICC_C_CHECK_H
#define WASMICC_C_CHECK_H

#include "c_ast.h"
#include "source/diag.h"

#include <stddef.h>

/* The rules of C that a parsed expression must keep. Each check reports what breaks one of them. */

/* Appends src to the fixed buffer dst (cap bytes); always NUL-terminated. */
void wasmicc_c_append(char *dst, size_t cap, const char *src);

/* Says whether e names an object that is const. */
int wasmicc_c_is_const(const wasmicc_c_expr *e);

/* Checks the operands of a unary or binary operator, and that what it changes can be changed. */
void wasmicc_c_check_operator(wasmicc_diag_list *diags, const wasmicc_c_expr *e);

/* Checks that a value converts to a type without a cast. */
void wasmicc_c_check_convert(wasmicc_diag_list *diags, const wasmicc_c_type *to, const wasmicc_c_expr *from);

/* Checks that a call calls a function, with arguments it takes. */
void wasmicc_c_check_call(wasmicc_diag_list *diags, const wasmicc_c_expr *call);

/* Checks that a condition is a number or a pointer. */
void wasmicc_c_check_condition(wasmicc_diag_list *diags, const wasmicc_c_expr *cond);

#endif /* WASMICC_C_CHECK_H */
