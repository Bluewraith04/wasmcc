#ifndef WASMCC_C_LOWER_H
#define WASMCC_C_LOWER_H

#include "c_ast.h"
#include "ir/ir.h"
#include "source/arena.h"
#include "source/diag.h"

int wasmcc_c_lower(
    wasmcc_arena *arena,
    wasmcc_diag_list *diags,
    const wasmcc_c_tu *tu,
    int debug_info,
    int trap_signed_overflow,
    wasmcc_ir_module *out_mod
);

#endif /* WASMCC_C_LOWER_H */
