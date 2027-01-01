#ifndef WASMCC_ARENA_H
#define WASMCC_ARENA_H

#include <stddef.h>

typedef struct wasmcc_arena_block {
    struct wasmcc_arena_block *next;
    size_t cap;
    size_t used;
    unsigned char data[];
} wasmcc_arena_block;

typedef struct wasmcc_arena {
    wasmcc_arena_block *head;
    wasmcc_arena_block *current;
    size_t default_block_size;
} wasmcc_arena;

/* Sets what the host does when memory is out; stop must not return. Without it, wasmcc_arena_alloc gives NULL. */
void wasmcc_arena_when_full(void (*stop)(void));
void wasmcc_arena_init(wasmcc_arena *arena, size_t block_size);
void *wasmcc_arena_alloc(wasmcc_arena *arena, size_t size);
void *wasmcc_arena_calloc(wasmcc_arena *arena, size_t count, size_t size);
char *wasmcc_arena_strndup(wasmcc_arena *arena, const char *s, size_t len);
/* The list with room for one more item: itself, or a copy of twice the size; NULL when memory is out. */
void *wasmcc_arena_grow(wasmcc_arena *arena, void *items, size_t count, size_t *cap, size_t item_size, size_t first_cap);
void wasmcc_arena_reset(wasmcc_arena *arena);
void wasmcc_arena_destroy(wasmcc_arena *arena);

#endif /* WASMCC_ARENA_H */
