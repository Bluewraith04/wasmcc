#ifndef WASMCC_CPP_PARSE_H
#define WASMCC_CPP_PARSE_H

#include "cpp_tree.h"
#include "pp/token.h"
#include "source/arena.h"
#include "source/diag.h"
#include "source/source.h"

#include <stddef.h>

int wasmcc_cx_parse(
    wasmcc_arena *arena,
    const wasmcc_source_mgr *src,
    wasmcc_diag_list *diags,
    wasmcc_tok *toks,
    size_t tok_count,
    int debug_info,
    wasmcc_cx_tu *out_tu
);

#endif /* WASMCC_CPP_PARSE_H */
