#ifndef WASMCC_PP_H
#define WASMCC_PP_H

#include "pp/token.h"
#include "source/arena.h"
#include "source/diag.h"
#include "source/source.h"

#include <stddef.h>
#include <stdint.h>

#define WASMCC_PP_MAX_INCLUDE_DEPTH 64u
#define WASMCC_PP_MAX_MACRO_DEPTH 64u
#define WASMCC_PP_MAX_IF_DEPTH 128u
#define WASMCC_PP_MAX_PACK_DEPTH 64u

typedef const char *(*wasmcc_pp_extra_header_fn)(const char *name, size_t *out_len);
/* The message for a header that was not found, with a likely fix or NULL. */
typedef const char *(*wasmcc_pp_missing_header_fn)(wasmcc_arena *arena, const char *name, const char **out_fix);

typedef struct wasmcc_pp_opts {
    const wasmcc_lex_tables *tables;
    const char *const *include_dirs;
    size_t include_dir_count;
    const char *std_name;
    int debug_info;
    wasmcc_pp_extra_header_fn extra_header_lookup;
    wasmcc_pp_missing_header_fn missing_header; /* NULL: one fixed message */
} wasmcc_pp_opts;

typedef struct wasmcc_macro wasmcc_macro;

typedef struct wasmcc_if_frame {
    int active;
    int any_taken;
    int parent_active;
} wasmcc_if_frame;

typedef struct wasmcc_pp {
    wasmcc_arena *arena;
    wasmcc_source_mgr *src;
    wasmcc_diag_list *diags;
    wasmcc_pp_opts opts;

    wasmcc_macro *macros;
    size_t macro_count;
    size_t macro_cap;

    wasmcc_macro *pushed; /* what #pragma push_macro saved */
    size_t pushed_count;
    size_t pushed_cap;

    uint8_t pack; /* what #pragma pack set, or 0 */
    uint8_t pack_stack[WASMCC_PP_MAX_PACK_DEPTH];
    const char *pack_names[WASMCC_PP_MAX_PACK_DEPTH];
    size_t pack_depth;
    struct wasmcc_tok_buf *out; /* the tokens written so far; the first pack_marked know their pack */
    size_t pack_marked;

    wasmcc_file_id *once_files;
    size_t once_count;
    size_t once_cap;

    uint32_t include_depth;
    uint32_t macro_depth;
    int32_t line_bias;
    wasmcc_file_id prelude_file; /* command-line -D/-U/-include buffer, processed before the main file */
    const char *file_override;       /* #line N "name" */
    wasmcc_file_id file_override_fid;

    wasmcc_if_frame if_stack[WASMCC_PP_MAX_IF_DEPTH];
    size_t if_depth;
} wasmcc_pp;

void wasmcc_pp_init(
    wasmcc_pp *pp,
    wasmcc_arena *arena,
    wasmcc_source_mgr *src,
    wasmcc_diag_list *diags,
    const wasmcc_pp_opts *opts
);

int wasmcc_pp_define(wasmcc_pp *pp, const char *name, const char *value);
void wasmcc_pp_undef(wasmcc_pp *pp, const char *name);

int wasmcc_pp_process_file(
    wasmcc_pp *pp,
    wasmcc_file_id file_id,
    wasmcc_tok **out_tokens,
    size_t *out_count
);

void wasmcc_pp_dump(
    const wasmcc_tok *tokens,
    size_t count,
    wasmcc_write_fn write_fn,
    void *user_data
);

/** Print every defined macro as a #define line (-dM -E). */
void wasmcc_pp_dump_macros(const wasmcc_pp *pp, wasmcc_write_fn write_fn, void *user_data);

/** Apply command-line text (#define/#undef/#include lines) before the main file; NULL is a no-op. */
void wasmcc_pp_set_prelude(wasmcc_pp *pp, const char *text);

#endif /* WASMCC_PP_H */
