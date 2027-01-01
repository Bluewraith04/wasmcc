#include "source/diag.h"

#include <string.h>

typedef struct wasmcc_fmt_buf {
    char *buf;
    size_t cap;
    size_t len;
} wasmcc_fmt_buf;

static void wasmcc_fmt_putc(wasmcc_fmt_buf *out, char c)
{
    if (out->len + 1u < out->cap && out->buf != NULL) {
        out->buf[out->len] = c;
    }
    out->len++;
}

static void wasmcc_fmt_puts(wasmcc_fmt_buf *out, const char *s)
{
    if (s == NULL) {
        return;
    }
    while (*s != '\0') {
        wasmcc_fmt_putc(out, *s++);
    }
}

static void wasmcc_fmt_u32(wasmcc_fmt_buf *out, uint32_t v)
{
    char digits[16];
    size_t n = 0u;
    if (v == 0u) {
        wasmcc_fmt_putc(out, '0');
        return;
    }
    while (v > 0u) {
        digits[n++] = (char)('0' + (v % 10u));
        v /= 10u;
    }
    while (n > 0u) {
        wasmcc_fmt_putc(out, digits[--n]);
    }
}

static const char *wasmcc_severity_str(wasmcc_diag_severity severity)
{
    switch (severity) {
    case WASMCC_DIAG_NOTE:
        return "note";
    case WASMCC_DIAG_WARNING:
        return "warning";
    case WASMCC_DIAG_ERROR:
    default:
        return "error";
    }
}

void wasmcc_diag_init(wasmcc_diag_list *list, wasmcc_arena *arena, uint32_t max_errors)
{
    if (list == NULL) {
        return;
    }
    list->arena = arena;
    list->items = NULL;
    list->count = 0u;
    list->cap = 0u;
    list->error_count = 0u;
    list->max_errors = max_errors != 0u ? max_errors : WASMCC_DIAG_DEFAULT_MAX_ERRORS;
    list->max_steps = WASMCC_DIAG_DEFAULT_MAX_STEPS;
}

int wasmcc_diag_add(
    wasmcc_diag_list *list,
    wasmcc_diag_severity severity,
    wasmcc_span span,
    const char *message,
    const char *fix
)
{
    wasmcc_diag *item;

    if (list == NULL || list->arena == NULL || message == NULL) {
        return 0;
    }
    if (severity == WASMCC_DIAG_ERROR && list->error_count >= list->max_errors) {
        return 0;
    }

    if (list->count == list->cap) {
        size_t new_cap = list->cap == 0u ? 16u : list->cap * 2u;
        wasmcc_diag *new_items = (wasmcc_diag *)wasmcc_arena_alloc(
            list->arena, new_cap * sizeof(wasmcc_diag));
        if (new_items == NULL) {
            return 0;
        }
        if (list->count > 0u) {
            memcpy(new_items, list->items, list->count * sizeof(wasmcc_diag));
        }
        list->items = new_items;
        list->cap = new_cap;
    }

    item = &list->items[list->count++];
    item->severity = severity;
    item->span = span;
    item->message = wasmcc_arena_strndup(list->arena, message, strlen(message));
    item->fix = fix != NULL ? wasmcc_arena_strndup(list->arena, fix, strlen(fix)) : NULL;

    if (severity == WASMCC_DIAG_ERROR) {
        list->error_count++;
    }
    return 1;
}

int wasmcc_diag_has(const wasmcc_diag_list *list, size_t count, wasmcc_span span, const char *message)
{
    size_t i;
    for (i = 0u; i < count; ++i) {
        const wasmcc_diag *d = &list->items[i];
        if (d->span.file_id == span.file_id && d->span.offset == span.offset && strcmp(d->message, message) == 0) return 1;
    }
    return 0;
}

size_t wasmcc_diag_count(const wasmcc_diag_list *list)
{
    return list != NULL ? list->count : 0u;
}

uint32_t wasmcc_diag_error_count(const wasmcc_diag_list *list)
{
    return list != NULL ? list->error_count : 0u;
}

const wasmcc_diag *wasmcc_diag_get(const wasmcc_diag_list *list, size_t index)
{
    if (list == NULL || index >= list->count) {
        return NULL;
    }
    return &list->items[index];
}

size_t wasmcc_diag_format_one(
    const wasmcc_source_mgr *src,
    const wasmcc_diag *diag,
    char *buf,
    size_t cap
)
{
    wasmcc_fmt_buf out;
    wasmcc_loc loc;

    if (diag == NULL) {
        if (buf != NULL && cap > 0u) {
            buf[0] = '\0';
        }
        return 0u;
    }

    out.buf = buf;
    out.cap = cap;
    out.len = 0u;

    loc = wasmcc_source_locate(src, diag->span);

    wasmcc_fmt_puts(&out, loc.filename);
    wasmcc_fmt_putc(&out, ':');
    wasmcc_fmt_u32(&out, loc.line);
    wasmcc_fmt_putc(&out, ':');
    wasmcc_fmt_u32(&out, loc.col);
    wasmcc_fmt_puts(&out, ": ");
    wasmcc_fmt_puts(&out, wasmcc_severity_str(diag->severity));
    wasmcc_fmt_puts(&out, ": ");
    wasmcc_fmt_puts(&out, diag->message);
    wasmcc_fmt_putc(&out, '\n');

    if (diag->fix != NULL && diag->fix[0] != '\0') {
        wasmcc_fmt_puts(&out, loc.filename);
        wasmcc_fmt_putc(&out, ':');
        wasmcc_fmt_u32(&out, loc.line);
        wasmcc_fmt_putc(&out, ':');
        wasmcc_fmt_u32(&out, loc.col);
        wasmcc_fmt_puts(&out, ": note: fix: ");
        wasmcc_fmt_puts(&out, diag->fix);
        wasmcc_fmt_putc(&out, '\n');
    }

    if (buf != NULL && cap > 0u) {
        size_t nul_pos = out.len < cap ? out.len : cap - 1u;
        buf[nul_pos] = '\0';
    }
    return out.len;
}

void wasmcc_diag_format_all(
    const wasmcc_source_mgr *src,
    const wasmcc_diag_list *list,
    wasmcc_write_fn write_fn,
    void *user_data
)
{
    size_t i;
    char stack_buf[512];

    if (list == NULL || write_fn == NULL) {
        return;
    }
    for (i = 0u; i < list->count; ++i) {
        const wasmcc_diag *diag = &list->items[i];
        size_t len = wasmcc_diag_format_one(src, diag, stack_buf, sizeof(stack_buf));
        char *text = len < sizeof(stack_buf) ? stack_buf : (char *)wasmcc_arena_alloc(list->arena, len + 1u);
        if (text == NULL) {
            write_fn(user_data, 1, stack_buf, sizeof(stack_buf) - 1u);
            continue;
        }
        if (text != stack_buf) (void)wasmcc_diag_format_one(src, diag, text, len + 1u);
        write_fn(user_data, 1, text, len);
    }
}
