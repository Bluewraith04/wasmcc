import fs from "node:fs";
import path from "node:path";
import { spawnSync } from "node:child_process";

const list = (n, f, sep = "\n") => Array.from({ length: n }, (_, i) => f(i)).join(sep);

/** count loops of all three kinds inside each other; each uses continue once and leaves by break. */
function nestedLoops(count, k = 0) {
    if (k === count) return "n += 1;";
    const body = `if (c${k}++ == 0) continue; ${nestedLoops(count, k + 1)} n = n * 3 + ${k}; if (c${k} > 1) break;`;
    const loop = [`for (;; n += ${k}) { ${body} }`, `while (n | 1) { ${body} }`, `do { ${body} } while (n | 1);`][k % 3];
    return `{ int c${k} = 0; ${loop} }\n`;
}

/** count switches inside each other, with break and default at every level. */
function nestedSwitches(count, k = 0) {
    if (k === count) return "n += v;";
    return `switch (v + ${k}) { case ${k + 5}: n += 1; ${nestedSwitches(count, k + 1)} n = n * 3 + ${k}; break; default: n += ${k} * v; }\n`;
}

const GOTO = "if (v == -12345) goto end;";

/** Programs that go past sizes the compiler once had built in: 512 blocks, 128 labels and cases, 64 loops and arguments, 32 parameters. */
const CASES = {
    limit_labels: `
int run(int v) {
    unsigned n = 0;
    int at = v;
    goto l0;
${list(700, (i) => `l${i}: n = n * 31 + ${i}; if (at & 1) n += 7; at = (at * 5 + 3) & 1023; if (at % 3 == 0 && ${i} < 690) goto l${Math.min(i + 7, 699)};`)}
    return (int)n;
}`,
    limit_goto_cases: `
int run(int v) {
    unsigned n = 0;
    ${GOTO}
    for (int i = -3; i < 1100; i += v) {
        switch (i) {
${list(1000, (i) => `        case ${i}: n = n * 31 + ${i * 7}; ${i % 3 ? "break;" : ""}`)}
        default: n += 5;
        }
    }
end:
    return (int)n;
}`,
    limit_cases: `
int run(int v) {
    unsigned n = 0;
    for (int i = -3; i < 1100; i += v) {
        switch (i) {
${list(1000, (i) => `        case ${i}: n = n * 31 + ${i * 7}; ${i % 3 ? "break;" : ""}`)}
        default: n += 5;
        }
    }
    return (int)n;
}`,
    limit_loops: `int run(int v) { unsigned n = (unsigned)v;\n${nestedLoops(150)}return (int)n; }`,
    limit_goto_loops: `int run(int v) { unsigned n = (unsigned)v;\n${GOTO}\n${nestedLoops(150)}end: return (int)n; }`,
    limit_switches: `int run(int v) { unsigned n = 0;\n${nestedSwitches(100)}return (int)n; }`,
    limit_goto_switches: `int run(int v) { unsigned n = 0;\n${GOTO}\n${nestedSwitches(100)}end: return (int)n; }`,
    limit_variadic: `
#include <stdarg.h>
static int sum(int count, ...) {
    va_list ap;
    unsigned n = 0;
    va_start(ap, count);
    for (int i = 0; i < count; ++i) {
        if (i % 3 == 0) n = n * 31 + (unsigned)va_arg(ap, int);
        else if (i % 3 == 1) n = n * 31 + (unsigned)(va_arg(ap, double) * 2);
        else n = n * 31 + (unsigned)va_arg(ap, long long);
    }
    va_end(ap);
    return (int)n;
}
int run(int v) {
    int (*volatile f)(int, ...) = sum;
    int r = sum(300, ${list(300, (i) => [`v + ${i}`, `v + ${i}.5`, `v + ${i}LL`][i % 3], ", ")});
    return r ^ (f(70, ${list(70, (i) => [`v * ${i}`, `v * ${i}.5`, `v * ${i}LL`][i % 3], ", ")}) >> 3);
}`,
    limit_parameters: `
#include <stdarg.h>
struct pair { int a; double b; };
typedef int (*plain)(${list(100, (i) => ["int", "double", "long long", "float"][i % 4], ", ")});
typedef struct pair (*whole)(${list(40, () => "int", ", ")});
typedef int (*open)(${list(40, () => "int", ", ")}, ...);
static int f(${list(100, (i) => `${["int", "double", "long long", "float"][i % 4]} p${i}`, ", ")}) {
    unsigned n = 0;
    ${list(100, (i) => `n = n * 31 + (unsigned)p${i};`, " ")}
    return (int)n;
}
static struct pair g(${list(40, (i) => `int p${i}`, ", ")}) {
    struct pair r = { 0, 0.5 };
    ${list(40, (i) => `r.a = r.a * 3 + p${i};`, " ")}
    r.b += p39;
    return r;
}
static int h(${list(40, (i) => `int p${i}`, ", ")}, ...) {
    va_list ap;
    int n = ${list(40, (i) => `p${i}`, " + ")};
    va_start(ap, p39);
    n = n * 100 + va_arg(ap, int);
    va_end(ap);
    return n;
}
int run(int v) {
    volatile plain pf = f;
    volatile whole pg = g;
    volatile open ph = h;
    struct pair r = pg(${list(40, (i) => `v + ${i}`, ", ")});
    return pf(${list(100, (i) => `v + ${i}`, ", ")}) ^ r.a ^ (int)(r.b * 4) ^ ph(${list(40, (i) => `v - ${i}`, ", ")}, 77);
}`,
};

