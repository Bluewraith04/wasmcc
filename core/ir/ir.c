#include "ir/ir.h"

#include <string.h>

#define WASMCC_IR_DATA_BASE 0x10000u

static uint32_t wasmcc_ir_align_up(uint32_t v, uint32_t align)
{
    if (align <= 1u) {
        return v;
    }
    return (v + align - 1u) & ~(align - 1u);
}

void wasmcc_ir_module_init(wasmcc_ir_module *mod, wasmcc_arena *arena)
{
    if (mod == NULL) {
        return;
    }
    memset(mod, 0, sizeof(*mod));
    mod->arena = arena;
    mod->data_base = WASMCC_IR_DATA_BASE;
}

static wasmcc_ir_func *wasmcc_ir_alloc_func(
    wasmcc_ir_module *mod,
    const char *name,
    const wasmcc_ir_vtype *param_types,
    size_t param_count,
    wasmcc_ir_vtype ret_type
)
{
    wasmcc_ir_func *fn;
    if (mod == NULL || mod->arena == NULL) {
        return NULL;
    }
    fn = (wasmcc_ir_func *)wasmcc_arena_calloc(mod->arena, 1u, sizeof(wasmcc_ir_func));
    if (fn == NULL) {
        return NULL;
    }
    fn->arena = mod->arena;
    fn->name = name;
    fn->ret_type = ret_type;
    fn->param_count = param_count;
    if (param_count > 0u && param_types != NULL) {
        fn->param_types = (wasmcc_ir_vtype *)wasmcc_arena_alloc(
            mod->arena, param_count * sizeof(wasmcc_ir_vtype));
        if (fn->param_types != NULL) {
            memcpy(fn->param_types, param_types, param_count * sizeof(wasmcc_ir_vtype));
        }
    }

    {
        wasmcc_ir_func **nf = (wasmcc_ir_func **)wasmcc_arena_grow(
            mod->arena, mod->funcs, mod->func_count, &mod->func_cap, sizeof(wasmcc_ir_func *), 16u);
        if (nf == NULL) return NULL;
        mod->funcs = nf;
    }

    fn->index = (uint32_t)mod->func_count;
    fn->local_cap = 256u;
    fn->local_types = (wasmcc_ir_vtype *)wasmcc_arena_alloc(
        mod->arena, fn->local_cap * sizeof(wasmcc_ir_vtype));
    mod->funcs[mod->func_count++] = fn;
    return fn;
}

wasmcc_ir_func *wasmcc_ir_add_import(
    wasmcc_ir_module *mod,
    const char *name,
    const char *import_module,
    const char *import_name,
    const wasmcc_ir_vtype *param_types,
    size_t param_count,
    wasmcc_ir_vtype ret_type
)
{
    wasmcc_ir_func *fn = wasmcc_ir_alloc_func(mod, name, param_types, param_count, ret_type);
    if (fn != NULL) {
        fn->is_import = 1;
        fn->import_module = import_module;
        fn->import_name = import_name;
    }
    return fn;
}

wasmcc_ir_func *wasmcc_ir_add_func(
    wasmcc_ir_module *mod,
    const char *name,
    const char *export_name,
    const wasmcc_ir_vtype *param_types,
    size_t param_count,
    wasmcc_ir_vtype ret_type
)
{
    wasmcc_ir_func *fn = wasmcc_ir_alloc_func(mod, name, param_types, param_count, ret_type);
    if (fn != NULL) {
        fn->is_import = 0;
        fn->export_name = export_name;
    }
    return fn;
}

wasmcc_ir_func *wasmcc_ir_add_extern_func(
    wasmcc_ir_module *mod,
    const char *name,
    const wasmcc_ir_vtype *param_types,
    size_t param_count,
    wasmcc_ir_vtype ret_type
)
{
    wasmcc_ir_func *fn = wasmcc_ir_alloc_func(mod, name, param_types, param_count, ret_type);
    if (fn != NULL) {
        fn->is_extern = 1;
    }
    return fn;
}

