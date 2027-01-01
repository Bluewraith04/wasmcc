#include "source/source.h"
#include "source/embedded_headers.h"

#include <string.h>

static wasmcc_file_id wasmcc_source_find(const wasmcc_source_mgr *mgr, const char *filename)
{
    size_t i;
    if (mgr == NULL || filename == NULL) {
        return WASMCC_FILE_INVALID;
    }
    for (i = 0u; i < mgr->file_count; ++i) {
        if (strcmp(mgr->files[i].filename, filename) == 0) {
            return mgr->files[i].id;
        }
    }
    return WASMCC_FILE_INVALID;
}

static int wasmcc_source_build_lines(wasmcc_arena *arena, const char *data, size_t len, uint32_t **out_offsets, uint32_t *out_count)
{
    uint32_t count = 1u;
    size_t i;
    uint32_t *offsets;
    uint32_t idx = 1u;

    for (i = 0u; i < len; ++i) {
        if (data[i] == '\n') {
            ++count;
        }
    }

    offsets = (uint32_t *)wasmcc_arena_alloc(arena, (size_t)count * sizeof(uint32_t));
    if (offsets == NULL) {
        return 0;
    }
    offsets[0] = 0u;
    for (i = 0u; i < len; ++i) {
        if (data[i] == '\n') {
            offsets[idx++] = (uint32_t)(i + 1u);
        }
    }
    *out_offsets = offsets;
    *out_count = count;
    return 1;
}

void wasmcc_source_init(wasmcc_source_mgr *mgr, wasmcc_arena *arena, const wasmcc_loader *loader)
{
    if (mgr == NULL) {
        return;
    }
    mgr->arena = arena;
    if (loader != NULL) {
        mgr->loader = *loader;
    } else {
        mgr->loader.read_file = NULL;
        mgr->loader.user_data = NULL;
    }
    mgr->files = NULL;
    mgr->file_count = 0u;
    mgr->file_cap = 0u;
}

wasmcc_file_id wasmcc_source_add_buffer(wasmcc_source_mgr *mgr, const char *filename, const char *data, size_t len)
{
    wasmcc_file_id existing;
    char *name_copy;
    char *data_copy;
    uint32_t *line_offsets = NULL;
    uint32_t line_count = 0u;
    wasmcc_source_file *file;

    if (mgr == NULL || mgr->arena == NULL || filename == NULL) {
        return WASMCC_FILE_INVALID;
    }
    existing = wasmcc_source_find(mgr, filename);
    if (existing != WASMCC_FILE_INVALID) {
        return existing;
    }
    if (data == NULL) {
        data = "";
        len = 0u;
    }

    name_copy = wasmcc_arena_strndup(mgr->arena, filename, strlen(filename));
    data_copy = wasmcc_arena_strndup(mgr->arena, data, len);
    if (name_copy == NULL || data_copy == NULL) {
        return WASMCC_FILE_INVALID;
    }
    if (!wasmcc_source_build_lines(mgr->arena, data_copy, len, &line_offsets, &line_count)) {
        return WASMCC_FILE_INVALID;
    }

    if (mgr->file_count == mgr->file_cap) {
        size_t new_cap = mgr->file_cap == 0u ? 16u : mgr->file_cap * 2u;
        wasmcc_source_file *new_files = (wasmcc_source_file *)wasmcc_arena_alloc(
            mgr->arena, new_cap * sizeof(wasmcc_source_file));
        if (new_files == NULL) {
            return WASMCC_FILE_INVALID;
        }
        if (mgr->file_count > 0u) {
            memcpy(new_files, mgr->files, mgr->file_count * sizeof(wasmcc_source_file));
        }
        mgr->files = new_files;
        mgr->file_cap = new_cap;
    }

    file = &mgr->files[mgr->file_count];
    file->id = (wasmcc_file_id)(mgr->file_count + 1u);
    file->filename = name_copy;
    file->data = data_copy;
    file->len = len;
    file->line_offsets = line_offsets;
    file->line_count = line_count;
    file->is_library = 0;
    mgr->file_count++;
    return file->id;
}

/* Adds a header that comes with the compiler. */
wasmcc_file_id wasmcc_source_add_library(wasmcc_source_mgr *mgr, const char *name, const char *data, size_t len)
{
    const wasmcc_file_id id = wasmcc_source_add_buffer(mgr, name, data, len);
    if (id != WASMCC_FILE_INVALID) mgr->files[(size_t)id - 1u].is_library = 1;
    return id;
}

/* Says whether span lies in a header that comes with the compiler. */
int wasmcc_source_is_library(const wasmcc_source_mgr *mgr, wasmcc_span span)
{
    const wasmcc_source_file *file = wasmcc_source_get_file(mgr, span.file_id);
    return file != NULL && file->is_library;
}

wasmcc_file_id wasmcc_source_load_embedded(wasmcc_source_mgr *mgr, const char *name)
{
    wasmcc_file_id existing;
    const char *content;
    size_t len = 0u;

    if (mgr == NULL || name == NULL) {
        return WASMCC_FILE_INVALID;
    }
    existing = wasmcc_source_find(mgr, name);
    if (existing != WASMCC_FILE_INVALID) {
        return existing;
    }
    content = wasmcc_embedded_header_lookup(name, &len);
    if (content == NULL) {
        return WASMCC_FILE_INVALID;
    }
    return wasmcc_source_add_library(mgr, name, content, len);
}

wasmcc_file_id wasmcc_source_load(wasmcc_source_mgr *mgr, const char *path)
{
    wasmcc_file_id existing;
    const char *data = NULL;
    size_t len = 0u;

    if (mgr == NULL || path == NULL) {
        return WASMCC_FILE_INVALID;
    }
    existing = wasmcc_source_find(mgr, path);
    if (existing != WASMCC_FILE_INVALID) {
        return existing;
    }
    if (mgr->loader.read_file == NULL) {
        return WASMCC_FILE_INVALID;
    }
    if (mgr->loader.read_file(mgr->loader.user_data, path, &data, &len) != 0 || data == NULL) {
        return WASMCC_FILE_INVALID;
    }
    return wasmcc_source_add_buffer(mgr, path, data, len);
}

const wasmcc_source_file *wasmcc_source_get_file(const wasmcc_source_mgr *mgr, wasmcc_file_id id)
{
    if (mgr == NULL || id == WASMCC_FILE_INVALID || (size_t)id > mgr->file_count) {
        return NULL;
    }
    return &mgr->files[(size_t)id - 1u];
}

wasmcc_loc wasmcc_source_locate(const wasmcc_source_mgr *mgr, wasmcc_span span)
{
    wasmcc_loc loc;
    const wasmcc_source_file *file;
    uint32_t offset;
    uint32_t lo;
    uint32_t hi;
    uint32_t line_idx;

    loc.filename = "<unknown>";
    loc.line = 1u;
    loc.col = 1u;

    file = wasmcc_source_get_file(mgr, span.file_id);
    if (file == NULL) {
        return loc;
    }
    loc.filename = file->filename;

    offset = span.offset;
    if ((size_t)offset > file->len) {
        offset = (uint32_t)file->len;
    }

    lo = 0u;
    hi = file->line_count;
    while (lo + 1u < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        if (file->line_offsets[mid] <= offset) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    line_idx = lo;
    loc.line = line_idx + 1u;
    loc.col = (offset - file->line_offsets[line_idx]) + 1u;
    return loc;
}
