#ifndef WASMCC_PP_LEXER_H
#define WASMCC_PP_LEXER_H

#include "pp/token.h"
#include "source/arena.h"
#include "source/diag.h"
#include "source/source.h"

#include <stddef.h>

size_t wasmcc_lex_buffer(
    wasmcc_arena *arena,
    wasmcc_diag_list *diags,
    wasmcc_file_id file_id,
    const char *data,
    size_t len,
    const wasmcc_lex_tables *tables,
    wasmcc_tok **out_tokens
);

size_t wasmcc_lex_file(
    wasmcc_arena *arena,
    const wasmcc_source_mgr *src,
    wasmcc_diag_list *diags,
    wasmcc_file_id file_id,
    const wasmcc_lex_tables *tables,
    wasmcc_tok **out_tokens
);

#endif /* WASMCC_PP_LEXER_H */
