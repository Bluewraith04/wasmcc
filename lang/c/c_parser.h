#ifndef WASMICC_C_PARSER_H
#define WASMICC_C_PARSER_H

#include "c_ast.h"
#include "pp/token.h"
#include "source/arena.h"
#include "source/diag.h"

#include <stddef.h>

int wasmicc_c_parse(
    wasmicc_arena *arena,
    wasmicc_diag_list *diags,
    const wasmicc_tok *tokens,
    size_t token_count,
    const char *std_name,
    wasmicc_c_tu *out_tu
);

/* Adds the warnings about the body of function d. */
void wasmicc_c_warn_function(wasmicc_diag_list *diags, const wasmicc_c_tu *tu, const wasmicc_c_decl *d);

#endif /* WASMICC_C_PARSER_H */
