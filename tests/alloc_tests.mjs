import fs from "node:fs";
import path from "node:path";
import { spawnSync } from "node:child_process";

/** Random calls of every allocation function; each block keeps a pattern that shows when blocks overlap. Ends with 0. */
const STRESS = `
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define SLOTS 1500
static unsigned char *at[SLOTS];
static size_t len[SLOTS];
static unsigned seed = 7u;
static unsigned next(void) { seed = seed * 1103515245u + 12345u; return seed >> 8; }
static size_t some_size(void) {
    unsigned k = next() % 20u;
    return k == 0u ? 0u : k < 15u ? next() % 200u : k < 19u ? next() % 5000u : next() % 150000u;
}
static int holds(int i, size_t n) {
    size_t k;
    for (k = 0; k < n; k++) if (at[i][k] != (unsigned char)(i * 31 + 5)) return 0;
    return 1;
}
static void drop(int i) { free(at[i]); at[i] = NULL; len[i] = 0; }
static int step(void) {
    int i = (int)(next() % SLOTS);
    unsigned kind = next() % 10u;
    size_t n = some_size(), k;
    unsigned char *p;
    if (!holds(i, len[i])) return 1;
    if (kind < 4u) { drop(i); return 0; }
    if (kind < 6u && at[i] != NULL && n > 0u) {
        p = realloc(at[i], n);
        if (p == NULL) return 2;
        at[i] = p;
        if (!holds(i, n < len[i] ? n : len[i])) return 3;
    } else {
        drop(i);
        if (kind == 6u) {
            p = calloc(n, 1u);
            for (k = 0; p != NULL && k < n; k++) if (p[k] != 0u) return 4;
        } else if (kind == 7u) {
            size_t align = (size_t)16u << (next() % 8u);
            p = aligned_alloc(align, n);
            if (((uintptr_t)p & (align - 1u)) != 0u) return 5;
        } else {
            p = malloc(n);
        }
        if (p == NULL) return 6;
        at[i] = p;
    }
    if (((uintptr_t)at[i] & 15u) != 0u) return 7;
    len[i] = n;
    memset(at[i], i * 31 + 5, n);
    return 0;
}
static int refuses(void *p) { int ok = p == NULL && errno == ENOMEM; errno = 0; return ok; }
int main(void) {
    int i, r, round, before;
    void *p, *big;
    for (i = 0; i < 60000; i++) {
        if ((r = step()) != 0) return r;
        if (i % 20000 == 19999) (void)__builtin_wasm_memory_grow(0, 1); /* memory that belongs to somebody else */
    }
    for (i = 0; i < SLOTS; i++) if (!holds(i, len[i])) return 8;
    for (i = 0; i < SLOTS; i++) drop(i);

    /* Freed neighbours join, and the same work again needs no more memory. */
    before = __builtin_wasm_memory_size(0);
    for (round = 0; round < 50; round++) {
        for (i = 0; i < SLOTS; i++) at[i] = malloc(400u);
        for (i = 0; i < SLOTS; i += 2) drop(i);
        for (i = 1; i < SLOTS; i += 2) drop(i);
        p = malloc(SLOTS * 400u);
        if (p == NULL) return 9;
        free(p);
    }
    if (__builtin_wasm_memory_size(0) > before + 1) return 10;

    /* Sizes that cannot exist are refused, and the block given to realloc stays. */
    errno = 0;
    big = malloc(40u);
    memset(big, 9, 40u);
    if (!refuses(malloc((size_t)-1))) return 11;
    if (!refuses(malloc((size_t)-15))) return 12;
    if (!refuses(malloc((size_t)PTRDIFF_MAX + 1u))) return 13;
    if (!refuses(realloc(big, (size_t)-8))) return 14;
    if (!refuses(calloc((size_t)-1 / 2u, 3u))) return 15;
    if (!refuses(aligned_alloc(4096u, (size_t)-4000))) return 16;
    if (((char *)big)[39] != 9) return 17;
    if (aligned_alloc(48u, 48u) != NULL || errno != EINVAL) return 18;
    free(big);
    return 0;
}
`;

