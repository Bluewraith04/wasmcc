#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>

extern uint8_t __heap_base[];

#define WASM_PAGE_BYTES 65536u
#define ALLOC_ALIGN     16u
#define HEAP_MAGIC      0x5741534Du

/*
 * The heap is made of regions, each a row of blocks that ends with an empty used block.
 * Free blocks are never next to each other. They are kept in lists by size: one list for each
 * multiple of 16 below 512, then one for each doubling of the size.
 */
#define SMALL_LISTS 32u
#define LISTS       64u

typedef struct wasmicc_blk_hdr {
    size_t size; /* payload bytes; 0 only at the end of a region */
    int free;
    struct wasmicc_blk_hdr *prev; /* the block before this one in the region, or NULL */
    uint32_t magic;               /* only set in debug builds */
} wasmicc_blk_hdr;

/* What the payload of a free block holds. */
typedef struct free_links {
    wasmicc_blk_hdr *next;
    wasmicc_blk_hdr *prev;
} free_links;

#define HDR_SIZE ((sizeof(wasmicc_blk_hdr) + (ALLOC_ALIGN - 1u)) & ~(size_t)(ALLOC_ALIGN - 1u))

static wasmicc_blk_hdr *g_lists[LISTS];
static uint32_t g_filled[LISTS / 32u]; /* one bit for each list that is not empty */
static wasmicc_blk_hdr *g_end;         /* the end of the newest region */

#ifdef __WASMICC_DEBUG__
static size_t g_live_blocks;
static size_t g_live_bytes;

/* Traps unless ptr is a block in use. */
static void check_used(const void *ptr)
{
    const wasmicc_blk_hdr *blk;
    if ((uintptr_t)ptr < (uintptr_t)__heap_base + HDR_SIZE ||
        (uintptr_t)ptr >= (uintptr_t)__builtin_wasm_memory_size(0) * WASM_PAGE_BYTES ||
        ((uintptr_t)ptr & (ALLOC_ALIGN - 1u)) != 0u) {
        __builtin_trap();
    }
    blk = (const wasmicc_blk_hdr *)((const uint8_t *)ptr - HDR_SIZE);
    if (blk->magic != HEAP_MAGIC || blk->free != 0) __builtin_trap();
}

#define CHECK_USED(ptr)      check_used(ptr)
#define SET_MAGIC(blk, m)    ((blk)->magic = (m))
#define COUNT_LIVE(blk)      (g_live_blocks++, g_live_bytes += (blk)->size)
#define COUNT_DEAD(blk)      (g_live_blocks--, g_live_bytes -= (blk)->size)
#else
#define CHECK_USED(ptr)      ((void)0)
#define SET_MAGIC(blk, m)    ((void)0)
#define COUNT_LIVE(blk)      ((void)0)
#define COUNT_DEAD(blk)      ((void)0)
#endif

static void *payload_of(wasmicc_blk_hdr *blk)
{
    return (uint8_t *)blk + HDR_SIZE;
}

static wasmicc_blk_hdr *block_of(void *ptr)
{
    return (wasmicc_blk_hdr *)((uint8_t *)ptr - HDR_SIZE);
}

static wasmicc_blk_hdr *next_of(wasmicc_blk_hdr *blk)
{
    return (wasmicc_blk_hdr *)((uint8_t *)blk + HDR_SIZE + blk->size);
}

/* The payload size of a block for size bytes, or 0 when there cannot be one. */
static size_t rounded_size(size_t size)
{
    if (size > (size_t)PTRDIFF_MAX - ALLOC_ALIGN) {
        errno = ENOMEM;
        return 0u;
    }
    return size == 0u ? ALLOC_ALIGN : (size + (ALLOC_ALIGN - 1u)) & ~(size_t)(ALLOC_ALIGN - 1u);
}

static uint32_t list_of(size_t size)
{
    uint32_t list = SMALL_LISTS;
    size /= ALLOC_ALIGN;
    if (size < SMALL_LISTS) return (uint32_t)size;
    while ((size >>= 1) >= SMALL_LISTS) list++;
    return list;
}

