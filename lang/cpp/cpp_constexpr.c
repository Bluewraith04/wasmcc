/* Constant evaluation of C++ expressions and constexpr functions, on simulated memory. */
#include "cpp_internal.h"

#include <string.h>

#define CE_MAX_STEPS 1048576u /* statements, like Clang */
#define CE_MAX_DEPTH 512      /* calls, like Clang */
#define CE_MAX_MEMORY (64u * 1024u * 1024u)
#define CE_SIZE_CLASSES 27u   /* powers of two up to CE_MAX_MEMORY */

/* A scalar; a pointer is the address of simulated memory, and an array or class is its own address. */
typedef struct ce_val {
    const wasmicc_c_type *type;
    int64_t i;
    double f;
} ce_val;

/* What is known about one byte of memory. */
enum { CE_UNKNOWN = 0, CE_KNOWN = 1, CE_POINTER = 2 /* the first byte of a pointer that is not null */ };

/* One object, with unused addresses after it. */
typedef struct ce_block {
    uint32_t base;
    uint32_t size;
    uint8_t *bytes;
    uint8_t *state;
    const wasmicc_cx_sym *sym;  /* the variable or function it is, if any */
    const wasmicc_cx_expr *lit; /* the string literal it is, if any */
    int is_const;
    int is_dead; /* its function has returned */
} ce_block;

typedef struct ce_slot {
    const wasmicc_cx_sym *sym;
    uint32_t addr;
} ce_slot;

typedef enum ce_flow { CE_NEXT = 0, CE_RETURN, CE_BREAK, CE_CONTINUE } ce_flow;

typedef struct ce_ctx {
    wasmicc_arena mem;
    int has_mem;
    ce_block *blocks;
    size_t block_count;
    size_t block_cap;
    ce_slot *slots;
    size_t slot_count;
    size_t slot_cap;
    size_t frame; /* the first slot of the current function */
    uint32_t next_base;
    uint32_t used;
    uint32_t ret_addr; /* the object the current function returns, else 0 */
    ce_val ret;
    const wasmicc_cx_stmt *seek; /* the case label that a switch jumps to */
    ce_flow flow;
    int depth;
    int is_start; /* finds a value for the start of the program, so any const object that has one can be read */
    uint32_t steps;
    void *spare[CE_SIZE_CLASSES]; /* memory to use again, by size; each piece starts with the next one's address */
    const cx_parser *p;           /* NULL when nobody asks why the evaluation stopped */
    wasmicc_span here;            /* the last statement or call outside the library */
    cx_eval_stop stop;
} ce_ctx;

static int ce_eval(ce_ctx *ctx, const wasmicc_cx_expr *e, ce_val *out);
static int ce_addr(ce_ctx *ctx, const wasmicc_cx_expr *e, uint32_t *out);
static int ce_into(ce_ctx *ctx, const wasmicc_cx_expr *e, uint32_t addr, const wasmicc_c_type *ct);
static int ce_stmt(ce_ctx *ctx, const wasmicc_cx_stmt *s);

/* ---------- Memory ---------- */

static void ce_init(ce_ctx *ctx, const cx_parser *p, wasmicc_span sp)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->next_base = 64u;
    ctx->p = p;
    ctx->here = sp;
}

/* Records the limit that ends the evaluation. */
static int ce_stop(ce_ctx *ctx, const char *why)
{
    if (ctx->stop.why == NULL) {
        ctx->stop.why = why;
        ctx->stop.at = ctx->here;
    }
    return 0;
}

static void ce_go_to(ce_ctx *ctx, wasmicc_span sp)
{
    if (ctx->p != NULL && !cx_in_library(ctx->p, sp)) ctx->here = sp;
}

static void ce_end(ce_ctx *ctx)
{
    if (ctx->has_mem) wasmicc_arena_destroy(&ctx->mem);
}

static void *ce_alloc(ce_ctx *ctx, size_t size)
{
    if (!ctx->has_mem) {
        wasmicc_arena_init(&ctx->mem, 4096u);
        ctx->has_mem = 1;
    }
    if (size > CE_MAX_MEMORY - ctx->used) {
        (void)ce_stop(ctx, "the evaluation stopped here: it needs more than 64 MB of memory");
        return NULL;
    }
    ctx->used += (uint32_t)size;
    return wasmicc_arena_calloc(&ctx->mem, 1u, size > 0u ? size : 1u);
}

static size_t ce_size_class(size_t size)
{
    size_t k = 4u;
    while (k + 1u < CE_SIZE_CLASSES && ((size_t)1 << k) < size) k++;
    return k;
}

/* Gives memory of at least that size, all zero; ce_give takes it back. */
static void *ce_take(ce_ctx *ctx, size_t size)
{
    size_t k = ce_size_class(size);
    void *piece = ctx->spare[k];
    if (piece == NULL) return ce_alloc(ctx, size > CE_MAX_MEMORY ? size : (size_t)1 << k);
    memcpy(&ctx->spare[k], piece, sizeof(void *));
    memset(piece, 0, size > sizeof(void *) ? size : sizeof(void *));
    return piece;
}

static void ce_give(ce_ctx *ctx, void *piece, size_t size)
{
    size_t k = ce_size_class(size);
    memcpy(piece, &ctx->spare[k], sizeof(void *));
    ctx->spare[k] = piece;
}

/* Makes room for one more element in a list, or returns NULL. */
static void *ce_grow(ce_ctx *ctx, void *list, size_t cnt, size_t *cap, size_t elem_size)
{
    size_t nc = *cap == 0u ? 16u : *cap * 2u;
    void *bigger;
    if (cnt < *cap) return list;
    bigger = ce_alloc(ctx, nc * elem_size);
    if (bigger == NULL) return NULL;
    if (cnt > 0u) memcpy(bigger, list, cnt * elem_size);
    *cap = nc;
    return bigger;
}

/* Adds an object of that size whose bytes are unknown. */
static ce_block *ce_new_block(ce_ctx *ctx, uint32_t size)
{
    ce_block *list, *b;
    uint8_t *bytes;
    if (size > CE_MAX_MEMORY || size > UINT32_MAX - 64u - ctx->next_base) {
        (void)ce_stop(ctx, "the evaluation stopped here: it needs more than 64 MB of memory");
        return NULL;
    }
    bytes = (uint8_t *)ce_take(ctx, (size_t)size * 2u);
    if (bytes == NULL) return NULL;
    ctx->steps += size / 1024u; /* large objects take time too */
    list = (ce_block *)ce_grow(ctx, ctx->blocks, ctx->block_count, &ctx->block_cap, sizeof(ce_block));
    if (list == NULL) return NULL;
    ctx->blocks = list;
    b = &list[ctx->block_count++];
    memset(b, 0, sizeof(*b));
    b->base = ctx->next_base;
    b->size = size;
    b->bytes = bytes;
    b->state = bytes + size;
    ctx->next_base += (size + 47u) & ~15u;
    return b;
}

/* Ends the life of the objects from number first on, except literals, functions and globals. */
static void ce_drop(ce_ctx *ctx, size_t first)
{
    size_t k, kept = first;
    for (k = first; k < ctx->block_count; ++k) {
        ce_block *b = &ctx->blocks[k];
        if (b->sym != NULL || b->lit != NULL) ctx->blocks[kept++] = *b;
        else ce_give(ctx, b->bytes, (size_t)b->size * 2u);
    }
    ctx->block_count = kept;
}

/* Finds the object that an address lies in or just after. */
static ce_block *ce_find_block(const ce_ctx *ctx, uint32_t addr)
{
    size_t lo = 0u, hi = ctx->block_count;
    while (lo < hi) {
        size_t mid = (lo + hi) / 2u;
        if (ctx->blocks[mid].base <= addr) lo = mid + 1u;
        else hi = mid;
    }
    if (lo == 0u || addr - ctx->blocks[lo - 1u].base > ctx->blocks[lo - 1u].size) return NULL;
    return &ctx->blocks[lo - 1u];
}