/** Makes and frees 200,000 small blocks; this took about a minute when every call walked past the used blocks. */
const MANY = `
#include <stdlib.h>
static void *at[200000];
int main(void) {
    int i;
    for (i = 0; i < 200000; i++) if ((at[i] = malloc((size_t)(i % 60))) == NULL) return 1;
    for (i = 0; i < 200000; i += 2) free(at[i]);
    for (i = 0; i < 200000; i += 2) if ((at[i] = malloc((size_t)(i % 60))) == NULL) return 2;
    for (i = 0; i < 200000; i++) free(at[i]);
    return 0;
}
`;

/** Wrong uses that a -g build has to stop at. */
const WRONG = {
    alloc_double_free: "char *p = malloc(20), *q = malloc(20); free(p); free(p); free(q);",
    alloc_double_free_joined: "char *p = malloc(20), *q = malloc(20), *r = malloc(20); free(p); free(q); free(q); free(r);",
    alloc_inner_free: "char *p = malloc(100); free(p + 16);",
    alloc_realloc_freed: "char *p = malloc(20), *q = malloc(20); free(p); p = realloc(p, 10); free(q);",
};

/** Counts of live blocks and bytes in a -g build. */
const COUNTS = `
#include <stdlib.h>
size_t __wasmicc_heap_live_blocks(void);
size_t __wasmicc_heap_live_bytes(void);
int main(void) {
    size_t blocks = __wasmicc_heap_live_blocks(), bytes = __wasmicc_heap_live_bytes();
    char *a = malloc(30u), *b = aligned_alloc(256u, 64u), *c = realloc(NULL, 100u);
    if (__wasmicc_heap_live_blocks() != blocks + 3u || __wasmicc_heap_live_bytes() < bytes + 194u) return 1;
    c = realloc(c, 5000u);
    if (__wasmicc_heap_live_blocks() != blocks + 3u || __wasmicc_heap_live_bytes() < bytes + 5094u) return 2;
    c = realloc(c, 10u);
    free(a);
    free(b);
    free(c);
    return __wasmicc_heap_live_blocks() != blocks || __wasmicc_heap_live_bytes() != bytes ? 3 : 0;
}
`;

/** Checks the allocator of the C library: contents, alignment, reuse, refused sizes, speed and the checks of -g. */
export function runAllocTests({ WASMICC, OUT_DIR, fail }) {
    const dir = path.join(OUT_DIR, "alloc");
    fs.mkdirSync(dir, { recursive: true });
    /* The packed library is a normal build; with -g its sources are compiled into the program instead. */
    const DEBUG = ["-g", ...["malloc", "string", "misc"].map((n) => path.resolve(`runtime/libc/src/${n}.c`))];
    const run = (name, code, args = []) => {
        const src = path.join(dir, `${name}.c`), out = path.join(dir, `${name}${args[0] ?? ""}.wasm`);
        fs.writeFileSync(src, code, "utf8");
        const c = spawnSync(WASMICC, [...args, src, "--sysroot", path.resolve("build/dist/sysroot"), "-o", out], { encoding: "utf8" });
        if (c.status !== 0) { fail(`${name}: compile failed:\n${c.stderr}`); return null; }
        return spawnSync("node", ["--no-warnings", "platform/host_abi/wasmicc_run.mjs", out], { encoding: "utf8", timeout: 10000 });
    };
    const expectEnd = (name, code, args) => {
        const r = run(name, code, args);
        if (r !== null && r.status !== 0) fail(`${name} ${args[0] ?? ""}: ended with ${r.status ?? r.signal}: ${r.stderr.slice(0, 300)}`);
    };
    for (const args of [[], DEBUG]) {
        expectEnd("alloc_stress", STRESS, args);
        expectEnd("alloc_many", MANY, args);
    }
    expectEnd("alloc_counts", COUNTS, DEBUG);
    for (const [name, body] of Object.entries(WRONG)) {
        const r = run(name, `#include <stdlib.h>\nint main(void) { ${body} return 0; }\n`, DEBUG);
        if (r !== null && !(r.status > 0 && /trap|unreachable/i.test(r.stderr))) fail(`${name}: was not stopped: ${r.status} ${r.stderr.slice(0, 300)}`);
    }
}
