#ifndef WASMCC_WASM_LINK_H
#define WASMCC_WASM_LINK_H

#include "ir/ir.h"
#include "source/arena.h"
#include "source/diag.h"

#include <stddef.h>

typedef struct wasmcc_link_input {
    const char *filename;
    const wasmcc_ir_module *mod;
    int is_library; /* from -l: definitions yield to earlier ones (archive semantics) */
} wasmcc_link_input;

int wasmcc_link(
    wasmcc_arena *arena,
    const wasmcc_link_input *inputs,
    size_t input_count,
    wasmcc_ir_module *out_mod,
    wasmcc_readable_name_fn readable_name, /* for messages and debug data; may be NULL */
    wasmcc_write_fn err_write,
    void *err_user_data
);

#endif /* WASMCC_WASM_LINK_H */