/* Finds size bytes at addr; NULL when they are not all in one live object. */
static ce_block *ce_range(const ce_ctx *ctx, uint32_t addr, uint32_t size, uint32_t *out_off)
{
    ce_block *b = ce_find_block(ctx, addr);
    if (b == NULL || b->is_dead || size > b->size - (addr - b->base)) return NULL;
    *out_off = addr - b->base;
    return b;
}

static const wasmicc_c_type *ce_type(const wasmicc_cx_type *t)
{
    return t != NULL && t->c_type != NULL ? t->c_type : wasmicc_c_type_prim(WASMICC_CTYPE_INT);
}

static int ce_is_object(const wasmicc_c_type *ct)
{
    return ct->kind == WASMICC_CTYPE_STRUCT || ct->kind == WASMICC_CTYPE_UNION || ct->kind == WASMICC_CTYPE_ARRAY;
}

/* Cuts an integer to the size and sign of type ct. */
static int64_t ce_wrap(const wasmicc_c_type *ct, int64_t v)
{
    uint64_t u = (uint64_t)v, mask;
    unsigned bits;
    if (ct->kind == WASMICC_CTYPE_BOOL) return v != 0;
    if (ct->size == 0u || ct->size >= 8u) return v;
    bits = ct->size * 8u;
    mask = ((uint64_t)1 << bits) - 1u;
    u &= mask;
    if (ct->kind != WASMICC_CTYPE_PTR && wasmicc_c_type_is_signed(ct) && (u >> (bits - 1u)) != 0u) u |= ~mask;
    return (int64_t)u;
}

static int ce_load(const ce_ctx *ctx, uint32_t addr, const wasmicc_c_type *ct, ce_val *out)
{
    uint32_t off, k;
    uint64_t raw = 0u;
    const ce_block *b = ce_range(ctx, addr, ct->size, &off);
    if (b == NULL || ct->size == 0u || ct->size > 8u) return 0;
    for (k = 0u; k < ct->size; ++k) {
        if (b->state[off + k] == CE_UNKNOWN) return 0;
        raw |= (uint64_t)b->bytes[off + k] << (8u * k);
    }
    out->type = ct;
    out->i = 0;
    out->f = 0.0;
    if (ct->kind == WASMICC_CTYPE_FLOAT) {
        uint32_t bits = (uint32_t)raw;
        float f;
        memcpy(&f, &bits, sizeof(f));
        out->f = f;
    } else if (ct->kind == WASMICC_CTYPE_DOUBLE) {
        memcpy(&out->f, &raw, sizeof(out->f));
    } else {
        out->i = ce_wrap(ct, (int64_t)raw);
    }
    return 1;
}

static int ce_store(ce_ctx *ctx, uint32_t addr, const ce_val *v)
{
    uint32_t off, k;
    uint64_t raw = (uint64_t)v->i;
    ce_block *b = ce_range(ctx, addr, v->type->size, &off);
    if (b == NULL || b->is_const || v->type->size > 8u) return 0;
    if (v->type->kind == WASMICC_CTYPE_FLOAT) {
        float f = (float)v->f;
        uint32_t bits;
        memcpy(&bits, &f, sizeof(bits));
        raw = bits;
    } else if (v->type->kind == WASMICC_CTYPE_DOUBLE) {
        memcpy(&raw, &v->f, sizeof(raw));
    }
    for (k = 0u; k < v->type->size; ++k) {
        b->bytes[off + k] = (uint8_t)(raw >> (8u * k));
        b->state[off + k] = CE_KNOWN;
    }
    if (v->type->kind == WASMICC_CTYPE_PTR && raw != 0u) b->state[off] = CE_POINTER;
    return 1;
}

static int ce_zero(ce_ctx *ctx, uint32_t addr, uint32_t size)
{
    uint32_t off;
    ce_block *b = ce_range(ctx, addr, size, &off);
    if (b == NULL || b->is_const) return 0;
    if (size > 0u) {
        memset(b->bytes + off, 0, size);
        memset(b->state + off, CE_KNOWN, size);
    }
    return 1;
}

static int ce_copy(ce_ctx *ctx, uint32_t dst, uint32_t src, uint32_t size)
{
    uint32_t doff, soff;
    ce_block *d = ce_range(ctx, dst, size, &doff);
    const ce_block *s = ce_range(ctx, src, size, &soff);
    if (d == NULL || s == NULL) return 0;
    if (dst == src || size == 0u) return 1;
    if (d->is_const) return 0;
    memmove(d->bytes + doff, s->bytes + soff, size);
    memmove(d->state + doff, s->state + soff, size);
    return 1;
}

/* Reads a member that takes only some bits of its storage. */
static int ce_load_bits(const ce_ctx *ctx, uint32_t addr, const wasmicc_c_field *fld, ce_val *out)
{
    unsigned width = fld->bit_width;
    uint64_t raw, mask = width >= 64u ? ~(uint64_t)0 : ((uint64_t)1 << width) - 1u;
    if (!ce_load(ctx, addr, fld->type, out)) return 0;
    raw = ((uint64_t)out->i >> fld->bit_offset) & mask;
    if (width > 0u && fld->type->kind != WASMICC_CTYPE_BOOL && wasmicc_c_type_is_signed(fld->type) &&
        ((raw >> (width - 1u)) & 1u) != 0u) {
        raw |= ~mask;
    }
    out->i = (int64_t)raw;
    return 1;
}

static int ce_store_bits(ce_ctx *ctx, uint32_t addr, const wasmicc_c_field *fld, int64_t v)
{
    unsigned width = fld->bit_width, k;
    uint32_t off;
    ce_block *b = ce_range(ctx, addr, fld->type->size, &off);
    if (b == NULL || b->is_const) return 0;
    for (k = 0u; k < fld->type->size; ++k) {
        if (b->state[off + k] == CE_UNKNOWN) b->bytes[off + k] = 0u;
        b->state[off + k] = CE_KNOWN;
    }
    for (k = 0u; k < width; ++k) {
        unsigned bit = fld->bit_offset + k;
        uint8_t m = (uint8_t)(1u << (bit % 8u));
        uint8_t *byte = &b->bytes[off + bit / 8u];
        if ((((uint64_t)v >> k) & 1u) != 0u) *byte |= m;
        else *byte &= (uint8_t)~m;
    }
    return 1;
}

/* ---------- Names ---------- */

static int ce_bind(ce_ctx *ctx, const wasmicc_cx_sym *sym, uint32_t addr)
{
    ce_slot *list = (ce_slot *)ce_grow(ctx, ctx->slots, ctx->slot_count, &ctx->slot_cap, sizeof(ce_slot));
    if (list == NULL) return 0;
    ctx->slots = list;
    list[ctx->slot_count].sym = sym;
    list[ctx->slot_count++].addr = addr;
    return 1;
}

/* Gives the block of a string literal, function or global, which is made on first use. */
static uint32_t ce_static_block(ce_ctx *ctx, const wasmicc_cx_sym *sym, const wasmicc_cx_expr *lit)
{
    const wasmicc_c_type *ct = ce_type(sym != NULL ? sym->type : lit->type);
    const wasmicc_cx_const_data *data = sym != NULL ? sym->const_data : NULL;
    ce_block *b;
    uint32_t base;
    size_t i;
    for (i = 0u; i < ctx->block_count; ++i) {
        if (sym != NULL ? ctx->blocks[i].sym == sym : ctx->blocks[i].lit == lit) return ctx->blocks[i].base;
    }
    b = ce_new_block(ctx, ct->kind == WASMICC_CTYPE_FUNC ? 0u : ct->size);
    if (b == NULL) return 0u;
    if (data == NULL && sym != NULL && ctx->is_start) data = sym->start_data;
    b->sym = sym;
    b->lit = lit;
    base = b->base;
    if (lit != NULL) {
        size_t len = lit->as.str_lit.len < b->size ? lit->as.str_lit.len : b->size;
        memcpy(b->bytes, lit->as.str_lit.bytes, len);
        memset(b->state, CE_KNOWN, b->size);
    } else if (data != NULL && data->size == b->size) {
        memcpy(b->bytes, data->bytes, b->size);
        memcpy(b->state, data->state, b->size);
        for (i = 0u; i < data->ref_count; ++i) {
            const wasmicc_cx_const_ref *r = &data->refs[i];
            uint32_t to = ce_static_block(ctx, r->sym, r->lit) + r->addend, k;
            b = ce_find_block(ctx, base);
            for (k = 0u; k < 4u; ++k) b->bytes[r->offset + k] = (uint8_t)(to >> (8u * k));
        }
    } else if (sym->has_const_int && ct->size <= 8u && !ce_is_object(ct)) {
        ce_val v;
        v.type = ct;
        v.i = sym->const_int_val;
        v.f = 0.0;
        (void)ce_store(ctx, base, &v);
    }
    ce_find_block(ctx, base)->is_const = 1;
    return base;
}