uint32_t wasmcc_ir_add_data_obj(
    wasmcc_ir_module *mod,
    const char *name,
    int is_static,
    int is_extern,
    const void *bytes,
    size_t len,
    uint32_t align
)
{
    uint32_t id;
    wasmcc_ir_data_obj *obj;

    if (mod == NULL || mod->arena == NULL) {
        return 0u;
    }
    {
        wasmcc_ir_data_obj *no = (wasmcc_ir_data_obj *)wasmcc_arena_grow(
            mod->arena, mod->data_objs, mod->data_obj_count, &mod->data_obj_cap, sizeof(wasmcc_ir_data_obj), 16u);
        if (no == NULL) return 0u;
        mod->data_objs = no;
    }

    id = (uint32_t)mod->data_obj_count;
    obj = &mod->data_objs[mod->data_obj_count++];
    memset(obj, 0, sizeof(*obj));
    obj->id = id;
    obj->name = name;
    obj->is_static = is_static;
    obj->is_extern = is_extern;
    obj->align = align > 0u ? align : 1u;
    obj->size = (uint32_t)len;
    if (!is_extern && len > 0u && bytes != NULL) {
        obj->bytes = (uint8_t *)wasmcc_arena_alloc(mod->arena, len);
        if (obj->bytes != NULL) {
            memcpy(obj->bytes, bytes, len);
        }
    }
    return id;
}

uint32_t wasmcc_ir_add_data(
    wasmcc_ir_module *mod,
    const void *bytes,
    size_t len,
    uint32_t align
)
{
    return wasmcc_ir_add_data_obj(mod, NULL, 1, 0, bytes, len, align);
}

void wasmcc_ir_data_add_reloc(
    wasmcc_ir_module *mod,
    uint32_t data_id,
    uint32_t offset,
    wasmcc_ir_reloc_kind kind,
    uint32_t target_id,
    uint32_t addend
)
{
    wasmcc_ir_data_obj *obj;
    if (mod == NULL || mod->arena == NULL || data_id >= mod->data_obj_count) {
        return;
    }
    obj = &mod->data_objs[data_id];
    {
        wasmcc_ir_reloc *nr = (wasmcc_ir_reloc *)wasmcc_arena_grow(
            mod->arena, obj->relocs, obj->reloc_count, &obj->reloc_cap, sizeof(wasmcc_ir_reloc), 8u);
        if (nr == NULL) return;
        obj->relocs = nr;
    }
    obj->relocs[obj->reloc_count].offset = offset;
    obj->relocs[obj->reloc_count].kind = kind;
    obj->relocs[obj->reloc_count].target_id = target_id;
    obj->relocs[obj->reloc_count].addend = addend;
    obj->reloc_count++;
}

uint32_t wasmcc_ir_func_add_local(wasmcc_ir_func *fn, wasmcc_ir_vtype ty)
{
    uint32_t idx;
    if (fn == NULL) {
        return 0u;
    }
    {
        wasmcc_ir_vtype *nt = (wasmcc_ir_vtype *)wasmcc_arena_grow(
            fn->arena, fn->local_types, fn->local_count, &fn->local_cap, sizeof(wasmcc_ir_vtype), 256u);
        if (nt == NULL) return 0u;
        fn->local_types = nt;
    }
    idx = (uint32_t)(fn->param_count + fn->local_count);
    fn->local_types[fn->local_count++] = ty;
    return idx;
}

uint32_t wasmcc_ir_func_alloc_frame(wasmcc_ir_func *fn, uint32_t size, uint32_t align)
{
    uint32_t off;
    if (fn == NULL) {
        return 0u;
    }
    off = wasmcc_ir_align_up(fn->frame_size, align);
    fn->frame_size = off + (size > 0u ? size : 1u);
    return off;
}

void wasmcc_ir_func_add_frame_var(
    wasmcc_ir_module *mod,
    wasmcc_ir_func *fn,
    const char *name,
    uint32_t offset,
    uint32_t size,
    const char *type_name
)
{
    wasmcc_ir_frame_var *fv;
    if (mod == NULL || mod->arena == NULL || fn == NULL || name == NULL) {
        return;
    }
    {
        wasmcc_ir_frame_var *nf = (wasmcc_ir_frame_var *)wasmcc_arena_grow(
            mod->arena, fn->frame_vars, fn->frame_var_count, &fn->frame_var_cap, sizeof(wasmcc_ir_frame_var), 8u);
        if (nf == NULL) return;
        fn->frame_vars = nf;
    }
    fv = &fn->frame_vars[fn->frame_var_count++];
    fv->name = wasmcc_arena_strndup(mod->arena, name, strlen(name));
    fv->offset = offset;
    fv->size = size;
    fv->type_name = type_name != NULL
        ? wasmcc_arena_strndup(mod->arena, type_name, strlen(type_name)) : NULL;
}