async function runEntry(wasmPath) {
    const { instance } = await WebAssembly.instantiate(fs.readFileSync(wasmPath), { env: {} });
    return instance.exports.entry();
}

/** Checks a command line with more files, libraries, folders and macros than the fixed lists once held. */
async function checkLongCommandLine({ WASMICC, OUT_DIR, fail }) {
    const dir = path.join(OUT_DIR, "limit_files");
    fs.mkdirSync(path.join(dir, "last"), { recursive: true });
    const files = Array.from({ length: 200 }, (_, i) => path.join(dir, `f${i}.c`));
    const libs = Array.from({ length: 80 }, (_, i) => path.join(dir, `lib${i}.c`));
    files.forEach((f, i) => fs.writeFileSync(f, `#include "limit_last.h"\nint f${i}(void) { return M${i % 150} + LAST; }\n`));
    libs.forEach((f, i) => fs.writeFileSync(f, `int lib${i}(void) { return ${i}; }\n`));
    fs.writeFileSync(path.join(dir, "last", "limit_last.h"), "#define LAST 1\n");
    const main = path.join(dir, "main.c"), out = path.join(dir, "main.wasm");
    fs.writeFileSync(main, `${list(200, (i) => `int f${i}(void);`)}\n${list(80, (i) => `int lib${i}(void);`)}\n` +
        `__attribute__((export_name("entry"))) int entry(void) { return ${list(200, (i) => `f${i}()`, " + ")} + ${list(80, (i) => `lib${i}()`, " + ")}; }\n`);
    for (const [i, lib] of libs.entries()) {
        const r = spawnSync(WASMICC, ["-c", lib, "-o", path.join(dir, "last", `libpart${i}.o`)], { encoding: "utf8" });
        if (r.status !== 0) { fail(`limit_files: a library file failed: ${r.stderr}`); return; }
    }
    const r = spawnSync(WASMICC, [
        ...list(150, (i) => `-DM${i}=${i}`, " ").split(" "),
        ...list(100, (i) => `-Inone${i}`, " ").split(" "), `-I${path.join(dir, "last")}`,
        ...list(100, (i) => `-Lnone${i}`, " ").split(" "), `-L${path.join(dir, "last")}`,
        ...files, main, ...list(80, (i) => `-lpart${i}`, " ").split(" "), "-o", out,
    ], { encoding: "utf8" });
    if (r.status !== 0) { fail(`limit_files: compile failed:\n${r.stderr.slice(0, 1000)}`); return; }
    let want = 0;
    for (let i = 0; i < 200; i++) want += i % 150 + 1;
    for (let i = 0; i < 80; i++) want += i;
    const got = await runEntry(out);
    if (got !== want) fail(`limit_files: expected ${want}, got ${got}`);
}

/** Checks that large functions and long command lines work, comparing the results with Clang. */
export async function runLimitTests({ WASMICC, WASMICCPP, OUT_DIR, FEATURES, fail }) {
    for (const [name, body] of Object.entries(CASES)) {
        const code = `${body}\n__attribute__((export_name("entry"))) int entry(void) { return run(5) ^ (run(1) >> 5); }\n`;
        const src = path.join(OUT_DIR, `${name}.c`), ref = path.join(OUT_DIR, `${name}_clang.wasm`);
        fs.writeFileSync(src, code, "utf8");
        const c = spawnSync("zig", ["cc", "--target=wasm32-freestanding", "-O1", "-nostdlib", "-fbracket-depth=2000", "-Wl,--no-entry", src, "-o", ref], { encoding: "utf8" });
        if (c.status !== 0) { fail(`${name}: zig cc failed:\n${c.stderr.slice(0, 1000)}`); continue; }
        const want = await runEntry(ref);
        const builds = [["c", WASMICC, []], ["c-g", WASMICC, ["-g"]]];
        if (WASMICCPP) builds.push(["cpp", WASMICCPP, ["-x", "c++"]]);
        for (const [kind, compiler, args] of builds) {
            const out = path.join(OUT_DIR, `${name}_${kind}.wasm`);
            const r = spawnSync(compiler, [...args, src, "-o", out], { encoding: "utf8" });
            if (r.status !== 0) { fail(`${name} (${kind}): compile failed:\n${r.stderr.slice(0, 1000)}`); continue; }
            const v = spawnSync("wasm-tools", ["validate", `--features=${FEATURES}`, out], { encoding: "utf8" });
            if (v.status !== 0) { fail(`${name} (${kind}): wasm-tools validate failed:\n${v.stderr.slice(0, 1000)}`); continue; }
            try {
                const got = await runEntry(out);
                if (got !== want) fail(`${name} (${kind}): expected ${want}, got ${got}`);
            } catch (err) {
                fail(`${name} (${kind}): runtime error: ${err.message}`);
            }
        }
    }
    await checkLongCommandLine({ WASMICC, OUT_DIR, fail });
}
