#ifndef WASMCC_IR_H
#define WASMCC_IR_H

#include "source/arena.h"

#include <stddef.h>
#include <stdint.h>

typedef enum wasmcc_ir_vtype {
    WASMCC_IR_VOID = 0,
    WASMCC_IR_I32,
    WASMCC_IR_I64,
    WASMCC_IR_F32,
    WASMCC_IR_F64,
    WASMCC_IR_V128
} wasmcc_ir_vtype;

typedef enum wasmcc_ir_op_kind {
    WASMCC_OP_CONST_I32 = 0,
    WASMCC_OP_CONST_I64,
    WASMCC_OP_LOCAL_GET,
    WASMCC_OP_LOCAL_SET,
    WASMCC_OP_LOCAL_TEE,
    WASMCC_OP_FRAME_ADDR,
    WASMCC_OP_DATA_ADDR,

    WASMCC_OP_LOAD_I8_S,
    WASMCC_OP_LOAD_I8_U,
    WASMCC_OP_LOAD_I16_S,
    WASMCC_OP_LOAD_I16_U,
    WASMCC_OP_LOAD_I32,
    WASMCC_OP_LOAD_I64,
    WASMCC_OP_STORE_I8,
    WASMCC_OP_STORE_I16,
    WASMCC_OP_STORE_I32,
    WASMCC_OP_STORE_I64,

    WASMCC_OP_I32_ADD,
    WASMCC_OP_I32_SUB,
    WASMCC_OP_I32_MUL,
    WASMCC_OP_I32_DIV_S,
    WASMCC_OP_I32_DIV_U,
    WASMCC_OP_I32_REM_S,
    WASMCC_OP_I32_REM_U,
    WASMCC_OP_I32_AND,
    WASMCC_OP_I32_OR,
    WASMCC_OP_I32_XOR,
    WASMCC_OP_I32_SHL,
    WASMCC_OP_I32_SHR_S,
    WASMCC_OP_I32_SHR_U,
    WASMCC_OP_I32_EQZ,
    WASMCC_OP_I32_EQ,
    WASMCC_OP_I32_NE,
    WASMCC_OP_I32_LT_S,
    WASMCC_OP_I32_LT_U,
    WASMCC_OP_I32_LE_S,
    WASMCC_OP_I32_LE_U,
    WASMCC_OP_I32_GT_S,
    WASMCC_OP_I32_GT_U,
    WASMCC_OP_I32_GE_S,
    WASMCC_OP_I32_GE_U,
    WASMCC_OP_I32_EXTEND8_S,
    WASMCC_OP_I32_EXTEND16_S,

    WASMCC_OP_I64_ADD,
    WASMCC_OP_I64_SUB,
    WASMCC_OP_I64_MUL,
    WASMCC_OP_I64_DIV_S,
    WASMCC_OP_I64_DIV_U,
    WASMCC_OP_I64_REM_S,
    WASMCC_OP_I64_REM_U,
    WASMCC_OP_I64_AND,
    WASMCC_OP_I64_OR,
    WASMCC_OP_I64_XOR,
    WASMCC_OP_I64_SHL,
    WASMCC_OP_I64_SHR_S,
    WASMCC_OP_I64_SHR_U,
    WASMCC_OP_I64_EQZ,
    WASMCC_OP_I64_EQ,
    WASMCC_OP_I64_NE,
    WASMCC_OP_I64_LT_S,
    WASMCC_OP_I64_LT_U,
    WASMCC_OP_I64_LE_S,
    WASMCC_OP_I64_LE_U,
    WASMCC_OP_I64_GT_S,
    WASMCC_OP_I64_GT_U,
    WASMCC_OP_I64_GE_S,
    WASMCC_OP_I64_GE_U,

    WASMCC_OP_I32_WRAP_I64,
    WASMCC_OP_I64_EXTEND_I32_S,
    WASMCC_OP_I64_EXTEND_I32_U,

    WASMCC_OP_CONST_F32,
    WASMCC_OP_CONST_F64,
    WASMCC_OP_LOAD_F32,
    WASMCC_OP_LOAD_F64,
    WASMCC_OP_STORE_F32,
    WASMCC_OP_STORE_F64,

    WASMCC_OP_F32_NEG,
    WASMCC_OP_F32_ADD,
    WASMCC_OP_F32_SUB,
    WASMCC_OP_F32_MUL,
    WASMCC_OP_F32_DIV,
    WASMCC_OP_F32_EQ,
    WASMCC_OP_F32_NE,
    WASMCC_OP_F32_LT,
    WASMCC_OP_F32_LE,
    WASMCC_OP_F32_GT,
    WASMCC_OP_F32_GE,

    WASMCC_OP_F64_NEG,
    WASMCC_OP_F64_ADD,
    WASMCC_OP_F64_SUB,
    WASMCC_OP_F64_MUL,
    WASMCC_OP_F64_DIV,
    WASMCC_OP_F64_EQ,
    WASMCC_OP_F64_NE,
    WASMCC_OP_F64_LT,
    WASMCC_OP_F64_LE,
    WASMCC_OP_F64_GT,
    WASMCC_OP_F64_GE,
    WASMCC_OP_F32_ABS,
    WASMCC_OP_F32_CEIL,
    WASMCC_OP_F32_FLOOR,
    WASMCC_OP_F32_TRUNC,
    WASMCC_OP_F32_NEAREST,
    WASMCC_OP_F32_SQRT,
    WASMCC_OP_F32_COPYSIGN,
    WASMCC_OP_F64_ABS,
    WASMCC_OP_F64_CEIL,
    WASMCC_OP_F64_FLOOR,
    WASMCC_OP_F64_TRUNC,
    WASMCC_OP_F64_NEAREST,
    WASMCC_OP_F64_SQRT,
    WASMCC_OP_F64_COPYSIGN,

    WASMCC_OP_F32_CONVERT_I32_S,
    WASMCC_OP_F32_CONVERT_I32_U,
    WASMCC_OP_F32_CONVERT_I64_S,
    WASMCC_OP_F32_CONVERT_I64_U,
    WASMCC_OP_F32_DEMOTE_F64,
    WASMCC_OP_F64_CONVERT_I32_S,
    WASMCC_OP_F64_CONVERT_I32_U,
    WASMCC_OP_F64_CONVERT_I64_S,
    WASMCC_OP_F64_CONVERT_I64_U,
    WASMCC_OP_F64_PROMOTE_F32,
    WASMCC_OP_I32_TRUNC_SAT_F32_S,
    WASMCC_OP_I32_TRUNC_SAT_F32_U,
    WASMCC_OP_I32_TRUNC_SAT_F64_S,
    WASMCC_OP_I32_TRUNC_SAT_F64_U,
    WASMCC_OP_I64_TRUNC_SAT_F32_S,
    WASMCC_OP_I64_TRUNC_SAT_F32_U,
    WASMCC_OP_I64_TRUNC_SAT_F64_S,
    WASMCC_OP_I64_TRUNC_SAT_F64_U,

    WASMCC_OP_BLOCK,
    WASMCC_OP_LOOP,
    WASMCC_OP_IF,
    WASMCC_OP_ELSE,
    WASMCC_OP_END,
    WASMCC_OP_BR,
    WASMCC_OP_BR_IF,
    WASMCC_OP_BR_TABLE,
    WASMCC_OP_RETURN,
    WASMCC_OP_DROP,
    WASMCC_OP_CALL,
    WASMCC_OP_CALL_INDIRECT,
    WASMCC_OP_MEMORY_COPY,
    WASMCC_OP_MEMORY_FILL,
    WASMCC_OP_SP_GET,
    WASMCC_OP_SP_SET,
    WASMCC_OP_FUNC_ADDR,
    WASMCC_OP_MEMORY_SIZE,
    WASMCC_OP_MEMORY_GROW,
    WASMCC_OP_DATA_END,
    WASMCC_OP_HEAP_BASE,
    WASMCC_OP_UNREACHABLE,

    WASMCC_OP_SIMD_OP,
    WASMCC_OP_SIMD_MEM,
    WASMCC_OP_SIMD_LANE,
    WASMCC_OP_SIMD_MEM_LANE,
    WASMCC_OP_SIMD_CONST16,
    WASMCC_OP_STACK_HIGH /* last, so that the numbers in object files stay */
} wasmcc_ir_op_kind;

