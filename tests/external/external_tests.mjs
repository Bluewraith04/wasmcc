// Runs the public GCC and libc++ test suites on wasmicc and wasmicc++ and records every result.
// The suites are not part of the repository: they are cloned into build/conformance/gcc and build/conformance/llvm.
// Usage: node tests/external/external_tests.mjs gcc-c-run|gcc-c-std|gcc-cpp|libcxx [filter]
// With --fill, headers from build/conformance/fill stand in for missing ones, to show what they hide.
// With --failed, only the tests that did not pass in the last full run are run again.
// Writes build/conformance/results/<suite>.json.
import fs from "node:fs";
import path from "node:path";
import { Worker } from "node:worker_threads";
import { COMPILE_JOBS, pool, run } from "../support/pool.mjs";
import { gccCpp, gccCStandard, gccCTorture, libcxx, LIBCXX_DIR, SUITE_DIR } from "./external_suites.mjs";
import { ROOT, WASMICC, WASMICCPP } from "../../scripts/paths.mjs";

const SUITES = { "gcc-c-run": gccCTorture, "gcc-c-std": gccCStandard, "gcc-cpp": gccCpp, libcxx };
const LIMIT_MS = 20000;
const fill = process.argv.includes("--fill");
const onlyFailed = process.argv.includes("--failed");
const [suite, filter] = process.argv.slice(2).filter((a) => !a.startsWith("--"));
if (!SUITES[suite]) {
    console.error(`usage: node tests/external/external_tests.mjs ${Object.keys(SUITES).join("|")} [filter]`);
    process.exit(2);
}
const TMP = path.join(SUITE_DIR, "tmp", suite);
const RESULTS = path.join(SUITE_DIR, "results");
const SHIM = path.join(ROOT, "tests", "fixtures", "libcxx_shim");
const SYSROOT = path.join(ROOT, "build", "dist", "sysroot");
fs.mkdirSync(TMP, { recursive: true });
fs.mkdirSync(RESULTS, { recursive: true });

const idle = [];

/** Starts a worker whose answers go to its current `finish`. */
function newWorker() {
    const w = new Worker(new URL("./external_worker.mjs", import.meta.url));
    w.on("message", (r) => w.finish(r, true));
    w.on("error", (e) => w.finish({ rc: null, err: `worker: ${e.message}` }, false));
    return w;
}

/** Runs a program in a reused worker; a program that takes too long loses its worker. */
function execute(wasm) {
    const w = idle.pop() ?? newWorker();
    return new Promise((resolve) => {
        w.finish = (r, keep) => {
            clearTimeout(timer);
            w.finish = () => {};
            if (keep) idle.push(w);
            else w.terminate();
            resolve(r);
        };
        const timer = setTimeout(() => w.finish({ rc: null, err: "timed out" }, false), LIMIT_MS);
        w.postMessage(wasm);
    });
}

/** Lists the compiler's error lines as {line, text, main}. */
function errorsOf(text, file) {
    return [...text.matchAll(/^(.*?):(\d+):\d+: (?:fatal )?error: (.*)$/gm)]
        .map((m) => ({ line: Number(m[2]), text: m[3].trim(), main: path.basename(m[1]) === path.basename(file) }));
}

/** Builds and runs one test. */
async function check(t, i) {
    if (t.skip) return { ...t, result: "skip" };
    const out = path.join(TMP, `${i}.wasm`);
    const isCpp = t.lang === "cpp";
    const args = [t.file, ...t.extra, ...t.args, "--sysroot", SYSROOT];
    if (fill && isCpp) args.push("-I", path.join(SUITE_DIR, "fill"));
    if (t.suite === "libcxx") args.push("-I", path.join(LIBCXX_DIR, "support"), "-I", SHIM, "-DTEST_HAS_NO_INT128");
    if (!isCpp && t.std) args.push(`-std=${t.std.replace("iso9899:1999", "c99").replace("iso9899:2011", "c11").replace("iso9899:2017", "c17").replace("iso9899:1990", "c90")}`);
    if (t.kind === "run" || t.kind === "link") args.push(...(isCpp ? ["-lstl_rt"] : []), "-lc");
    else args.push("-c");
    if (!isCpp) args.push("-Wl,-z,stack-size=8388608"); // GCC's programs expect the usual 8 MB
    args.push("-o", out);
    const c = await run(isCpp ? WASMICCPP : WASMICC, args, { timeout: LIMIT_MS });
    const res = { ...t };
    try {
        if (c.status === null || c.status < 0 || c.status > 2) return { ...res, result: "crash", detail: `compiler ended with ${c.status}: ${c.stderr.slice(-200)}` };
        const errors = errorsOf(c.stderr, t.file);
        if (t.kind === "reject") {
            if (c.status === 0) return { ...res, result: "fail", stage: "accepted", detail: "accepted a wrong program" };
            const right = errors.some((e) => e.main && t.errors.includes(e.line));
            return { ...res, result: right ? "pass" : "fail", stage: "other error", detail: errors[0]?.text ?? c.stderr.slice(0, 300) };
        }
        if (c.status !== 0) return { ...res, result: "fail", stage: "compile", detail: errors[0]?.text ?? c.stderr.slice(0, 300), all: errors.slice(0, 12) };
        if (t.kind !== "run") return { ...res, result: "pass" };
        const r = await execute(out);
        const ok = r.rc === 0;
        return { ...res, result: ok ? "pass" : "fail", stage: "run", detail: ok ? undefined : `rc ${r.rc} ${r.err}`.trim().slice(0, 400) };
    } finally {
        fs.rmSync(out, { force: true });
    }
}

const tests = SUITES[suite]().filter((t) => !filter || t.id.includes(filter));
const t0 = Date.now();
const passed = new Map(onlyFailed ? JSON.parse(fs.readFileSync(path.join(RESULTS, `${suite}.json`), "utf8")).filter((r) => r.result === "pass").map((r) => [r.id, r]) : []);
const rows = await pool(tests, COMPILE_JOBS, (t, i) => passed.get(t.id) ?? check(t, i));
for (const w of idle) w.terminate();
if (!filter) fs.writeFileSync(path.join(RESULTS, `${suite}${fill ? "-fill" : ""}.json`), JSON.stringify(rows));

/** Counts rows by the value of fn. */
const count = (list, fn) => Object.entries(list.reduce((a, r) => { const k = fn(r); a[k] = (a[k] || 0) + 1; return a; }, {})).sort((a, b) => b[1] - a[1]);
console.log(`${suite}: ${rows.length} tests, ${((Date.now() - t0) / 1000).toFixed(0)} s`);
for (const kind of ["run", "compile", "link", "reject"]) {
    const list = rows.filter((r) => r.kind === kind && r.result !== "skip");
    if (list.length) console.log(`  ${kind}: ${list.filter((r) => r.result === "pass").length} of ${list.length} pass (${count(list, (r) => (r.result === "fail" ? `fail ${r.stage}` : r.result)).map(([k, n]) => `${k} ${n}`).join(", ")})`);
}
for (const [why, n] of count(rows.filter((r) => r.skip), (r) => r.skip)) console.log(`  skipped ${n}: ${why}`);
if (filter) for (const r of rows.filter((x) => x.result === "fail" || x.result === "crash").slice(0, 40)) console.log(`  ${r.result} ${r.id}: ${r.detail}`);
