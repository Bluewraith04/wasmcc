#include "wasm_link/wasm_obj.h"
#include "driver/driver.h"

#include <string.h>

typedef struct wasmicc_obj_buf {
    wasmicc_arena *arena;
    uint8_t *data;
    size_t len;
    size_t cap;
} wasmicc_obj_buf;

static void obuf_init(wasmicc_obj_buf *b, wasmicc_arena *arena, size_t init_cap)
{
    b->arena = arena;
    b->len = 0u;
    b->cap = init_cap > 0u ? init_cap : 256u;
    b->data = (uint8_t *)wasmicc_arena_alloc(arena, b->cap);
}

static void obuf_grow(wasmicc_obj_buf *b, size_t extra)
{
    size_t need = b->len + extra;
    size_t nc;
    uint8_t *nd;
    if (need <= b->cap) return;
    nc = b->cap * 2u;
    while (nc < need) nc *= 2u;
    nd = (uint8_t *)wasmicc_arena_alloc(b->arena, nc);
    if (nd == NULL) { /* nothing more is written */
        b->data = NULL;
        b->cap = SIZE_MAX;
        return;
    }
    if (b->len > 0u && b->data != NULL) {
        memcpy(nd, b->data, b->len);
    }
    b->data = nd;
    b->cap = nc;
}

static void obuf_u8(wasmicc_obj_buf *b, uint8_t v)
{
    obuf_grow(b, 1u);
    if (b->data != NULL) b->data[b->len++] = v;
}

static void obuf_u16(wasmicc_obj_buf *b, uint16_t v)
{
    obuf_u8(b, (uint8_t)(v & 0xffu));
    obuf_u8(b, (uint8_t)((v >> 8) & 0xffu));
}

static void obuf_u32(wasmicc_obj_buf *b, uint32_t v)
{
    obuf_u8(b, (uint8_t)(v & 0xffu));
    obuf_u8(b, (uint8_t)((v >> 8) & 0xffu));
    obuf_u8(b, (uint8_t)((v >> 16) & 0xffu));
    obuf_u8(b, (uint8_t)((v >> 24) & 0xffu));
}

static void obuf_u64(wasmicc_obj_buf *b, uint64_t v)
{
    obuf_u32(b, (uint32_t)(v & 0xffffffffULL));
    obuf_u32(b, (uint32_t)((v >> 32) & 0xffffffffULL));
}

static void obuf_bytes(wasmicc_obj_buf *b, const void *src, size_t n)
{
    if (n == 0u || src == NULL) return;
    obuf_grow(b, n);
    if (b->data != NULL) {
        memcpy(b->data + b->len, src, n);
        b->len += n;
    }
}

static void obuf_str(wasmicc_obj_buf *b, const char *s)
{
    if (s == NULL) {
        obuf_u32(b, 0xffffffffu);
    } else {
        uint32_t slen = (uint32_t)strlen(s);
        obuf_u32(b, slen);
        obuf_bytes(b, s, slen);
    }
}

typedef struct wasmicc_obj_reader {
    const uint8_t *data;
    size_t len;
    size_t pos;
    int err;
} wasmicc_obj_reader;

static uint8_t rdr_u8(wasmicc_obj_reader *r)
{
    if (r->pos >= r->len) {
        r->err = 1;
        return 0u;
    }
    return r->data[r->pos++];
}

static uint16_t rdr_u16(wasmicc_obj_reader *r)
{
    uint16_t lo = rdr_u8(r);
    uint16_t hi = rdr_u8(r);
    return (uint16_t)(lo | (hi << 8));
}

static uint32_t rdr_u32(wasmicc_obj_reader *r)
{
    uint32_t b0 = rdr_u8(r);
    uint32_t b1 = rdr_u8(r);
    uint32_t b2 = rdr_u8(r);
    uint32_t b3 = rdr_u8(r);
    return b0 | (b1 << 8) | (b2 << 16) | (b3 << 24);
}

static uint64_t rdr_u64(wasmicc_obj_reader *r)
{
    uint64_t lo = rdr_u32(r);
    uint64_t hi = rdr_u32(r);
    return lo | (hi << 32);
}