typedef struct wasmcc_ir_br_table {
    const uint32_t *targets;
    uint32_t target_count;
    uint32_t default_target;
} wasmcc_ir_br_table;

typedef struct wasmcc_ir_sig {
    wasmcc_ir_vtype *params;
    size_t param_count;
    wasmcc_ir_vtype ret_type;
} wasmcc_ir_sig;

typedef struct wasmcc_ir_op {
    wasmcc_ir_op_kind kind;
    union {
        int32_t i32;
        int64_t i64;
        uint32_t u32;
        float f32;
        double f64;
        wasmcc_ir_vtype block_type;
        wasmcc_ir_br_table br_table;
        const uint8_t *simd16;
    } imm;
} wasmcc_ir_op;

typedef enum wasmcc_ir_reloc_kind {
    WASMCC_RELOC_DATA = 0,
    WASMCC_RELOC_FUNC
} wasmcc_ir_reloc_kind;

typedef struct wasmcc_ir_reloc {
    uint32_t offset;
    wasmcc_ir_reloc_kind kind;
    uint32_t target_id;
    uint32_t addend;
} wasmcc_ir_reloc;

typedef struct wasmcc_ir_frame_var {
    const char *name;
    uint32_t offset;
    uint32_t size;
    const char *type_name;
} wasmcc_ir_frame_var;