/* The first list from the given one on that has a block, or LISTS. */
static uint32_t filled_list(uint32_t list)
{
    uint32_t word = list / 32u, bits;
    if (list >= LISTS) return LISTS;
    bits = g_filled[word] & (0xFFFFFFFFu << (list % 32u));
    while (bits == 0u) {
        if (++word == LISTS / 32u) return LISTS;
        bits = g_filled[word];
    }
    list = word * 32u;
    if ((bits & 0xFFFFu) == 0u) { bits >>= 16; list += 16u; }
    if ((bits & 0xFFu) == 0u) { bits >>= 8; list += 8u; }
    if ((bits & 0xFu) == 0u) { bits >>= 4; list += 4u; }
    if ((bits & 0x3u) == 0u) { bits >>= 2; list += 2u; }
    return list + ((bits & 1u) == 0u ? 1u : 0u);
}

static void add_free(wasmicc_blk_hdr *blk)
{
    uint32_t list = list_of(blk->size);
    free_links *links = (free_links *)payload_of(blk);
    links->prev = NULL;
    links->next = g_lists[list];
    if (links->next != NULL) ((free_links *)payload_of(links->next))->prev = blk;
    g_lists[list] = blk;
    g_filled[list / 32u] |= 1u << (list % 32u);
    blk->free = 1;
}

static void remove_free(wasmicc_blk_hdr *blk)
{
    const free_links *links = (const free_links *)payload_of(blk);
    if (links->next != NULL) ((free_links *)payload_of(links->next))->prev = links->prev;
    if (links->prev != NULL) {
        ((free_links *)payload_of(links->prev))->next = links->next;
    } else {
        uint32_t list = list_of(blk->size);
        g_lists[list] = links->next;
        if (links->next == NULL) g_filled[list / 32u] &= ~(1u << (list % 32u));
    }
    blk->free = 0;
}

/* Makes a used block free, together with free blocks beside it. */
static void release(wasmicc_blk_hdr *blk)
{
    wasmicc_blk_hdr *next = next_of(blk);
    if (next->free) {
        remove_free(next);
        SET_MAGIC(next, 0u);
        blk->size += HDR_SIZE + next->size;
    }
    if (blk->prev != NULL && blk->prev->free) {
        wasmicc_blk_hdr *prev = blk->prev;
        remove_free(prev);
        SET_MAGIC(blk, 0u);
        prev->size += HDR_SIZE + blk->size;
        blk = prev;
    }
    next_of(blk)->prev = blk;
    add_free(blk);
}

/* Gives back what a used block has beyond size bytes, if that is enough for a block. */
static void trim(wasmicc_blk_hdr *blk, size_t size)
{
    wasmicc_blk_hdr *rest;
    if (blk->size < size + HDR_SIZE + ALLOC_ALIGN) return;
    rest = (wasmicc_blk_hdr *)((uint8_t *)blk + HDR_SIZE + size);
    rest->size = blk->size - size - HDR_SIZE;
    rest->free = 0;
    rest->prev = blk;
    SET_MAGIC(rest, HEAP_MAGIC);
    blk->size = size;
    release(rest);
}

/* Adds the memory from start to end to the heap; it continues the newest region when it follows that. */
static void add_memory(uintptr_t start, uintptr_t end)
{
    wasmicc_blk_hdr *blk = g_end;
    if (blk == NULL || (uintptr_t)blk + HDR_SIZE != start) {
        blk = (wasmicc_blk_hdr *)start;
        blk->prev = NULL;
        SET_MAGIC(blk, HEAP_MAGIC);
    }
    blk->size = (size_t)(end - HDR_SIZE - (uintptr_t)blk) - HDR_SIZE;
    blk->free = 0;
    g_end = next_of(blk);
    g_end->size = 0u;
    g_end->free = 0;
    SET_MAGIC(g_end, HEAP_MAGIC);
    release(blk);
}

/* Gets memory for a block of size bytes from the host; 0 when there is none. */
static int grow(size_t size)
{
    size_t pages = (size + 2u * HDR_SIZE + (WASM_PAGE_BYTES - 1u)) / WASM_PAGE_BYTES;
    int before = __builtin_wasm_memory_grow(0, (int)pages);
    if (before < 0) {
        errno = ENOMEM;
        return 0;
    }
    add_memory((uintptr_t)before * WASM_PAGE_BYTES, ((uintptr_t)before + pages) * WASM_PAGE_BYTES);
    return 1;
}