/* Says whether a result may point to sym. */
static int ce_outlives(const wasmicc_cx_sym *sym)
{
    return sym->kind == WASMICC_CXSYM_FUNC || sym->kind == WASMICC_CXSYM_GLOBAL || sym->is_static ||
           sym->const_data != NULL || sym->has_const_int;
}

static int ce_sym_addr(ce_ctx *ctx, const wasmicc_cx_sym *sym, uint32_t *out)
{
    size_t i;
    if (sym == NULL) return 0;
    for (i = ctx->slot_count; i > ctx->frame; --i) {
        if (ctx->slots[i - 1u].sym == sym) {
            *out = ctx->slots[i - 1u].addr;
            return 1;
        }
    }
    if (sym->nrvo > 0 && ctx->ret_addr != 0u) {
        *out = ctx->ret_addr;
        return 1;
    }
    /* a member function that reads nothing of a local object can still be called on it */
    if (!ce_outlives(sym) && (sym->type == NULL || !cx_type_is_record(sym->type))) return 0;
    *out = ce_static_block(ctx, sym, NULL);
    return *out != 0u;
}

/* ---------- Arithmetic ---------- */

static int ce_is_float(const wasmicc_c_type *ct)
{
    return ct->kind == WASMICC_CTYPE_FLOAT || ct->kind == WASMICC_CTYPE_DOUBLE;
}

static int ce_is_address(const wasmicc_c_type *ct)
{
    return ct->kind == WASMICC_CTYPE_PTR || ct->kind == WASMICC_CTYPE_FUNC || ce_is_object(ct);
}

/* Converts a scalar to type ct; fails when the language gives no constant result. */
static int ce_convert(ce_val *v, const wasmicc_c_type *ct)
{
    int from_float = ce_is_float(v->type);
    if (ct->kind == WASMICC_CTYPE_VOID) {
        v->type = ct;
        return 1;
    }
    if (ce_is_object(ct)) return 0;
    if (ct->kind == WASMICC_CTYPE_BOOL) {
        v->i = from_float ? v->f != 0.0 : v->i != 0;
    } else if (ce_is_float(ct)) {
        if (ce_is_address(v->type)) return 0;
        if (!from_float) v->f = wasmicc_c_type_is_signed(v->type) ? (double)v->i : (double)(uint64_t)v->i;
        if (ct->kind == WASMICC_CTYPE_FLOAT) v->f = (float)v->f;
        v->i = 0;
    } else if (ce_is_address(ct)) {
        if (from_float || (!ce_is_address(v->type) && v->i != 0)) return 0;
    } else if (from_float) {
        if (!(v->f > -9223372036854775808.0 && v->f < 18446744073709551616.0)) return 0;
        v->i = v->f < 9223372036854775808.0 ? (int64_t)v->f : (int64_t)(uint64_t)v->f;
        if (ce_wrap(ct, v->i) != v->i) return 0;
    } else {
        if (ce_is_address(v->type) && v->i != 0) return 0;
        v->i = ce_wrap(ct, v->i);
    }
    v->type = ct;
    return 1;
}

static int ce_compare(wasmicc_c_binop op, int less, int equal, int greater)
{
    switch (op) {
    case WASMICC_CBIN_LT: return less;
    case WASMICC_CBIN_LE: return less || equal;
    case WASMICC_CBIN_GT: return greater;
    case WASMICC_CBIN_GE: return greater || equal;
    case WASMICC_CBIN_EQ: return equal;
    default:              return !equal;
    }
}

static void ce_set_bool(ce_val *out, int v)
{
    out->type = wasmicc_c_type_prim(WASMICC_CTYPE_BOOL);
    out->i = v != 0;
    out->f = 0.0;
}

static uint32_t ce_step_size(const wasmicc_c_type *ct)
{
    const wasmicc_c_type *to = ct->kind == WASMICC_CTYPE_ARRAY ? ct->elem : ct->pointee;
    return to != NULL && to->size > 0u ? to->size : 1u;
}

/* Moves a pointer by n elements, inside its object or to its end. */
static int ce_move_ptr(const ce_ctx *ctx, const ce_val *ptr, int64_t n, ce_val *out)
{
    const ce_block *b = ce_find_block(ctx, (uint32_t)ptr->i);
    int64_t to;
    if (n == 0) {
        *out = *ptr;
        return 1;
    }
    if (b == NULL || n > (int64_t)CE_MAX_MEMORY || n < -(int64_t)CE_MAX_MEMORY) return 0;
    to = ptr->i + n * (int64_t)ce_step_size(ptr->type);
    if (to < (int64_t)b->base || to > (int64_t)b->base + (int64_t)b->size) return 0;
    *out = *ptr;
    out->i = to;
    return 1;
}

static int ce_ptr_op(const ce_ctx *ctx, wasmicc_c_binop op, const ce_val *l, const ce_val *r, ce_val *out)
{
    int lp = ce_is_address(l->type), rp = ce_is_address(r->type);
    if (op == WASMICC_CBIN_EQ || op == WASMICC_CBIN_NE) {
        if ((!lp && l->i != 0) || (!rp && r->i != 0)) return 0;
        ce_set_bool(out, ce_compare(op, 0, l->i == r->i, 0));
        return 1;
    }
    if (lp && rp) {
        if (l->i != r->i && ce_find_block(ctx, (uint32_t)l->i) != ce_find_block(ctx, (uint32_t)r->i)) return 0;
        if (op == WASMICC_CBIN_SUB) {
            out->type = wasmicc_c_type_prim(WASMICC_CTYPE_LONG);
            out->i = (l->i - r->i) / (int64_t)ce_step_size(l->type);
            out->f = 0.0;
            return 1;
        }
        if (op < WASMICC_CBIN_LT || op > WASMICC_CBIN_GE) return 0;
        ce_set_bool(out, ce_compare(op, l->i < r->i, l->i == r->i, l->i > r->i));
        return 1;
    }
    if (op == WASMICC_CBIN_ADD) return lp ? ce_move_ptr(ctx, l, r->i, out) : ce_move_ptr(ctx, r, l->i, out);
    return op == WASMICC_CBIN_SUB && lp && ce_move_ptr(ctx, l, -r->i, out);
}

static int ce_float_op(wasmicc_c_binop op, double a, double b, const wasmicc_c_type *ct, ce_val *out)
{
    if (op >= WASMICC_CBIN_LT && op <= WASMICC_CBIN_NE) {
        ce_set_bool(out, ce_compare(op, a < b, a == b, a > b));
        return 1;
    }
    out->type = ct;
    out->i = 0;
    switch (op) {
    case WASMICC_CBIN_ADD: out->f = a + b; break;
    case WASMICC_CBIN_SUB: out->f = a - b; break;
    case WASMICC_CBIN_MUL: out->f = a * b; break;
    case WASMICC_CBIN_DIV:
        if (b == 0.0) return 0;
        out->f = a / b;
        break;
    default: return 0;
    }
    if (ct->kind == WASMICC_CTYPE_FLOAT) out->f = (float)out->f;
    return 1;
}

