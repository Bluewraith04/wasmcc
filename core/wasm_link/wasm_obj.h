#ifndef WASMCC_WASM_OBJ_H
#define WASMCC_WASM_OBJ_H

#include "ir/ir.h"
#include "source/arena.h"

#include <stddef.h>
#include <stdint.h>

#define WASMCC_OBJ_MAGIC_0 'W'
#define WASMCC_OBJ_MAGIC_1 'I'
#define WASMCC_OBJ_MAGIC_2 'C'
#define WASMCC_OBJ_MAGIC_3 'O'
#define WASMCC_OBJ_FORMAT_VERSION 1u

int wasmcc_obj_write(
    wasmcc_arena *arena,
    const wasmcc_ir_module *mod,
    uint8_t **out_bytes,
    size_t *out_len
);

int wasmcc_obj_read(
    wasmcc_arena *arena,
    const uint8_t *bytes,
    size_t len,
    wasmcc_ir_module *out_mod,
    const char **out_err
);

#endif /* WASMCC_WASM_OBJ_H */
