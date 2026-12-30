#ifndef WASMICC_CPP_PARSE_H
#define WASMICC_CPP_PARSE_H

#include "cpp_tree.h"
#include "pp/token.h"
#include "source/arena.h"
#include "source/diag.h"
#include "source/source.h"

#include <stddef.h>

int wasmicc_cx_parse(
    wasmicc_arena *arena,
    const wasmicc_source_mgr *src,
    wasmicc_diag_list *diags,
    wasmicc_tok *toks,
    size_t tok_count,
    int debug_info,
    wasmicc_cx_tu *out_tu
);

#endif /* WASMICC_CPP_PARSE_H */