/* Reads n value types; NULL when there are none or the file is too short. */
static wasmicc_ir_vtype *rdr_types(wasmicc_obj_reader *r, wasmicc_arena *arena, uint32_t n)
{
    wasmicc_ir_vtype *types;
    uint32_t i;
    if (n > r->len - r->pos) r->err = 1;
    if (n == 0u || r->err) return NULL;
    types = (wasmicc_ir_vtype *)wasmicc_arena_alloc(arena, n * sizeof(wasmicc_ir_vtype));
    for (i = 0u; i < n; ++i) types[i] = (wasmicc_ir_vtype)rdr_u8(r);
    return types;
}

static const char *rdr_str(wasmicc_obj_reader *r, wasmicc_arena *arena)
{
    uint32_t slen = rdr_u32(r);
    if (r->err || slen == 0xffffffffu) {
        return NULL;
    }
    if (r->pos + slen > r->len) {
        r->err = 1;
        return NULL;
    }
    {
        char *s = wasmicc_arena_strndup(arena, (const char *)(r->data + r->pos), slen);
        r->pos += slen;
        return s;
    }
}

static void obuf_types(wasmicc_obj_buf *b, const wasmicc_ir_vtype *types, size_t n)
{
    size_t i;
    for (i = 0u; i < n; ++i) obuf_u8(b, (uint8_t)types[i]);
}

/* The debug records of a front end, then the types of data objects and the variables in stack frames. */
static void write_debug_records(wasmicc_obj_buf *b, const wasmicc_ir_module *mod)
{
    size_t i, k;
    obuf_u32(b, (uint32_t)mod->debug_ext_count);
    for (i = 0u; i < mod->debug_ext_count; ++i) {
        obuf_u8(b, mod->debug_ext[i].kind);
        obuf_str(b, mod->debug_ext[i].name);
        obuf_str(b, mod->debug_ext[i].detail);
    }
    for (i = 0u; i < mod->data_obj_count; ++i) obuf_str(b, mod->data_objs[i].type_name);
    for (i = 0u; i < mod->func_count; ++i) {
        const wasmicc_ir_func *fn = mod->funcs[i];
        obuf_u32(b, (uint32_t)fn->frame_var_count);
        for (k = 0u; k < fn->frame_var_count; ++k) {
            obuf_str(b, fn->frame_vars[k].name);
            obuf_u32(b, fn->frame_vars[k].offset);
            obuf_u32(b, fn->frame_vars[k].size);
            obuf_str(b, fn->frame_vars[k].type_name);
        }
    }
}

static void read_debug_records(wasmicc_obj_reader *r, wasmicc_arena *arena, wasmicc_ir_module *mod)
{
    uint32_t n = rdr_u32(r), k;
    size_t i;
    mod->debug_info = 1;
    for (k = 0u; k < n && !r->err; ++k) {
        const uint8_t kind = rdr_u8(r);
        const char *name = rdr_str(r, arena), *detail = rdr_str(r, arena);
        if (name == NULL || detail == NULL) r->err = 1;
        else wasmicc_ir_add_debug_ext(mod, kind, name, detail);
    }
    for (i = 0u; i < mod->data_obj_count && !r->err; ++i) mod->data_objs[i].type_name = rdr_str(r, arena);
    for (i = 0u; i < mod->func_count && !r->err; ++i) {
        n = rdr_u32(r);
        for (k = 0u; k < n && !r->err; ++k) {
            const char *name = rdr_str(r, arena);
            const uint32_t offset = rdr_u32(r), size = rdr_u32(r);
            const char *type = rdr_str(r, arena);
            if (!r->err) wasmicc_ir_func_add_frame_var(mod, mod->funcs[i], name, offset, size, type);
        }
    }
}