/* Says whether a op b leaves the range of a 64-bit signed integer. */
static int ce_overflows64(wasmicc_c_binop op, int64_t a, int64_t b)
{
    if (op == WASMICC_CBIN_ADD) return b > 0 ? a > INT64_MAX - b : a < INT64_MIN - b;
    if (op == WASMICC_CBIN_SUB) return b < 0 ? a > INT64_MAX + b : a < INT64_MIN + b;
    if (op != WASMICC_CBIN_MUL || a == 0 || b == 0) return 0;
    if (a > 0) return b > 0 ? a > INT64_MAX / b : b < INT64_MIN / a;
    return b > 0 ? a < INT64_MIN / b : a < INT64_MAX / b;
}

static int ce_int_op(wasmicc_c_binop op, int64_t a, int64_t b, const wasmicc_c_type *ct, ce_val *out)
{
    int is_signed = wasmicc_c_type_is_signed(ct);
    uint64_t ua = (uint64_t)a, ub = (uint64_t)b;
    int64_t v;
    if (op >= WASMICC_CBIN_LT && op <= WASMICC_CBIN_NE) {
        ce_set_bool(out, ce_compare(op, is_signed ? a < b : ua < ub, a == b, is_signed ? a > b : ua > ub));
        return 1;
    }
    if (is_signed && ce_overflows64(op, a, b)) return 0;
    switch (op) {
    case WASMICC_CBIN_ADD: v = (int64_t)(ua + ub); break;
    case WASMICC_CBIN_SUB: v = (int64_t)(ua - ub); break;
    case WASMICC_CBIN_MUL: v = (int64_t)(ua * ub); break;
    case WASMICC_CBIN_DIV:
    case WASMICC_CBIN_MOD:
        if (b == 0 || (is_signed && b == -1 && a == INT64_MIN)) return 0;
        if (op == WASMICC_CBIN_DIV) v = is_signed ? a / b : (int64_t)(ua / ub);
        else v = is_signed ? a % b : (int64_t)(ua % ub);
        break;
    case WASMICC_CBIN_BITAND: v = a & b; break;
    case WASMICC_CBIN_BITXOR: v = a ^ b; break;
    case WASMICC_CBIN_BITOR:  v = a | b; break;
    default: return 0;
    }
    out->type = ct;
    out->f = 0.0;
    out->i = ce_wrap(ct, v);
    return !is_signed || out->i == v;
}

static int ce_shift_op(wasmicc_c_binop op, const ce_val *l, const ce_val *r, ce_val *out)
{
    const wasmicc_c_type *ct = wasmicc_c_type_promote(l->type);
    int64_t a = ce_wrap(ct, l->i);
    if (r->i < 0 || r->i >= (int64_t)(ct->size * 8u)) return 0;
    out->type = ct;
    out->f = 0.0;
    if (op == WASMICC_CBIN_SHL) out->i = ce_wrap(ct, (int64_t)((uint64_t)a << r->i));
    else out->i = wasmicc_c_type_is_signed(ct) ? a >> r->i : (int64_t)((uint64_t)a >> r->i);
    return 1;
}

static int ce_binop(const ce_ctx *ctx, wasmicc_c_binop op, ce_val l, ce_val r, ce_val *out)
{
    const wasmicc_c_type *ct;
    if (l.type->kind == WASMICC_CTYPE_VOID || r.type->kind == WASMICC_CTYPE_VOID) return 0;
    if (ce_is_address(l.type) || ce_is_address(r.type)) return ce_ptr_op(ctx, op, &l, &r, out);
    if (op == WASMICC_CBIN_SHL || op == WASMICC_CBIN_SHR) {
        return !ce_is_float(l.type) && !ce_is_float(r.type) && ce_shift_op(op, &l, &r, out);
    }
    ct = wasmicc_c_type_usual_arith(l.type, r.type);
    if (!ce_convert(&l, ct) || !ce_convert(&r, ct)) return 0;
    return ce_is_float(ct) ? ce_float_op(op, l.f, r.f, ct, out) : ce_int_op(op, l.i, r.i, ct, out);
}

/* ---------- Expressions ---------- */

static const wasmicc_c_field *ce_field_of(const wasmicc_cx_expr *e)
{
    const wasmicc_cx_type *bt = e->as.member.base->type;
    if (e->as.member.field != NULL) return e->as.member.field;
    if (e->as.member.is_arrow && bt != NULL && bt->pointee != NULL) bt = bt->pointee;
    return wasmicc_c_type_find_field(ce_type(bt), e->as.member.field_name);
}

/* Finds the member that takes only some bits, when e names one. */
static const wasmicc_c_field *ce_bitfield_of(const wasmicc_cx_expr *e)
{
    const wasmicc_c_field *fld = e->kind == WASMICC_CXEXPR_MEMBER ? ce_field_of(e) : NULL;
    return fld != NULL && fld->is_bitfield ? fld : NULL;
}

static int ce_read(ce_ctx *ctx, const wasmicc_cx_expr *e, uint32_t addr, ce_val *out)
{
    const wasmicc_c_type *ct = ce_type(e->type);
    const wasmicc_c_field *bits = ce_bitfield_of(e);
    if (bits != NULL) return ce_load_bits(ctx, addr, bits, out) && ce_convert(out, ct);
    if (ce_is_object(ct) || ct->kind == WASMICC_CTYPE_FUNC) {
        out->type = ct;
        out->i = addr;
        out->f = 0.0;
        return 1;
    }
    return ce_load(ctx, addr, ct, out);
}

static int ce_write(ce_ctx *ctx, const wasmicc_cx_expr *e, uint32_t addr, ce_val v)
{
    const wasmicc_c_field *bits = ce_bitfield_of(e);
    if (!ce_convert(&v, ce_type(e->type))) return 0;
    return bits != NULL ? ce_store_bits(ctx, addr, bits, v.i) : ce_store(ctx, addr, &v);
}

/* Gives the operator inside a compound assignment, as + for +=. */
wasmicc_c_binop cx_binop_of_assign(wasmicc_c_binop op)
{
    int k = (int)op - (int)WASMICC_CBIN_ADD_ASSIGN;
    return (wasmicc_c_binop)(k <= 6 ? (int)WASMICC_CBIN_ADD + k : (int)WASMICC_CBIN_BITAND + k - 7);
}

int cx_is_assign(wasmicc_c_binop op)
{
    return op >= WASMICC_CBIN_ASSIGN && op <= WASMICC_CBIN_OR_ASSIGN;
}

static int ce_assign(ce_ctx *ctx, const wasmicc_cx_expr *e, uint32_t *out)
{
    const wasmicc_cx_expr *lhs = e->as.binary.lhs, *rhs = e->as.binary.rhs;
    ce_val l, r;
    if (ce_is_object(ce_type(lhs->type))) return ce_addr(ctx, lhs, out) && ce_into(ctx, rhs, *out, ce_type(lhs->type));
    if (!ce_eval(ctx, rhs, &r) || !ce_addr(ctx, lhs, out)) return 0;
    if (e->as.binary.op == WASMICC_CBIN_ASSIGN) return ce_write(ctx, lhs, *out, r);
    return ce_read(ctx, lhs, *out, &l) &&
           ce_binop(ctx, cx_binop_of_assign(e->as.binary.op), l, r, &l) && ce_write(ctx, lhs, *out, l);
}

/* Runs ++ or --; gives the address of the object and its old value. */
static int ce_step(ce_ctx *ctx, const wasmicc_cx_expr *e, uint32_t *out, ce_val *old)
{
    int up = e->as.unary.op == WASMICC_CUNOP_PRE_INC || e->as.unary.op == WASMICC_CUNOP_POST_INC;
    ce_val one, v;
    one.type = wasmicc_c_type_prim(WASMICC_CTYPE_INT);
    one.i = 1;
    one.f = 0.0;
    return ce_addr(ctx, e->as.unary.operand, out) && ce_read(ctx, e->as.unary.operand, *out, old) &&
           ce_binop(ctx, up ? WASMICC_CBIN_ADD : WASMICC_CBIN_SUB, *old, one, &v) &&
           ce_write(ctx, e->as.unary.operand, *out, v);
}