/* Adds the memory that the module starts with. */
static void start_heap(void)
{
    uintptr_t start = ((uintptr_t)__heap_base + (ALLOC_ALIGN - 1u)) & ~(uintptr_t)(ALLOC_ALIGN - 1u);
    uintptr_t end = (uintptr_t)__builtin_wasm_memory_size(0) * WASM_PAGE_BYTES;
    if (end > start && end - start >= 2u * HDR_SIZE + ALLOC_ALIGN) add_memory(start, end);
}

static wasmicc_blk_hdr *find_free(size_t size)
{
    uint32_t list = list_of(size);
    wasmicc_blk_hdr *blk;
    for (blk = g_lists[list]; blk != NULL; blk = ((free_links *)payload_of(blk))->next) {
        if (blk->size >= size) return blk;
    }
    list = filled_list(list + 1u);
    return list < LISTS ? g_lists[list] : NULL; /* every block of a later list is large enough */
}

void *malloc(size_t size)
{
    wasmicc_blk_hdr *blk;
    size = rounded_size(size);
    if (size == 0u) return NULL;
    if (g_end == NULL) start_heap();
    while ((blk = find_free(size)) == NULL) {
        if (!grow(size)) return NULL;
    }
    remove_free(blk);
    trim(blk, size);
    COUNT_LIVE(blk);
    return payload_of(blk);
}

void free(void *ptr)
{
    if (ptr == NULL) return;
    CHECK_USED(ptr);
    COUNT_DEAD(block_of(ptr));
    release(block_of(ptr));
}

void *calloc(size_t nmemb, size_t size)
{
    void *p;
    if (nmemb != 0u && size > (size_t)-1 / nmemb) {
        errno = ENOMEM;
        return NULL;
    }
    size *= nmemb;
    p = malloc(size);
    if (p != NULL) memset(p, 0, size);
    return p;
}

void *realloc(void *ptr, size_t size)
{
    wasmicc_blk_hdr *blk, *next;
    void *moved;
    if (ptr == NULL) return malloc(size);
    if (size == 0u) {
        free(ptr);
        return NULL;
    }
    CHECK_USED(ptr);
    size = rounded_size(size);
    if (size == 0u) return NULL;
    blk = block_of(ptr);
    next = next_of(blk);
    if (blk->size < size && !(next->free && blk->size + HDR_SIZE + next->size >= size)) {
        moved = malloc(size);
        if (moved == NULL) return NULL;
        memcpy(moved, ptr, blk->size);
        free(ptr);
        return moved;
    }
    COUNT_DEAD(blk);
    if (blk->size < size) {
        remove_free(next);
        SET_MAGIC(next, 0u);
        blk->size += HDR_SIZE + next->size;
        next_of(blk)->prev = blk;
    }
    trim(blk, size);
    COUNT_LIVE(blk);
    return ptr;
}

void *aligned_alloc(size_t alignment, size_t size)
{
    wasmicc_blk_hdr *blk, *front;
    uintptr_t at;
    void *p;
    if (alignment <= ALLOC_ALIGN) return malloc(size);
    if ((alignment & (alignment - 1u)) != 0u) {
        errno = EINVAL;
        return NULL;
    }
    size = rounded_size(size);
    if (size == 0u) return NULL;
    if (alignment > (size_t)PTRDIFF_MAX - size) {
        errno = ENOMEM;
        return NULL;
    }
    p = malloc(size + alignment + HDR_SIZE);
    if (p == NULL) return NULL;
    front = block_of(p);
    COUNT_DEAD(front);
    blk = front;
    at = ((uintptr_t)p + (alignment - 1u)) & ~(uintptr_t)(alignment - 1u);
    if (at != (uintptr_t)p) { /* what is before the aligned place becomes a block of its own */
        if (at - (uintptr_t)p < HDR_SIZE + ALLOC_ALIGN) at += alignment;
        blk = block_of((void *)at);
        blk->size = front->size - (size_t)(at - (uintptr_t)p);
        blk->free = 0;
        blk->prev = front;
        SET_MAGIC(blk, HEAP_MAGIC);
        next_of(blk)->prev = blk;
        front->size = (size_t)(at - (uintptr_t)p) - HDR_SIZE;
        release(front);
    }
    trim(blk, size);
    COUNT_LIVE(blk);
    return payload_of(blk);
}

#ifdef __WASMICC_DEBUG__
size_t __wasmicc_heap_live_blocks(void)
{
    return g_live_blocks;
}

size_t __wasmicc_heap_live_bytes(void)
{
    return g_live_bytes;
}
#endif
