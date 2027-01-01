#ifndef WASMCC_DRIVER_H
#define WASMCC_DRIVER_H

#include "ir/ir.h"
#include "source/arena.h"
#include "source/diag.h"
#include "source/source.h"

#include <stddef.h>
#include <stdint.h>

#define WASMCC_VERSION_MAJOR 0
#define WASMCC_VERSION_MINOR 1
#define WASMCC_VERSION_PATCH 0
#define WASMCC_VERSION_STRING "0.1.0"

typedef void (*wasmcc_diag_cb)(
    void *user_data,
    int severity,
    const char *file,
    uint32_t line,
    uint32_t col,
    uint32_t length,
    const char *message,
    const char *fix
);

typedef struct wasmcc_host {
    void (*write)(void *user_data, int is_error, const char *text, size_t len);
    int (*read_file)(void *user_data, const char *path, const char **out_data, size_t *out_len);
    int (*write_file)(void *user_data, const char *path, const uint8_t *data, size_t len);
    wasmcc_diag_cb on_diag;
    void *user_data;
} wasmcc_host;

typedef struct wasmcc_define_arg {
    const char *name;
    const char *value;
} wasmcc_define_arg;

typedef struct wasmcc_compile_req {
    wasmcc_arena *arena;
    wasmcc_source_mgr *src;
    wasmcc_diag_list *diags;
    wasmcc_file_id main_file;
    const char *const *include_dirs;
    size_t include_dir_count;
    const wasmcc_define_arg *defines;
    size_t define_count;
    const char *const *undefines;
    size_t undefine_count;
    const char *std_name;
    int debug_info;
    int trap_signed_overflow;
    int simd128;
    int preprocess_only;
    int dump_macros;         /* -dM: with preprocess_only, print macros instead of tokens */
    const char *prelude;     /* -D/-U/-include as #define/#undef/#include lines, in command-line order */
    wasmcc_write_fn write_fn;
    void *write_user_data;
} wasmcc_compile_req;

typedef struct wasmcc_frontend {
    const char *name;
    const char *const *extensions;
    size_t extension_count;
    int (*compile)(const wasmcc_compile_req *req, uint8_t **out_bytes, size_t *out_len);
    int (*compile_to_ir)(const wasmcc_compile_req *req, wasmcc_ir_module *out_mod);
    wasmcc_readable_name_fn readable_name; /* NULL when linked names are already what the program says */
} wasmcc_frontend;

int wasmcc_driver_run(
    const wasmcc_host *host,
    const wasmcc_frontend *const *frontends,
    size_t frontend_count,
    int argc,
    const char *const *argv
);

#endif /* WASMCC_DRIVER_H */
