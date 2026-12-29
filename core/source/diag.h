#ifndef WASMICC_DIAG_H
#define WASMICC_DIAG_H

#include "source/arena.h"
#include "source/source.h"

#include <stddef.h>
#include <stdint.h>

#define WASMICC_DIAG_DEFAULT_MAX_ERRORS 20u
#define WASMICC_DIAG_DEFAULT_MAX_STEPS 3u

typedef enum wasmicc_diag_severity {
    WASMICC_DIAG_NOTE = 0,
    WASMICC_DIAG_WARNING = 1,
    WASMICC_DIAG_ERROR = 2
} wasmicc_diag_severity;

typedef struct wasmicc_diag {
    wasmicc_diag_severity severity;
    wasmicc_span span;
    const char *message;
    const char *fix;
} wasmicc_diag;

typedef void (*wasmicc_write_fn)(void *user_data, int is_error, const char *text, size_t len);

typedef struct wasmicc_diag_list {
    wasmicc_arena *arena;
    wasmicc_diag *items;
    size_t count;
    size_t cap;
    uint32_t error_count;
    uint32_t max_errors;
    uint32_t max_steps; /* how many steps that led to an error its notes show; 0 shows all, also inside libraries */
} wasmicc_diag_list;

void wasmicc_diag_init(wasmicc_diag_list *list, wasmicc_arena *arena, uint32_t max_errors);
int wasmicc_diag_add(
    wasmicc_diag_list *list,
    wasmicc_diag_severity severity,
    wasmicc_span span,
    const char *message,
    const char *fix
);
/* Says whether one of the first count diagnostics has this place and message. */
int wasmicc_diag_has(const wasmicc_diag_list *list, size_t count, wasmicc_span span, const char *message);
size_t wasmicc_diag_count(const wasmicc_diag_list *list);
uint32_t wasmicc_diag_error_count(const wasmicc_diag_list *list);
const wasmicc_diag *wasmicc_diag_get(const wasmicc_diag_list *list, size_t index);
size_t wasmicc_diag_format_one(
    const wasmicc_source_mgr *src,
    const wasmicc_diag *diag,
    char *buf,
    size_t cap
);
void wasmicc_diag_format_all(
    const wasmicc_source_mgr *src,
    const wasmicc_diag_list *list,
    wasmicc_write_fn write_fn,
    void *user_data
);

#endif /* WASMICC_DIAG_H */