/* Runs a call; a class result is in the memory at out->i. */
static int ce_call(ce_ctx *ctx, const wasmicc_cx_expr *e, ce_val *out)
{
    const wasmicc_cx_expr *callee = e->as.call.callee;
    const wasmicc_cx_sym *fn = NULL;
    const wasmicc_cx_decl *d;
    const wasmicc_c_type *ret_type;
    size_t cnt = e->as.call.arg_count, k, first_local, saved_slots = ctx->slot_count, saved_frame = ctx->frame;
    uint32_t *args, saved_ret_addr = ctx->ret_addr, ret_addr = 0u;
    ce_val saved_ret = ctx->ret;
    const wasmicc_cx_stmt *saved_seek = ctx->seek;
    int ok;
    if (callee != NULL && callee->kind == WASMICC_CXEXPR_IDENT && callee->as.ident.sym != NULL &&
        callee->as.ident.sym->kind == WASMICC_CXSYM_FUNC) {
        fn = callee->as.ident.sym;
    } else {
        const ce_block *b;
        ce_val f;
        if (callee == NULL || !ce_eval(ctx, callee, &f) || !ce_is_address(f.type)) return 0;
        b = ce_find_block(ctx, (uint32_t)f.i);
        fn = b != NULL && b->sym != NULL && b->sym->kind == WASMICC_CXSYM_FUNC ? b->sym : NULL;
    }
    d = fn != NULL ? fn->constexpr_decl : NULL;
    if (d == NULL || d->body == NULL || d->param_count != cnt) return 0;
    ce_go_to(ctx, e->span);
    if (ctx->depth >= CE_MAX_DEPTH) return ce_stop(ctx, "the evaluation stopped here, 512 calls deep");
    args = (uint32_t *)ce_take(ctx, cnt * sizeof(uint32_t));
    if (args == NULL) return 0;
    for (k = 0u; k < cnt; ++k) {
        size_t at = e->right_first ? cnt - 1u - k : k;
        const wasmicc_c_type *pt = ce_type(d->params[at]->type);
        const ce_block *b = ce_new_block(ctx, pt->size);
        if (b == NULL) return 0;
        args[at] = b->base;
        if (!ce_into(ctx, e->as.call.args[at], args[at], pt)) return 0;
    }
    ret_type = ce_type(fn->type->ret);
    if (ce_is_object(ret_type)) {
        const ce_block *b = ce_new_block(ctx, ret_type->size);
        if (b == NULL) return 0;
        ret_addr = b->base;
    }
    ctx->frame = ctx->slot_count;
    first_local = ctx->block_count;
    for (k = 0u; k < cnt; ++k) {
        if (!ce_bind(ctx, d->params[k], args[k])) return 0;
    }
    ctx->ret_addr = ret_addr;
    ctx->seek = NULL;
    memset(&ctx->ret, 0, sizeof(ctx->ret));
    ctx->ret.type = ret_type;
    ctx->depth++;
    ok = ce_stmt(ctx, d->body) && (ctx->flow == CE_RETURN || ret_type->kind == WASMICC_CTYPE_VOID);
    ctx->depth--;
    for (k = 0u; k < cnt; ++k) ce_find_block(ctx, args[k])->is_dead = 1;
    ce_drop(ctx, first_local);
    ce_give(ctx, args, cnt * sizeof(uint32_t));
    *out = ctx->ret;
    if (ret_addr != 0u) out->i = ret_addr;
    ctx->flow = CE_NEXT;
    ctx->ret = saved_ret;
    ctx->ret_addr = saved_ret_addr;
    ctx->seek = saved_seek;
    ctx->slot_count = saved_slots;
    ctx->frame = saved_frame;
    return ok;
}

static int ce_run_list(ce_ctx *ctx, wasmicc_cx_stmt *const *stmts, size_t cnt)
{
    size_t k;
    for (k = 0u; k < cnt && ctx->flow == CE_NEXT; ++k) {
        if (!ce_stmt(ctx, stmts[k])) return 0;
    }
    return 1;
}

/* Makes an unnamed object for a value and gives its address. */
static int ce_temporary(ce_ctx *ctx, const wasmicc_cx_expr *e, const wasmicc_c_type *ct, uint32_t *out)
{
    const ce_block *b = ce_new_block(ctx, ct->size);
    if (b == NULL) return 0;
    *out = b->base;
    return ce_into(ctx, e, *out, ct);
}

/* Gives the address of the object that e stands for. */
static int ce_addr(ce_ctx *ctx, const wasmicc_cx_expr *e, uint32_t *out)
{
    ce_val v;
    if (e == NULL) return 0;
    switch (e->kind) {
    case WASMICC_CXEXPR_IDENT:
        if (e->as.ident.sym != NULL && e->as.ident.sym->kind == WASMICC_CXSYM_ENUM_CONST) break;
        return ce_sym_addr(ctx, e->as.ident.sym, out);
    case WASMICC_CXEXPR_STR_LIT:
        *out = ce_static_block(ctx, NULL, e);
        return *out != 0u;
    case WASMICC_CXEXPR_UNARY:
        if (e->as.unary.op == WASMICC_CUNOP_DEREF) {
            if (!ce_eval(ctx, e->as.unary.operand, &v) || !ce_is_address(v.type) || v.i == 0) return 0;
            *out = (uint32_t)v.i;
            return 1;
        }
        if (e->as.unary.op == WASMICC_CUNOP_PRE_INC || e->as.unary.op == WASMICC_CUNOP_PRE_DEC) {
            return ce_step(ctx, e, out, &v);
        }
        break;
    case WASMICC_CXEXPR_INDEX: {
        ce_val at;
        const wasmicc_cx_expr *base = e->as.index_op.base, *index = e->as.index_op.index;
        if (!ce_eval(ctx, base, &v) || !ce_eval(ctx, index, &at)) return 0;
        if (!ce_binop(ctx, WASMICC_CBIN_ADD, v, at, &v) || !ce_is_address(v.type) || v.i == 0) return 0;
        *out = (uint32_t)v.i;
        return 1;
    }
    case WASMICC_CXEXPR_MEMBER: {
        const wasmicc_c_field *fld = ce_field_of(e);
        if (fld == NULL) return 0;
        if (e->as.member.is_arrow) {
            if (!ce_eval(ctx, e->as.member.base, &v) || !ce_is_address(v.type) || v.i == 0) return 0;
            *out = (uint32_t)v.i;
        } else if (!ce_addr(ctx, e->as.member.base, out)) {
            return 0;
        }
        *out += fld->offset;
        return 1;
    }
    case WASMICC_CXEXPR_BINARY:
        if (cx_is_assign(e->as.binary.op)) return ce_assign(ctx, e, out);
        if (e->as.binary.op == WASMICC_CBIN_COMMA) {
            return ce_eval(ctx, e->as.binary.lhs, &v) && ce_addr(ctx, e->as.binary.rhs, out);
        }
        break;
    case WASMICC_CXEXPR_TERNARY:
        if (!ce_eval(ctx, e->as.ternary.cond, &v) ||
            !ce_convert(&v, wasmicc_c_type_prim(WASMICC_CTYPE_BOOL))) {
            return 0;
        }
        return ce_addr(ctx, v.i ? e->as.ternary.then_expr : e->as.ternary.else_expr, out);
    case WASMICC_CXEXPR_CAST:
        if (ce_is_object(ce_type(e->type))) return ce_addr(ctx, e->as.cast.expr, out);
        break;
    case WASMICC_CXEXPR_CALL:
        if (!ce_is_object(ce_type(e->type))) break;
        if (!ce_call(ctx, e, &v)) return 0;
        *out = (uint32_t)v.i;
        return 1;
    case WASMICC_CXEXPR_STMT_EXPR: {
        size_t saved = ctx->slot_count;
        int ok = ce_run_list(ctx, e->as.stmt_expr.stmts, e->as.stmt_expr.count) &&
                 ce_addr(ctx, e->as.stmt_expr.value, out);
        ctx->slot_count = saved;
        return ok;
    }
    default:
        break;
    }
    if (ce_is_object(ce_type(e->type)) && e->kind != WASMICC_CXEXPR_INIT_LIST) return 0; /* left by an error */
    return ce_temporary(ctx, e, ce_type(e->type), out);
}