/* Adds an empty instruction to fn; NULL when there is no room for it. */
static wasmcc_ir_op *add_op(wasmcc_ir_module *mod, wasmcc_ir_func *fn, wasmcc_ir_op_kind kind)
{
    wasmcc_ir_op *op;
    if (mod == NULL || mod->arena == NULL || fn == NULL) return NULL;
    op = (wasmcc_ir_op *)wasmcc_arena_grow(mod->arena, fn->ops, fn->op_count, &fn->op_cap, sizeof(wasmcc_ir_op), 64u);
    if (op == NULL) return NULL;
    fn->ops = op;
    op += fn->op_count++;
    memset(op, 0, sizeof(*op));
    op->kind = kind;
    return op;
}

void wasmcc_ir_emit(wasmcc_ir_module *mod, wasmcc_ir_func *fn, wasmcc_ir_op_kind kind)
{
    (void)add_op(mod, fn, kind);
}

void wasmcc_ir_emit_i32(wasmcc_ir_module *mod, wasmcc_ir_func *fn, wasmcc_ir_op_kind kind, int32_t val)
{
    wasmcc_ir_op *op = add_op(mod, fn, kind);
    if (op != NULL) op->imm.i32 = val;
}

void wasmcc_ir_emit_i64(wasmcc_ir_module *mod, wasmcc_ir_func *fn, wasmcc_ir_op_kind kind, int64_t val)
{
    wasmcc_ir_op *op = add_op(mod, fn, kind);
    if (op != NULL) op->imm.i64 = val;
}

void wasmcc_ir_emit_u32(wasmcc_ir_module *mod, wasmcc_ir_func *fn, wasmcc_ir_op_kind kind, uint32_t val)
{
    wasmcc_ir_op *op = add_op(mod, fn, kind);
    if (op != NULL) op->imm.u32 = val;
}

void wasmcc_ir_emit_f32(wasmcc_ir_module *mod, wasmcc_ir_func *fn, wasmcc_ir_op_kind kind, float val)
{
    wasmcc_ir_op *op = add_op(mod, fn, kind);
    if (op != NULL) op->imm.f32 = val;
}

void wasmcc_ir_emit_f64(wasmcc_ir_module *mod, wasmcc_ir_func *fn, wasmcc_ir_op_kind kind, double val)
{
    wasmcc_ir_op *op = add_op(mod, fn, kind);
    if (op != NULL) op->imm.f64 = val;
}

void wasmcc_ir_emit_block(wasmcc_ir_module *mod, wasmcc_ir_func *fn, wasmcc_ir_op_kind kind, wasmcc_ir_vtype bt)
{
    wasmcc_ir_op *op = add_op(mod, fn, kind);
    if (op != NULL) op->imm.block_type = bt;
}

void wasmcc_ir_emit_br_table(
    wasmcc_ir_module *mod,
    wasmcc_ir_func *fn,
    const uint32_t *targets,
    uint32_t target_count,
    uint32_t default_target
)
{
    wasmcc_ir_op *op;
    uint32_t *copy = NULL;
    if (mod == NULL || mod->arena == NULL) {
        return;
    }
    if (target_count > 0u && targets != NULL) {
        copy = (uint32_t *)wasmcc_arena_alloc(mod->arena, (size_t)target_count * sizeof(uint32_t));
        if (copy != NULL) {
            memcpy(copy, targets, (size_t)target_count * sizeof(uint32_t));
        }
    }
    op = add_op(mod, fn, WASMCC_OP_BR_TABLE);
    if (op == NULL) return;
    op->imm.br_table.targets = copy;
    op->imm.br_table.target_count = target_count;
    op->imm.br_table.default_target = default_target;
}

void wasmcc_ir_emit_call_indirect(wasmcc_ir_module *mod, wasmcc_ir_func *fn, uint32_t sig_idx)
{
    wasmcc_ir_emit_u32(mod, fn, WASMCC_OP_CALL_INDIRECT, sig_idx);
}