typedef struct wasmcc_ir_data_obj {
    uint32_t id;
    const char *name;
    const char *type_name;
    int is_static;
    int is_extern;
    int is_weak;
    uint32_t align;
    uint32_t size;
    uint8_t *bytes;
    wasmcc_ir_reloc *relocs;
    size_t reloc_count;
    size_t reloc_cap;
} wasmcc_ir_data_obj;

typedef struct wasmcc_ir_func {
    wasmcc_arena *arena; /* holds the growing arrays */
    uint32_t index;
    const char *name;
    const char *export_name;
    const char *import_module;
    const char *import_name;
    int is_import;
    int is_extern;
    int is_static;
    int is_weak;

    wasmcc_ir_vtype *param_types;
    size_t param_count;
    wasmcc_ir_vtype ret_type;

    wasmcc_ir_vtype *local_types;
    size_t local_count;
    size_t local_cap;

    uint32_t frame_size;
    wasmcc_ir_frame_var *frame_vars;
    size_t frame_var_count;
    size_t frame_var_cap;

    wasmcc_ir_op *ops;
    size_t op_count;
    size_t op_cap;
} wasmcc_ir_func;

/* Gives the name that the program uses for a linked name, for messages and debug data. */
typedef const char *(*wasmcc_readable_name_fn)(wasmcc_arena *arena, const char *linked_name);

typedef struct wasmcc_ir_debug_ext {
    uint8_t kind;
    const char *name;
    const char *detail;
} wasmcc_ir_debug_ext;

typedef struct wasmcc_ir_module {
    wasmcc_arena *arena;
    wasmcc_ir_func **funcs;
    size_t func_count;
    size_t func_cap;

    uint32_t data_base;
    uint8_t *data_bytes;
    size_t data_len;
    size_t data_cap;

    wasmcc_ir_data_obj *data_objs;
    size_t data_obj_count;
    size_t data_obj_cap;

    uint32_t *table_funcs;
    size_t table_func_count;
    size_t table_func_cap;

    wasmcc_ir_sig *indirect_sigs;
    size_t indirect_sig_count;
    size_t indirect_sig_cap;

    wasmcc_ir_debug_ext *debug_ext;
    size_t debug_ext_count;
    size_t debug_ext_cap;

    int debug_info;

    uint32_t *init_funcs;
    size_t init_func_count;
    size_t init_func_cap;
} wasmcc_ir_module;

void wasmcc_ir_module_init(wasmcc_ir_module *mod, wasmcc_arena *arena);