/* Puts the value of e in the object of type ct at addr. */
static int ce_into(ce_ctx *ctx, const wasmicc_cx_expr *e, uint32_t addr, const wasmicc_c_type *ct)
{
    ce_val v;
    if (e == NULL) return 0;
    if (e->kind == WASMICC_CXEXPR_INIT_LIST) {
        size_t k;
        if (!ce_zero(ctx, addr, ct->size)) return 0;
        for (k = 0u; k < e->as.init_list.item_count; ++k) {
            const wasmicc_cx_init_item *it = &e->as.init_list.items[k];
            const wasmicc_c_type *it_type = it->field != NULL ? it->field->type : ce_type(it->target_type);
            if (it->field != NULL && it->field->is_bitfield) {
                if (!ce_eval(ctx, it->value, &v) || !ce_convert(&v, it_type) ||
                    !ce_store_bits(ctx, addr + it->offset, it->field, v.i)) {
                    return 0;
                }
            } else if (!ce_into(ctx, it->value, addr + it->offset, it_type)) {
                return 0;
            }
        }
        return 1;
    }
    if (ct->kind == WASMICC_CTYPE_ARRAY && e->kind == WASMICC_CXEXPR_STR_LIT) {
        uint32_t from, size = ce_type(e->type)->size;
        return ce_addr(ctx, e, &from) && ce_zero(ctx, addr, ct->size) &&
               ce_copy(ctx, addr, from, size < ct->size ? size : ct->size);
    }
    if (ce_is_object(ct)) {
        uint32_t from;
        return ce_is_object(ce_type(e->type)) && ce_addr(ctx, e, &from) && ce_copy(ctx, addr, from, ct->size);
    }
    return ce_eval(ctx, e, &v) && ce_convert(&v, ct) && v.type->kind != WASMICC_CTYPE_VOID && ce_store(ctx, addr, &v);
}

static int ce_logic(ce_ctx *ctx, const wasmicc_cx_expr *e, ce_val *out)
{
    const wasmicc_c_type *bt = wasmicc_c_type_prim(WASMICC_CTYPE_BOOL);
    int stop = e->as.binary.op == WASMICC_CBIN_LOGOR;
    if (!ce_eval(ctx, e->as.binary.lhs, out) || !ce_convert(out, bt)) return 0;
    if ((out->i != 0) == stop) return 1;
    return ce_eval(ctx, e->as.binary.rhs, out) && ce_convert(out, bt);
}

static int ce_unary(ce_ctx *ctx, const wasmicc_cx_expr *e, ce_val *out)
{
    const wasmicc_c_type *ct;
    uint32_t addr;
    switch (e->as.unary.op) {
    case WASMICC_CUNOP_ADDR:
        if (!ce_addr(ctx, e->as.unary.operand, &addr)) return 0;
        out->type = ce_type(e->type);
        out->i = addr;
        return 1;
    case WASMICC_CUNOP_DEREF:
    case WASMICC_CUNOP_PRE_INC:
    case WASMICC_CUNOP_PRE_DEC:
        return ce_addr(ctx, e, &addr) && ce_read(ctx, e, addr, out);
    case WASMICC_CUNOP_POST_INC:
    case WASMICC_CUNOP_POST_DEC:
        return ce_step(ctx, e, &addr, out);
    case WASMICC_CUNOP_NOT:
        if (!ce_eval(ctx, e->as.unary.operand, out) ||
            !ce_convert(out, wasmicc_c_type_prim(WASMICC_CTYPE_BOOL))) {
            return 0;
        }
        out->i = !out->i;
        return 1;
    default:
        break;
    }
    if (!ce_eval(ctx, e->as.unary.operand, out)) return 0;
    if (ce_is_address(out->type)) return e->as.unary.op == WASMICC_CUNOP_POS;
    ct = ce_is_float(out->type) ? out->type : wasmicc_c_type_promote(out->type);
    if (!ce_convert(out, ct)) return 0;
    if (e->as.unary.op == WASMICC_CUNOP_POS) return 1;
    if (e->as.unary.op == WASMICC_CUNOP_BITNOT) {
        out->i = ce_wrap(ct, ~out->i);
        return !ce_is_float(ct);
    }
    if (e->as.unary.op != WASMICC_CUNOP_NEG) return 0;
    if (ce_is_float(ct)) {
        out->f = -out->f;
        return 1;
    }
    return ce_int_op(WASMICC_CBIN_SUB, 0, out->i, ct, out);
}

/* Evaluates a scalar; an array, class or function gives its address. */
static int ce_eval(ce_ctx *ctx, const wasmicc_cx_expr *e, ce_val *out)
{
    const wasmicc_cx_sym *sym;
    uint32_t addr;
    if (e == NULL) return 0;
    memset(out, 0, sizeof(*out));
    out->type = ce_type(e->type);
    switch (e->kind) {
    case WASMICC_CXEXPR_INT_LIT:
        if (e->as.int_lit.is_open) return 0;
        out->i = ce_wrap(out->type, e->as.int_lit.val);
        if (ce_is_float(out->type)) out->f = (double)e->as.int_lit.val;
        return 1;
    case WASMICC_CXEXPR_FLOAT_LIT:
        out->f = out->type->kind == WASMICC_CTYPE_FLOAT ? (float)e->as.float_lit.val : e->as.float_lit.val;
        return 1;
    case WASMICC_CXEXPR_IDENT:
        sym = e->as.ident.sym;
        if (sym != NULL && sym->kind == WASMICC_CXSYM_ENUM_CONST) {
            out->i = sym->enum_val;
            return 1;
        }
        return ce_addr(ctx, e, &addr) && ce_read(ctx, e, addr, out);
    case WASMICC_CXEXPR_SIZEOF_TYPE:
        out->i = e->as.sizeof_op.target_type != NULL && e->as.sizeof_op.target_type->c_type != NULL
            ? (int64_t)e->as.sizeof_op.target_type->c_type->size : 0;
        return 1;
    case WASMICC_CXEXPR_SIZEOF_EXPR:
        out->i = e->as.sizeof_op.expr != NULL && e->as.sizeof_op.expr->type != NULL &&
                 e->as.sizeof_op.expr->type->c_type != NULL
            ? (int64_t)e->as.sizeof_op.expr->type->c_type->size : 0;
        return 1;
    case WASMICC_CXEXPR_UNARY:
        return ce_unary(ctx, e, out);
    case WASMICC_CXEXPR_BINARY: {
        ce_val l, r;
        wasmicc_c_binop op = e->as.binary.op;
        if (op == WASMICC_CBIN_LOGAND || op == WASMICC_CBIN_LOGOR) return ce_logic(ctx, e, out);
        if (op == WASMICC_CBIN_COMMA) return ce_eval(ctx, e->as.binary.lhs, &l) && ce_eval(ctx, e->as.binary.rhs, out);
        if (cx_is_assign(op)) {
            return ce_assign(ctx, e, &addr) && ce_read(ctx, e->as.binary.lhs, addr, out);
        }
        return ce_eval(ctx, e->as.binary.lhs, &l) && ce_eval(ctx, e->as.binary.rhs, &r) && ce_binop(ctx, op, l, r, out);
    }
    case WASMICC_CXEXPR_TERNARY: {
        ce_val c;
        if (!ce_eval(ctx, e->as.ternary.cond, &c) || !ce_convert(&c, wasmicc_c_type_prim(WASMICC_CTYPE_BOOL))) return 0;
        if (!ce_eval(ctx, c.i ? e->as.ternary.then_expr : e->as.ternary.else_expr, out)) return 0;
        return ce_is_address(out->type) || out->type->kind == WASMICC_CTYPE_VOID || ce_convert(out, ce_type(e->type));
    }
    case WASMICC_CXEXPR_CAST:
        if (ce_is_object(out->type)) break;
        return ce_eval(ctx, e->as.cast.expr, out) && ce_convert(out, ce_type(e->type));
    case WASMICC_CXEXPR_CALL:
        return ce_call(ctx, e, out);
    case WASMICC_CXEXPR_STMT_EXPR: {
        size_t saved = ctx->slot_count;
        int ok = ce_run_list(ctx, e->as.stmt_expr.stmts, e->as.stmt_expr.count) &&
                 (e->as.stmt_expr.value == NULL || ce_eval(ctx, e->as.stmt_expr.value, out));
        ctx->slot_count = saved;
        return ok;
    }
    case WASMICC_CXEXPR_MAT_TEMP:
        if (!ce_temporary(ctx, e->as.mat_temp.expr, ce_type(e->as.mat_temp.val_type), &addr)) return 0;
        out->i = addr;
        return 1;
    case WASMICC_CXEXPR_STR_LIT:
    case WASMICC_CXEXPR_INDEX:
    case WASMICC_CXEXPR_MEMBER:
        return ce_addr(ctx, e, &addr) && ce_read(ctx, e, addr, out);
    case WASMICC_CXEXPR_INIT_LIST:
        break;
    default:
        return 0;
    }
    return ce_addr(ctx, e, &addr) && ce_read(ctx, e, addr, out);
}