int wasmicc_obj_write(
    wasmicc_arena *arena,
    const wasmicc_ir_module *mod,
    uint8_t **out_bytes,
    size_t *out_len
)
{
    wasmicc_obj_buf b;
    size_t i;

    if (arena == NULL || mod == NULL || out_bytes == NULL || out_len == NULL) {
        return 0;
    }

    obuf_init(&b, arena, 1024u);
    obuf_u8(&b, (uint8_t)WASMICC_OBJ_MAGIC_0);
    obuf_u8(&b, (uint8_t)WASMICC_OBJ_MAGIC_1);
    obuf_u8(&b, (uint8_t)WASMICC_OBJ_MAGIC_2);
    obuf_u8(&b, (uint8_t)WASMICC_OBJ_MAGIC_3);
    obuf_u32(&b, WASMICC_OBJ_FORMAT_VERSION);
    obuf_u16(&b, WASMICC_VERSION_MAJOR);
    obuf_u16(&b, WASMICC_VERSION_MINOR);
    obuf_u16(&b, WASMICC_VERSION_PATCH);

    obuf_u32(&b, mod->data_base);

    /* Indirect signatures */
    obuf_u32(&b, (uint32_t)mod->indirect_sig_count);
    for (i = 0u; i < mod->indirect_sig_count; ++i) {
        const wasmicc_ir_sig *sig = &mod->indirect_sigs[i];
        obuf_u32(&b, (uint32_t)sig->param_count);
        obuf_u8(&b, (uint8_t)sig->ret_type);
        obuf_types(&b, sig->params, sig->param_count);
    }

    /* Data objects */
    obuf_u32(&b, (uint32_t)mod->data_obj_count);
    for (i = 0u; i < mod->data_obj_count; ++i) {
        const wasmicc_ir_data_obj *obj = &mod->data_objs[i];
        size_t rk;
        obuf_str(&b, obj->name);
        obuf_u8(&b, (uint8_t)((obj->is_static ? 1u : 0u) | (obj->is_weak ? 2u : 0u)));
        obuf_u8(&b, (uint8_t)(obj->is_extern ? 1u : 0u));
        obuf_u32(&b, obj->align);
        obuf_u32(&b, obj->size);
        obuf_u8(&b, (uint8_t)(obj->bytes != NULL ? 1u : 0u));
        if (obj->bytes != NULL && obj->size > 0u) {
            obuf_bytes(&b, obj->bytes, obj->size);
        }
        obuf_u32(&b, (uint32_t)obj->reloc_count);
        for (rk = 0u; rk < obj->reloc_count; ++rk) {
            obuf_u32(&b, obj->relocs[rk].offset);
            obuf_u8(&b, (uint8_t)obj->relocs[rk].kind);
            obuf_u32(&b, obj->relocs[rk].target_id);
            obuf_u32(&b, obj->relocs[rk].addend);
        }
    }

    /* Functions */
    obuf_u32(&b, (uint32_t)mod->func_count);
    for (i = 0u; i < mod->func_count; ++i) {
        const wasmicc_ir_func *fn = mod->funcs[i];
        size_t p;
        obuf_str(&b, fn->name);
        obuf_str(&b, fn->export_name);
        obuf_str(&b, fn->import_module);
        obuf_str(&b, fn->import_name);
        obuf_u8(&b, (uint8_t)(fn->is_import ? 1u : 0u));
        obuf_u8(&b, (uint8_t)(fn->is_extern ? 1u : 0u));
        obuf_u8(&b, (uint8_t)((fn->is_static ? 1u : 0u) | (fn->is_weak ? 2u : 0u)));
        obuf_u8(&b, (uint8_t)fn->ret_type);
        obuf_u32(&b, (uint32_t)fn->param_count);
        obuf_types(&b, fn->param_types, fn->param_count);
        obuf_u32(&b, (uint32_t)fn->local_count);
        obuf_types(&b, fn->local_types, fn->local_count);
        obuf_u32(&b, fn->frame_size);
        obuf_u32(&b, (uint32_t)fn->op_count);
        for (p = 0u; p < fn->op_count; ++p) {
            const wasmicc_ir_op *op = &fn->ops[p];
            obuf_u8(&b, (uint8_t)op->kind);
            if (op->kind == WASMICC_OP_BR_TABLE) {
                uint32_t k;
                obuf_u32(&b, op->imm.br_table.target_count);
                obuf_u32(&b, op->imm.br_table.default_target);
                for (k = 0u; k < op->imm.br_table.target_count; ++k) {
                    obuf_u32(&b, op->imm.br_table.targets[k]);
                }
            } else if (op->kind == WASMICC_OP_SIMD_CONST16) {
                if (op->imm.simd16 != NULL) {
                    obuf_bytes(&b, op->imm.simd16, 18u);
                } else {
                    uint8_t zeros[18];
                    memset(zeros, 0, sizeof(zeros));
                    obuf_bytes(&b, zeros, 18u);
                }
            } else {
                uint64_t raw = 0u;
                memcpy(&raw, &op->imm, sizeof(uint64_t));
                obuf_u64(&b, raw);
            }
        }
    }

    if (mod->init_func_count > 0u || mod->debug_ext_count > 0u) {
        obuf_u32(&b, (uint32_t)mod->init_func_count);
        for (i = 0u; i < mod->init_func_count; ++i) {
            obuf_u32(&b, mod->init_funcs[i]);
        }
    }
    if (mod->debug_ext_count > 0u) write_debug_records(&b, mod);

    *out_bytes = b.data;
    *out_len = b.len;
    return b.data != NULL;
}