void wasmcc_ir_emit_simd16(wasmcc_ir_module *mod, wasmcc_ir_func *fn, uint16_t sub_opcode, const uint8_t bytes[16])
{
    wasmcc_ir_op *op;
    uint8_t *copy;
    if (mod == NULL || mod->arena == NULL || bytes == NULL) {
        return;
    }
    copy = (uint8_t *)wasmcc_arena_alloc(mod->arena, 18u);
    if (copy == NULL) {
        return;
    }
    copy[0] = (uint8_t)(sub_opcode & 0xffu);
    copy[1] = (uint8_t)((sub_opcode >> 8u) & 0xffu);
    memcpy(copy + 2, bytes, 16u);
    op = add_op(mod, fn, WASMCC_OP_SIMD_CONST16);
    if (op != NULL) op->imm.simd16 = copy;
}

uint32_t wasmcc_ir_add_table_func(wasmcc_ir_module *mod, uint32_t func_idx)
{
    size_t i;
    if (mod == NULL || mod->arena == NULL) {
        return 0u;
    }
    for (i = 0u; i < mod->table_func_count; ++i) {
        if (mod->table_funcs[i] == func_idx) {
            return (uint32_t)(i + 1u);
        }
    }
    {
        uint32_t *nt = (uint32_t *)wasmcc_arena_grow(
            mod->arena, mod->table_funcs, mod->table_func_count, &mod->table_func_cap, sizeof(uint32_t), 16u);
        if (nt == NULL) return 0u;
        mod->table_funcs = nt;
    }
    mod->table_funcs[mod->table_func_count++] = func_idx;
    return (uint32_t)mod->table_func_count; /* 1-based; slot 0 reserved for NULL */
}

uint32_t wasmcc_ir_add_indirect_sig(
    wasmcc_ir_module *mod,
    const wasmcc_ir_vtype *params,
    size_t param_count,
    wasmcc_ir_vtype ret_type
)
{
    size_t i;
    if (mod == NULL || mod->arena == NULL) {
        return 0u;
    }
    for (i = 0u; i < mod->indirect_sig_count; ++i) {
        if (mod->indirect_sigs[i].param_count == param_count &&
            mod->indirect_sigs[i].ret_type == ret_type) {
            if (param_count == 0u ||
                memcmp(mod->indirect_sigs[i].params, params, param_count * sizeof(wasmcc_ir_vtype)) == 0) {
                return (uint32_t)i;
            }
        }
    }
    {
        wasmcc_ir_sig *ns = (wasmcc_ir_sig *)wasmcc_arena_grow(
            mod->arena, mod->indirect_sigs, mod->indirect_sig_count, &mod->indirect_sig_cap, sizeof(wasmcc_ir_sig), 16u);
        if (ns == NULL) return 0u;
        mod->indirect_sigs = ns;
    }
    {
        wasmcc_ir_sig *s = &mod->indirect_sigs[mod->indirect_sig_count];
        s->param_count = param_count;
        s->ret_type = ret_type;
        if (param_count > 0u && params != NULL) {
            s->params = (wasmcc_ir_vtype *)wasmcc_arena_alloc(
                mod->arena, param_count * sizeof(wasmcc_ir_vtype));
            if (s->params != NULL) {
                memcpy(s->params, params, param_count * sizeof(wasmcc_ir_vtype));
            }
        } else {
            s->params = NULL;
        }
    }
    return (uint32_t)mod->indirect_sig_count++;
}

void wasmcc_ir_add_debug_ext(
    wasmcc_ir_module *mod,
    uint8_t kind,
    const char *name,
    const char *detail
)
{
    if (mod == NULL || mod->arena == NULL) {
        return;
    }
    {
        wasmcc_ir_debug_ext *nr = (wasmcc_ir_debug_ext *)wasmcc_arena_grow(
            mod->arena, mod->debug_ext, mod->debug_ext_count, &mod->debug_ext_cap, sizeof(*mod->debug_ext), 16u);
        if (nr == NULL) return;
        mod->debug_ext = nr;
    }
    mod->debug_ext[mod->debug_ext_count].kind = kind;
    mod->debug_ext[mod->debug_ext_count].name = name;
    mod->debug_ext[mod->debug_ext_count].detail = detail;
    mod->debug_ext_count++;
}

void wasmcc_ir_add_init_func(wasmcc_ir_module *mod, uint32_t func_idx)
{
    if (mod == NULL || mod->arena == NULL) {
        return;
    }
    {
        uint32_t *ni = (uint32_t *)wasmcc_arena_grow(
            mod->arena, mod->init_funcs, mod->init_func_count, &mod->init_func_cap, sizeof(uint32_t), 8u);
        if (ni == NULL) return;
        mod->init_funcs = ni;
    }
    mod->init_funcs[mod->init_func_count++] = func_idx;
}