/* ---------- Statements ---------- */

static int ce_cond(ce_ctx *ctx, const wasmicc_cx_expr *e, int *out)
{
    ce_val v;
    if (!ce_eval(ctx, e, &v) || !ce_convert(&v, wasmicc_c_type_prim(WASMICC_CTYPE_BOOL))) return 0;
    *out = v.i != 0;
    return 1;
}

/* Runs the body of a loop; *out_done is set when the loop ends. */
static int ce_loop_body(ce_ctx *ctx, const wasmicc_cx_stmt *body, int *out_done)
{
    if (!ce_stmt(ctx, body)) return 0;
    *out_done = ctx->flow == CE_BREAK || ctx->flow == CE_RETURN;
    if (ctx->flow != CE_RETURN) ctx->flow = CE_NEXT;
    return 1;
}

/* Finds the label for a value in the body of a switch, or its default label. */
static const wasmicc_cx_stmt *ce_find_case(const wasmicc_cx_stmt *s, int64_t val, const wasmicc_cx_stmt **dflt)
{
    const wasmicc_cx_stmt *found = NULL;
    size_t k;
    if (s == NULL) return NULL;
    if (s->kind == WASMICC_CXSTMT_BLOCK) {
        for (k = 0u; k < s->as.block.count && found == NULL; ++k) found = ce_find_case(s->as.block.stmts[k], val, dflt);
        return found;
    }
    if (s->kind == WASMICC_CXSTMT_LABEL) return ce_find_case(s->as.label_stmt.stmt, val, dflt);
    if (s->kind != WASMICC_CXSTMT_CASE) return NULL;
    if (s->as.case_stmt.is_default) *dflt = s;
    else if (s->as.case_stmt.val == val) return s;
    return ce_find_case(s->as.case_stmt.stmt, val, dflt);
}

static int ce_switch(ce_ctx *ctx, const wasmicc_cx_stmt *s)
{
    const wasmicc_cx_stmt *dflt = NULL, *to;
    ce_val v;
    if (!ce_eval(ctx, s->as.switch_stmt.expr, &v) || ce_is_float(v.type) || ce_is_address(v.type)) return 0;
    to = ce_find_case(s->as.switch_stmt.body, v.i, &dflt);
    if (to == NULL) to = dflt;
    if (to == NULL) return 1;
    ctx->seek = to;
    if (!ce_stmt(ctx, s->as.switch_stmt.body)) return 0;
    if (ctx->seek != NULL) return 0; /* the label is inside a statement that cannot be entered here */
    if (ctx->flow == CE_BREAK) ctx->flow = CE_NEXT;
    return 1;
}

static int ce_var_decl(ce_ctx *ctx, const wasmicc_cx_sym *sym, const wasmicc_cx_expr *init)
{
    const wasmicc_c_type *ct = ce_type(sym->type);
    uint32_t addr = sym->nrvo > 0 ? ctx->ret_addr : 0u;
    if (sym->is_static) return 0;
    if (addr == 0u) {
        ce_block *b = ce_new_block(ctx, ct->size);
        if (b == NULL) return 0;
        if (sym->is_list_array) b->sym = sym;
        addr = b->base;
    }
    return ce_bind(ctx, sym, addr) && (init == NULL || ce_into(ctx, init, addr, ct));
}

static int ce_stmt(ce_ctx *ctx, const wasmicc_cx_stmt *s)
{
    size_t saved = ctx->slot_count, first;
    int ok = 1, go = 1, done = 0;
    ce_val v;
    if (s == NULL || ctx->flow != CE_NEXT) return 1;
    ce_go_to(ctx, s->span);
    if (++ctx->steps > CE_MAX_STEPS) {
        return ce_stop(ctx, "the evaluation stopped here after 1048576 steps; it may never end");
    }
    if (ctx->seek != NULL && s->kind != WASMICC_CXSTMT_BLOCK && s->kind != WASMICC_CXSTMT_CASE &&
        s->kind != WASMICC_CXSTMT_LABEL) {
        return 1;
    }
    switch (s->kind) {
    case WASMICC_CXSTMT_EMPTY:
        return 1;
    case WASMICC_CXSTMT_EXPR:
        return s->as.expr_stmt.expr == NULL || ce_eval(ctx, s->as.expr_stmt.expr, &v);
    case WASMICC_CXSTMT_VAR_DECL:
        return ce_var_decl(ctx, s->as.var_decl.sym, s->as.var_decl.init);
    case WASMICC_CXSTMT_BLOCK:
        ok = ce_run_list(ctx, s->as.block.stmts, s->as.block.count);
        break;
    case WASMICC_CXSTMT_IF:
        if (s->as.if_stmt.unless_nrvo != NULL) {
            return s->as.if_stmt.unless_nrvo->nrvo > 0 || ce_stmt(ctx, s->as.if_stmt.then_branch);
        }
        ok = ce_cond(ctx, s->as.if_stmt.cond, &go) &&
             ce_stmt(ctx, go ? s->as.if_stmt.then_branch : s->as.if_stmt.else_branch);
        break;
    case WASMICC_CXSTMT_WHILE:
        for (first = ctx->block_count; ok && !done; ce_drop(ctx, first)) {
            ok = ce_cond(ctx, s->as.while_stmt.cond, &go);
            if (!ok || !go) break;
            ok = ce_loop_body(ctx, s->as.while_stmt.body, &done);
        }
        break;
    case WASMICC_CXSTMT_DO_WHILE:
        for (first = ctx->block_count; ok && !done && go; ce_drop(ctx, first)) {
            ok = ce_loop_body(ctx, s->as.while_stmt.body, &done);
            if (ok && !done) ok = ce_cond(ctx, s->as.while_stmt.cond, &go);
        }
        break;
    case WASMICC_CXSTMT_FOR:
        ok = ce_stmt(ctx, s->as.for_stmt.init);
        for (first = ctx->block_count; ok && !done; ce_drop(ctx, first)) {
            size_t inner = ctx->slot_count;
            if (s->as.for_stmt.cond != NULL) ok = ce_cond(ctx, s->as.for_stmt.cond, &go);
            if (!ok || !go) break;
            ok = ce_loop_body(ctx, s->as.for_stmt.body, &done);
            ctx->slot_count = inner;
            if (ok && !done && s->as.for_stmt.step != NULL) ok = ce_eval(ctx, s->as.for_stmt.step, &v);
        }
        break;
    case WASMICC_CXSTMT_SWITCH:
        ok = ce_switch(ctx, s);
        break;
    case WASMICC_CXSTMT_CASE:
        if (ctx->seek == s) ctx->seek = NULL;
        return ce_stmt(ctx, s->as.case_stmt.stmt);
    case WASMICC_CXSTMT_LABEL:
        return ce_stmt(ctx, s->as.label_stmt.stmt);
    case WASMICC_CXSTMT_RETURN:
        if (s->as.ret_stmt.expr != NULL) {
            if (ctx->ret_addr != 0u) {
                ok = ce_into(ctx, s->as.ret_stmt.expr, ctx->ret_addr, ce_type(s->as.ret_stmt.expr->type));
            } else {
                const wasmicc_c_type *rt = ctx->ret.type;
                ce_val v; /* apart from ctx->ret, which calls in the expression use */
                ok = rt != NULL && ce_eval(ctx, s->as.ret_stmt.expr, &v) && ce_convert(&v, rt);
                if (ok) ctx->ret = v;
            }
        }
        ctx->flow = CE_RETURN;
        return ok;
    case WASMICC_CXSTMT_BREAK:
        ctx->flow = CE_BREAK;
        return 1;
    case WASMICC_CXSTMT_CONTINUE:
        ctx->flow = CE_CONTINUE;
        return 1;
    default:
        return 0;
    }
    ctx->slot_count = saved;
    return ok;
}

