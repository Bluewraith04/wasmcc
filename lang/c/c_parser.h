#ifndef WASMCC_C_PARSER_H
#define WASMCC_C_PARSER_H

#include "c_ast.h"
#include "pp/token.h"
#include "source/arena.h"
#include "source/diag.h"

#include <stddef.h>

int wasmcc_c_parse(
    wasmcc_arena *arena,
    wasmcc_diag_list *diags,
    const wasmcc_tok *tokens,
    size_t token_count,
    const char *std_name,
    wasmcc_c_tu *out_tu
);

/* Adds the warnings about the body of function d. */
void wasmcc_c_warn_function(wasmcc_diag_list *diags, const wasmcc_c_tu *tu, const wasmcc_c_decl *d);

#endif /* WASMCC_C_PARSER_H */