wasmcc_ir_func *wasmcc_ir_add_import(
    wasmcc_ir_module *mod,
    const char *name,
    const char *import_module,
    const char *import_name,
    const wasmcc_ir_vtype *param_types,
    size_t param_count,
    wasmcc_ir_vtype ret_type
);

wasmcc_ir_func *wasmcc_ir_add_func(
    wasmcc_ir_module *mod,
    const char *name,
    const char *export_name,
    const wasmcc_ir_vtype *param_types,
    size_t param_count,
    wasmcc_ir_vtype ret_type
);

wasmcc_ir_func *wasmcc_ir_add_extern_func(
    wasmcc_ir_module *mod,
    const char *name,
    const wasmcc_ir_vtype *param_types,
    size_t param_count,
    wasmcc_ir_vtype ret_type
);

uint32_t wasmcc_ir_add_data_obj(
    wasmcc_ir_module *mod,
    const char *name,
    int is_static,
    int is_extern,
    const void *bytes,
    size_t len,
    uint32_t align
);

void wasmcc_ir_data_add_reloc(
    wasmcc_ir_module *mod,
    uint32_t data_id,
    uint32_t offset,
    wasmcc_ir_reloc_kind kind,
    uint32_t target_id,
    uint32_t addend
);

uint32_t wasmcc_ir_add_data(
    wasmcc_ir_module *mod,
    const void *bytes,
    size_t len,
    uint32_t align
);

uint32_t wasmcc_ir_func_add_local(wasmcc_ir_func *fn, wasmcc_ir_vtype ty);
uint32_t wasmcc_ir_func_alloc_frame(wasmcc_ir_func *fn, uint32_t size, uint32_t align);
void wasmcc_ir_func_add_frame_var(
    wasmcc_ir_module *mod,
    wasmcc_ir_func *fn,
    const char *name,
    uint32_t offset,
    uint32_t size,
    const char *type_name
);

void wasmcc_ir_emit(wasmcc_ir_module *mod, wasmcc_ir_func *fn, wasmcc_ir_op_kind kind);
void wasmcc_ir_emit_i32(wasmcc_ir_module *mod, wasmcc_ir_func *fn, wasmcc_ir_op_kind kind, int32_t val);
void wasmcc_ir_emit_i64(wasmcc_ir_module *mod, wasmcc_ir_func *fn, wasmcc_ir_op_kind kind, int64_t val);
void wasmcc_ir_emit_u32(wasmcc_ir_module *mod, wasmcc_ir_func *fn, wasmcc_ir_op_kind kind, uint32_t val);
void wasmcc_ir_emit_f32(wasmcc_ir_module *mod, wasmcc_ir_func *fn, wasmcc_ir_op_kind kind, float val);
void wasmcc_ir_emit_f64(wasmcc_ir_module *mod, wasmcc_ir_func *fn, wasmcc_ir_op_kind kind, double val);
void wasmcc_ir_emit_block(wasmcc_ir_module *mod, wasmcc_ir_func *fn, wasmcc_ir_op_kind kind, wasmcc_ir_vtype bt);
void wasmcc_ir_emit_br_table(
    wasmcc_ir_module *mod,
    wasmcc_ir_func *fn,
    const uint32_t *targets,
    uint32_t target_count,
    uint32_t default_target
);
void wasmcc_ir_emit_call_indirect(wasmcc_ir_module *mod, wasmcc_ir_func *fn, uint32_t sig_idx);
void wasmcc_ir_emit_simd16(wasmcc_ir_module *mod, wasmcc_ir_func *fn, uint16_t sub_opcode, const uint8_t bytes[16]);

void wasmcc_ir_add_init_func(wasmcc_ir_module *mod, uint32_t func_idx);
uint32_t wasmcc_ir_add_table_func(wasmcc_ir_module *mod, uint32_t func_idx);
uint32_t wasmcc_ir_add_indirect_sig(
    wasmcc_ir_module *mod,
    const wasmcc_ir_vtype *params,
    size_t param_count,
    wasmcc_ir_vtype ret_type
);

void wasmcc_ir_add_debug_ext(
    wasmcc_ir_module *mod,
    uint8_t kind,
    const char *name,
    const char *detail
);

#endif /* WASMCC_IR_H */
