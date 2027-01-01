#ifndef WASMCC_C_TYPE_H
#define WASMCC_C_TYPE_H

#include "source/arena.h"

#include <stddef.h>
#include <stdint.h>

typedef struct wasmcc_c_type wasmcc_c_type;

typedef enum wasmcc_c_type_kind {
    WASMCC_CTYPE_VOID = 0,
    WASMCC_CTYPE_BOOL,
    WASMCC_CTYPE_CHAR,
    WASMCC_CTYPE_UCHAR,
    WASMCC_CTYPE_SHORT,
    WASMCC_CTYPE_USHORT,
    WASMCC_CTYPE_INT,
    WASMCC_CTYPE_UINT,
    WASMCC_CTYPE_LONG,
    WASMCC_CTYPE_ULONG,
    WASMCC_CTYPE_LLONG,
    WASMCC_CTYPE_ULLONG,
    WASMCC_CTYPE_FLOAT,
    WASMCC_CTYPE_DOUBLE,
    WASMCC_CTYPE_PTR,
    WASMCC_CTYPE_ARRAY,
    WASMCC_CTYPE_STRUCT,
    WASMCC_CTYPE_UNION,
    WASMCC_CTYPE_FUNC,
    WASMCC_CTYPE_V128
} wasmcc_c_type_kind;

typedef struct wasmcc_c_field {
    const char *name;
    const wasmcc_c_type *type;
    uint32_t offset;
    uint32_t explicit_align;
    int is_const;
    int is_bitfield;
    int is_anon;
    int is_promoted;
    uint8_t max_align; /* what "packed" or #pragma pack limits the alignment to, or 0 */
    uint8_t bit_width;
    uint8_t bit_offset;
} wasmcc_c_field;

struct wasmcc_c_type {
    wasmcc_c_type_kind kind;
    uint32_t size;
    uint32_t align;
    const wasmcc_c_type *pointee;
    const wasmcc_c_type *elem;
    uint32_t array_len;
    const char *tag;
    wasmcc_c_field *fields;
    size_t field_count;
    int is_complete;
    const wasmcc_c_type *ret;
    const wasmcc_c_type **params;
    size_t param_count;
    int is_variadic;
    int is_schar;      /* char written as 'signed char' (same layout, distinct in _Generic) */
    int pointee_const; /* pointer to, or array of, a const-qualified type */
    int is_unproto;    /* function declared with (), so nothing is known of its parameters */
    int is_loose;      /* function without a prototype, so a call with other arguments only gets a warning */
};

const wasmcc_c_type *wasmcc_c_type_prim(wasmcc_c_type_kind kind);
wasmcc_c_type *wasmcc_c_type_ptr(wasmcc_arena *arena, const wasmcc_c_type *pointee);
wasmcc_c_type *wasmcc_c_type_array(wasmcc_arena *arena, const wasmcc_c_type *elem, uint32_t len);
wasmcc_c_type *wasmcc_c_type_struct(wasmcc_arena *arena, const char *tag);
wasmcc_c_type *wasmcc_c_type_union(wasmcc_arena *arena, const char *tag);
wasmcc_c_type *wasmcc_c_type_func(
    wasmcc_arena *arena,
    const wasmcc_c_type *ret,
    const wasmcc_c_type **params,
    size_t param_count,
    int is_variadic
);

/* Limits the alignment of a member; returns 0 for a bit-field, which cannot be packed yet. */
int wasmcc_c_field_limit(wasmcc_c_field *f, uint32_t max_align);

/* Says whether a struct of these fields fits in memory. */
int wasmcc_c_fields_fit(const wasmcc_c_field *fields, size_t count);
void wasmcc_c_type_layout_struct_arena(
    wasmcc_arena *arena, wasmcc_c_type *ty, wasmcc_c_field *fields, size_t count);
void wasmcc_c_type_layout_union_arena(
    wasmcc_arena *arena, wasmcc_c_type *ty, wasmcc_c_field *fields, size_t count);
void wasmcc_c_type_layout_struct(wasmcc_c_type *ty, wasmcc_c_field *fields, size_t count);
void wasmcc_c_type_layout_union(wasmcc_c_type *ty, wasmcc_c_field *fields, size_t count);

int wasmcc_c_type_is_int(const wasmcc_c_type *ty);
int wasmcc_c_type_is_float(const wasmcc_c_type *ty);
int wasmcc_c_type_is_signed(const wasmcc_c_type *ty);
int wasmcc_c_type_is_ptr(const wasmcc_c_type *ty);
const wasmcc_c_type *wasmcc_c_type_promote(const wasmcc_c_type *ty);
const wasmcc_c_type *wasmcc_c_type_usual_arith(const wasmcc_c_type *a, const wasmcc_c_type *b);
int wasmcc_c_type_is_scalar(const wasmcc_c_type *ty);
int wasmcc_c_type_equal(const wasmcc_c_type *a, const wasmcc_c_type *b);
int wasmcc_c_type_generic_match(const wasmcc_c_type *a, const wasmcc_c_type *b);
const wasmcc_c_type *wasmcc_c_type_schar(void);
const wasmcc_c_field *wasmcc_c_type_find_field(const wasmcc_c_type *ty, const char *name);

#endif /* WASMCC_C_TYPE_H */
