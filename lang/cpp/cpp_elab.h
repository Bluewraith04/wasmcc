#ifndef WASMCC_CPP_ELAB_H
#define WASMCC_CPP_ELAB_H

#include "c_ast.h"
#include "cpp_tree.h"
#include "source/arena.h"
#include "source/diag.h"

int wasmcc_cx_elaborate(
    wasmcc_arena *arena,
    const wasmcc_source_mgr *src,
    wasmcc_diag_list *diags,
    const wasmcc_cx_tu *cx_tu,
    wasmcc_c_tu *out_c_tu
);

#endif /* WASMCC_CPP_ELAB_H */
