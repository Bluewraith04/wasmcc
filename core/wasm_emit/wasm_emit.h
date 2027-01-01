#ifndef WASMCC_WASM_EMIT_H
#define WASMCC_WASM_EMIT_H

#include "ir/ir.h"
#include "source/arena.h"

#include <stddef.h>
#include <stdint.h>

int wasmcc_wasm_emit(
    wasmcc_arena *arena,
    const wasmcc_ir_module *mod,
    uint8_t **out_bytes,
    size_t *out_len
);

#endif /* WASMCC_WASM_EMIT_H */