/* ---------- Results ---------- */

/* Copies an object out of simulated memory; fails when it points to something that does not outlive it. */
static wasmicc_cx_const_data *ce_save(const ce_ctx *ctx, wasmicc_arena *arena, uint32_t addr)
{
    const ce_block *b = ce_find_block(ctx, addr);
    wasmicc_cx_const_data *d = (wasmicc_cx_const_data *)wasmicc_arena_calloc(arena, 1u, sizeof(*d));
    size_t i, refs = 0u;
    d->size = b->size;
    d->bytes = (uint8_t *)wasmicc_arena_calloc(arena, (size_t)b->size * 2u + 1u, 1u);
    d->state = d->bytes + b->size;
    memcpy(d->bytes, b->bytes, b->size);
    memcpy(d->state, b->state, b->size);
    for (i = 0u; i < b->size; ++i) refs += b->state[i] == CE_POINTER;
    if (refs == 0u) return d;
    d->refs = (wasmicc_cx_const_ref *)wasmicc_arena_calloc(arena, refs, sizeof(wasmicc_cx_const_ref));
    for (i = 0u; i < b->size; ++i) {
        wasmicc_cx_const_ref *r;
        const ce_block *to;
        uint32_t at;
        if (b->state[i] != CE_POINTER) continue;
        at = (uint32_t)b->bytes[i] | (uint32_t)b->bytes[i + 1u] << 8 | (uint32_t)b->bytes[i + 2u] << 16 |
             (uint32_t)b->bytes[i + 3u] << 24;
        to = ce_find_block(ctx, at);
        if (to != NULL && to->sym != NULL && to->sym->is_list_array && to->sym->const_data == NULL) {
            ((wasmicc_cx_sym *)to->sym)->const_data = ce_save(ctx, arena, to->base);
        }
        if (to == NULL || (to->sym != NULL ? !ce_outlives(to->sym) : to->lit == NULL)) return NULL;
        r = &d->refs[d->ref_count++];
        r->offset = (uint32_t)i;
        r->sym = to->sym;
        r->lit = to->lit;
        r->addend = at - to->base;
    }
    return d;
}

/* Evaluates the initialiser of sym; returns NULL when its value is not constant. */
const wasmicc_cx_const_data *cx_eval_data(
    cx_parser *p, wasmicc_cx_sym *sym, const wasmicc_cx_expr *init,
    wasmicc_cx_stmt *const *stmts, size_t stmt_count, int is_start)
{
    const wasmicc_c_type *ct = ce_type(sym->type);
    const wasmicc_cx_const_data *data = NULL;
    ce_block *b;
    uint32_t addr;
    ce_ctx ctx;
    ce_init(&ctx, p, init != NULL ? init->span : stmt_count > 0u ? stmts[0]->span : p->toks[p->pos].span);
    ctx.is_start = is_start;
    b = ce_new_block(&ctx, ct->size);
    if (b != NULL) {
        addr = b->base;
        b->sym = sym;
        if (ce_bind(&ctx, sym, addr) && (init == NULL || ce_into(&ctx, init, addr, ct)) &&
            ce_run_list(&ctx, stmts, stmt_count)) {
            data = ce_save(&ctx, p->arena, addr);
        }
    }
    p->eval_stop = ctx.stop;
    ce_end(&ctx);
    return data;
}

/* Evaluates the initialiser of sym and keeps its value for constant expressions; returns 0 when it has none. */
int cx_eval_object(
    cx_parser *p, wasmicc_cx_sym *sym, const wasmicc_cx_expr *init,
    wasmicc_cx_stmt *const *stmts, size_t stmt_count)
{
    sym->const_data = cx_eval_data(p, sym, init, stmts, stmt_count, 0);
    return sym->const_data != NULL;
}

/* Reads up to four bytes of constant data; returns 0 when a pointer starts among them after the first. */
int cx_const_data_word(const wasmicc_cx_const_data *d, uint32_t at, uint32_t size, uint32_t *out)
{
    uint32_t k;
    *out = 0u;
    for (k = 0u; k < size; ++k) {
        if (d->state[at + k] == CE_POINTER) return 0;
        *out |= (uint32_t)d->bytes[at + k] << (8u * k);
    }
    return 1;
}

/* Evaluates a constant number: returns 1 for an integer, 2 for a floating-point value and 0 when it is no constant. */
int cx_eval_number(const wasmicc_cx_expr *e, int64_t *out_int, double *out_float)
{
    ce_ctx ctx;
    ce_val v;
    int kind = 0;
    ce_init(&ctx, NULL, e->span);
    if (ce_eval(&ctx, e, &v) && v.type->kind != WASMICC_CTYPE_VOID) {
        kind = ce_is_float(v.type) ? 2 : ce_is_address(v.type) ? 0 : 1;
    }
    ce_end(&ctx);
    if (kind == 1) *out_int = v.i;
    if (kind == 2) *out_float = v.f;
    return kind;
}

/* Gives the bit-field that e names, or NULL. */
const wasmicc_c_field *cx_bitfield_of(const wasmicc_cx_expr *e)
{
    return e->kind == WASMICC_CXEXPR_MEMBER ? ce_bitfield_of(e) : NULL;
}

/* Says whether sym is a constant whose value is kept as an object, such as one of enum type. */
static int is_kept_scalar(const wasmicc_cx_sym *sym)
{
    return !sym->has_const_int && sym->const_data != NULL && wasmicc_cx_type_is_scalar(sym->type);
}

/* Evaluates an integer constant expression; *stop says which limit ended that, if one did. */
static int eval_int(const cx_parser *p, const wasmicc_cx_expr *e, int64_t *out, cx_eval_stop *stop)
{
    ce_ctx ctx;
    ce_val v;
    int ok;
    memset(stop, 0, sizeof(*stop));
    if (e == NULL) return 0;
    if (e->kind == WASMICC_CXEXPR_INT_LIT) {
        *out = e->as.int_lit.val;
        return !e->as.int_lit.is_open;
    }
    if (e->kind == WASMICC_CXEXPR_IDENT && e->as.ident.sym != NULL && !is_kept_scalar(e->as.ident.sym)) {
        const wasmicc_cx_sym *sym = e->as.ident.sym;
        if (sym->kind != WASMICC_CXSYM_ENUM_CONST && !sym->has_const_int) return 0;
        *out = sym->kind == WASMICC_CXSYM_ENUM_CONST ? sym->enum_val : sym->const_int_val;
        return 1;
    }
    ce_init(&ctx, p, e->span);
    ok = ce_eval(&ctx, e, &v) && !ce_is_float(v.type) && v.type->kind != WASMICC_CTYPE_VOID &&
         (!ce_is_address(v.type) || v.i == 0);
    ce_end(&ctx);
    if (ok) *out = v.i;
    *stop = ctx.stop;
    return ok;
}

/* Evaluates an integer constant expression, if e is one. */
int cx_eval_int(const wasmicc_cx_expr *e, int64_t *out)
{
    cx_eval_stop stop;
    return eval_int(NULL, e, out, &stop);
}

/* Evaluates an expression that must be an integer constant; cx_error_constant reports it when it is not. */
int cx_eval_const(cx_parser *p, const wasmicc_cx_expr *e, int64_t *out) { return eval_int(p, e, out, &p->eval_stop); }
