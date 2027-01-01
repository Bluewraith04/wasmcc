#ifndef WASMCC_SOURCE_H
#define WASMCC_SOURCE_H

#include "source/arena.h"

#include <stddef.h>
#include <stdint.h>

typedef uint32_t wasmcc_file_id;

#define WASMCC_FILE_INVALID ((wasmcc_file_id)0u)

typedef struct wasmcc_span {
    wasmcc_file_id file_id;
    uint32_t offset;
    uint32_t length;
} wasmcc_span;

typedef struct wasmcc_loc {
    const char *filename;
    uint32_t line;
    uint32_t col;
} wasmcc_loc;

typedef struct wasmcc_loader {
    int (*read_file)(void *user_data, const char *path, const char **out_data, size_t *out_len);
    void *user_data;
} wasmcc_loader;

typedef struct wasmcc_source_file {
    wasmcc_file_id id;
    const char *filename;
    const char *data;
    size_t len;
    uint32_t *line_offsets;
    uint32_t line_count;
    int is_library; /* a header that comes with the compiler */
} wasmcc_source_file;

typedef struct wasmcc_source_mgr {
    wasmcc_arena *arena;
    wasmcc_loader loader;
    wasmcc_source_file *files;
    size_t file_count;
    size_t file_cap;
} wasmcc_source_mgr;

void wasmcc_source_init(wasmcc_source_mgr *mgr, wasmcc_arena *arena, const wasmcc_loader *loader);
wasmcc_file_id wasmcc_source_add_buffer(wasmcc_source_mgr *mgr, const char *filename, const char *data, size_t len);
wasmcc_file_id wasmcc_source_add_library(wasmcc_source_mgr *mgr, const char *name, const char *data, size_t len);
int wasmcc_source_is_library(const wasmcc_source_mgr *mgr, wasmcc_span span);
wasmcc_file_id wasmcc_source_load_embedded(wasmcc_source_mgr *mgr, const char *name);
wasmcc_file_id wasmcc_source_load(wasmcc_source_mgr *mgr, const char *path);
const wasmcc_source_file *wasmcc_source_get_file(const wasmcc_source_mgr *mgr, wasmcc_file_id id);
wasmcc_loc wasmcc_source_locate(const wasmcc_source_mgr *mgr, wasmcc_span span);

#endif /* WASMCC_SOURCE_H */
