#ifndef WASMICC_ARENA_H
#define WASMICC_ARENA_H

#include <stddef.h>

typedef struct wasmicc_arena_block {
    struct wasmicc_arena_block *next;
    size_t cap;
    size_t used;
    unsigned char data[];
} wasmicc_arena_block;

typedef struct wasmicc_arena {
    wasmicc_arena_block *head;
    wasmicc_arena_block *current;
    size_t default_block_size;
} wasmicc_arena;

/* Sets what the host does when memory is out; stop must not return. Without it, wasmicc_arena_alloc gives NULL. */
void wasmicc_arena_when_full(void (*stop)(void));
void wasmicc_arena_init(wasmicc_arena *arena, size_t block_size);
void *wasmicc_arena_alloc(wasmicc_arena *arena, size_t size);
void *wasmicc_arena_calloc(wasmicc_arena *arena, size_t count, size_t size);
char *wasmicc_arena_strndup(wasmicc_arena *arena, const char *s, size_t len);
/* The list with room for one more item: itself, or a copy of twice the size; NULL when memory is out. */
void *wasmicc_arena_grow(wasmicc_arena *arena, void *items, size_t count, size_t *cap, size_t item_size, size_t first_cap);
void wasmicc_arena_reset(wasmicc_arena *arena);
void wasmicc_arena_destroy(wasmicc_arena *arena);

#endif /* WASMICC_ARENA_H */
