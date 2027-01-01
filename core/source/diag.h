#ifndef WASMCC_DIAG_H
#define WASMCC_DIAG_H

#include "source/arena.h"
#include "source/source.h"

#include <stddef.h>
#include <stdint.h>

#define WASMCC_DIAG_DEFAULT_MAX_ERRORS 20u
#define WASMCC_DIAG_DEFAULT_MAX_STEPS 3u

typedef enum wasmcc_diag_severity {
    WASMCC_DIAG_NOTE = 0,
    WASMCC_DIAG_WARNING = 1,
    WASMCC_DIAG_ERROR = 2
} wasmcc_diag_severity;

typedef struct wasmcc_diag {
    wasmcc_diag_severity severity;
    wasmcc_span span;
    const char *message;
    const char *fix;
} wasmcc_diag;

typedef void (*wasmcc_write_fn)(void *user_data, int is_error, const char *text, size_t len);

typedef struct wasmcc_diag_list {
    wasmcc_arena *arena;
    wasmcc_diag *items;
    size_t count;
    size_t cap;
    uint32_t error_count;
    uint32_t max_errors;
    uint32_t max_steps; /* how many steps that led to an error its notes show; 0 shows all, also inside libraries */
} wasmcc_diag_list;

void wasmcc_diag_init(wasmcc_diag_list *list, wasmcc_arena *arena, uint32_t max_errors);
int wasmcc_diag_add(
    wasmcc_diag_list *list,
    wasmcc_diag_severity severity,
    wasmcc_span span,
    const char *message,
    const char *fix
);
/* Says whether one of the first count diagnostics has this place and message. */
int wasmcc_diag_has(const wasmcc_diag_list *list, size_t count, wasmcc_span span, const char *message);
size_t wasmcc_diag_count(const wasmcc_diag_list *list);
uint32_t wasmcc_diag_error_count(const wasmcc_diag_list *list);
const wasmcc_diag *wasmcc_diag_get(const wasmcc_diag_list *list, size_t index);
size_t wasmcc_diag_format_one(
    const wasmcc_source_mgr *src,
    const wasmcc_diag *diag,
    char *buf,
    size_t cap
);
void wasmcc_diag_format_all(
    const wasmcc_source_mgr *src,
    const wasmcc_diag_list *list,
    wasmcc_write_fn write_fn,
    void *user_data
);

#endif /* WASMCC_DIAG_H */