int wasmicc_obj_read(
    wasmicc_arena *arena,
    const uint8_t *bytes,
    size_t len,
    wasmicc_ir_module *out_mod,
    const char **out_err
)
{
    wasmicc_obj_reader r;
    uint32_t fmt_ver;
    uint16_t maj, min, pat;
    uint32_t sig_cnt, data_cnt, func_cnt;
    size_t i;

    if (arena == NULL || bytes == NULL || out_mod == NULL) {
        if (out_err != NULL) *out_err = "invalid object reader arguments";
        return 0;
    }
    r.data = bytes;
    r.len = len;
    r.pos = 0u;
    r.err = 0;

    if (len < 14u ||
        rdr_u8(&r) != (uint8_t)WASMICC_OBJ_MAGIC_0 ||
        rdr_u8(&r) != (uint8_t)WASMICC_OBJ_MAGIC_1 ||
        rdr_u8(&r) != (uint8_t)WASMICC_OBJ_MAGIC_2 ||
        rdr_u8(&r) != (uint8_t)WASMICC_OBJ_MAGIC_3) {
        if (out_err != NULL) *out_err = "not a valid wasmicc object file";
        return 0;
    }

    fmt_ver = rdr_u32(&r);
    maj = rdr_u16(&r);
    min = rdr_u16(&r);
    pat = rdr_u16(&r);
    if (r.err || fmt_ver != WASMICC_OBJ_FORMAT_VERSION ||
        maj != WASMICC_VERSION_MAJOR ||
        min != WASMICC_VERSION_MINOR ||
        pat != WASMICC_VERSION_PATCH) {
        if (out_err != NULL) {
            *out_err = "incompatible object file version (compiled with a different wasmicc version)";
        }
        return 0;
    }

    wasmicc_ir_module_init(out_mod, arena);
    out_mod->data_base = rdr_u32(&r);

    /* Indirect signatures */
    sig_cnt = rdr_u32(&r);
    for (i = 0u; i < sig_cnt && !r.err; ++i) {
        uint32_t pc = rdr_u32(&r);
        wasmicc_ir_vtype rt = (wasmicc_ir_vtype)rdr_u8(&r);
        const wasmicc_ir_vtype *pt = rdr_types(&r, arena, pc);
        if (!r.err) wasmicc_ir_add_indirect_sig(out_mod, pt, pc, rt);
    }

    /* Data objects */
    data_cnt = rdr_u32(&r);
    for (i = 0u; i < data_cnt && !r.err; ++i) {
        const char *name = rdr_str(&r, arena);
        uint8_t sflags = rdr_u8(&r);
        int is_static = (sflags & 1u) != 0u;
        int is_weak = (sflags & 2u) != 0u;
        int is_extern = rdr_u8(&r) != 0u;
        uint32_t align = rdr_u32(&r);
        uint32_t size = rdr_u32(&r);
        int has_bytes = rdr_u8(&r) != 0u;
        const uint8_t *bptr = NULL;
        uint32_t did;
        uint32_t rcnt, rk;
        if (has_bytes && size > 0u) {
            if (r.pos + size > r.len) {
                r.err = 1;
                break;
            }
            bptr = r.data + r.pos;
            r.pos += size;
        }
        did = wasmicc_ir_add_data_obj(out_mod, name, is_static, is_extern, bptr, size, align);
        if (did < out_mod->data_obj_count) {
            out_mod->data_objs[did].is_weak = is_weak;
        }
        rcnt = rdr_u32(&r);
        for (rk = 0u; rk < rcnt && !r.err; ++rk) {
            uint32_t off = rdr_u32(&r);
            wasmicc_ir_reloc_kind kind = (wasmicc_ir_reloc_kind)rdr_u8(&r);
            uint32_t tid = rdr_u32(&r);
            uint32_t add = rdr_u32(&r);
            wasmicc_ir_data_add_reloc(out_mod, did, off, kind, tid, add);
        }
    }

    /* Functions */
    func_cnt = rdr_u32(&r);
    for (i = 0u; i < func_cnt && !r.err; ++i) {
        const char *name = rdr_str(&r, arena);
        const char *export_name = rdr_str(&r, arena);
        const char *import_module = rdr_str(&r, arena);
        const char *import_name = rdr_str(&r, arena);
        int is_import = rdr_u8(&r) != 0u;
        int is_extern = rdr_u8(&r) != 0u;
        uint8_t sflags = rdr_u8(&r);
        int is_static = (sflags & 1u) != 0u;
        int is_weak = (sflags & 2u) != 0u;
        wasmicc_ir_vtype ret_type = (wasmicc_ir_vtype)rdr_u8(&r);
        uint32_t pcount = rdr_u32(&r);
        const wasmicc_ir_vtype *ptypes = rdr_types(&r, arena, pcount);
        uint32_t lcount;
        wasmicc_ir_func *fn;
        uint32_t p, op_cnt;

        if (r.err) break;
        if (is_import) {
            fn = wasmicc_ir_add_import(out_mod, name, import_module, import_name, ptypes, pcount, ret_type);
        } else if (is_extern) {
            fn = wasmicc_ir_add_extern_func(out_mod, name, ptypes, pcount, ret_type);
        } else {
            fn = wasmicc_ir_add_func(out_mod, name, export_name, ptypes, pcount, ret_type);
        }
        if (fn == NULL) {
            r.err = 1;
            break;
        }
        fn->is_static = is_static;
        fn->is_weak = is_weak;

        lcount = rdr_u32(&r);
        for (p = 0u; p < lcount && !r.err; ++p) {
            wasmicc_ir_func_add_local(fn, (wasmicc_ir_vtype)rdr_u8(&r));
        }
        fn->frame_size = rdr_u32(&r);
        op_cnt = rdr_u32(&r);
        for (p = 0u; p < op_cnt && !r.err; ++p) {
            wasmicc_ir_op_kind kind = (wasmicc_ir_op_kind)rdr_u8(&r);
            if (kind == WASMICC_OP_BR_TABLE) {
                uint32_t tcnt = rdr_u32(&r);
                uint32_t dflt = rdr_u32(&r);
                uint32_t *tgts = NULL;
                uint32_t k;
                if (tcnt > 0u) {
                    tgts = (uint32_t *)wasmicc_arena_alloc(arena, tcnt * sizeof(uint32_t));
                    for (k = 0u; k < tcnt; ++k) {
                        tgts[k] = rdr_u32(&r);
                    }
                }
                wasmicc_ir_emit_br_table(out_mod, fn, tgts, tcnt, dflt);
            } else if (kind == WASMICC_OP_SIMD_CONST16) {
                uint8_t raw18[18];
                uint32_t k;
                for (k = 0u; k < 18u; ++k) {
                    raw18[k] = rdr_u8(&r);
                }
                wasmicc_ir_emit_simd16(
                    out_mod,
                    fn,
                    (uint16_t)((uint16_t)raw18[0] | ((uint16_t)raw18[1] << 8u)),
                    raw18 + 2
                );
            } else {
                wasmicc_ir_emit_i64(out_mod, fn, kind, (int64_t)rdr_u64(&r)); /* the bits of any operand */
            }
        }
    }

    if (!r.err && r.pos < r.len) {
        uint32_t icnt = rdr_u32(&r);
        for (i = 0u; i < icnt && !r.err; ++i) {
            wasmicc_ir_add_init_func(out_mod, rdr_u32(&r));
        }
    }
    if (!r.err && r.pos < r.len) read_debug_records(&r, arena, out_mod);

    if (r.err) {
        if (out_err != NULL) *out_err = "corrupted or truncated object file";
        return 0;
    }
    return 1;
}
