// Checks that C compilation is unchanged: compiles every C program the tests use (plus libc, the
// compiler's own sources and stb_image.h), with and without -g, and compares a hash of each output
// object and of the compiler's messages with a saved baseline. Also checks that wasmicc++ compiles
// every .c file to exactly the same bytes as wasmicc.
//
// Usage: node scripts/check_c_identical.mjs --save   record the baseline (run on a known-good tree)
//        node scripts/check_c_identical.mjs          compare with the baseline
// The baseline lives in build/c_identity/baseline.json.
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import crypto from "node:crypto";
import { spawn } from "node:child_process";
import { ROOT, WASMICC, WASMICCPP } from "./paths.mjs";
import { C_BASIC_PROGRAMS } from "../tests/compiler/c_programs_basic.mjs";
import { C_EXTENDED_PROGRAMS } from "../tests/compiler/c_programs_extended.mjs";
import { C_FEATURES } from "../tests/features/corpus/feature_corpus_c.mjs";
import { GCC_TORTURE_SUBSET } from "../tests/compiler/conformance_tests.mjs";

const OUT = path.join(ROOT, "build", "c_identity");
const BASELINE = path.join(OUT, "baseline.json");
const save = process.argv.includes("--save");
const INC = [
    "-I", path.join(ROOT, "runtime", "libc", "include"),
    "-I", path.join(ROOT, "runtime", "env"),
    "-I", path.join(ROOT, "runtime", "simd"),
    "-I", path.join(ROOT, "runtime", "gpu"),
    "-I", path.join(ROOT, "runtime", "webgpu"),
];

const sha = (b) => crypto.createHash("sha256").update(b).digest("hex").slice(0, 16);
const cFilesIn = (dir) => fs.readdirSync(dir).filter((f) => f.endsWith(".c")).sort().map((f) => path.join(dir, f));
const cFilesUnder = (dir) => fs.readdirSync(dir, { withFileTypes: true }).flatMap((e) =>
    e.isDirectory() ? cFilesUnder(path.join(dir, e.name)) : e.name.endsWith(".c") ? [path.join(dir, e.name)] : []).sort();

/** Every program to compile: { key, src, args }. Sources written from strings go under build/c_identity/src. */
function collectJobs() {
    const jobs = [];
    const srcDir = path.join(OUT, "src");
    const writeSrc = (key, code, files = {}) => {
        const dir = path.join(srcDir, key.replace(/[^A-Za-z0-9_.-]/g, "_"));
        fs.mkdirSync(dir, { recursive: true });
        for (const [name, text] of Object.entries(files)) {
            fs.mkdirSync(path.dirname(path.join(dir, name)), { recursive: true });
            fs.writeFileSync(path.join(dir, name), text);
        }
        const file = path.join(dir, "main.c");
        fs.writeFileSync(file, code);
        return { file, dir };
    };
    for (const tc of [...C_BASIC_PROGRAMS, ...C_EXTENDED_PROGRAMS]) jobs.push({ key: `corpus/${tc.name}`, src: writeSrc(`corpus_${tc.name}`, tc.code).file, args: [] });
    for (const tc of GCC_TORTURE_SUBSET) jobs.push({ key: `torture/${tc.name}`, src: writeSrc(`torture_${tc.name}`, tc.code).file, args: [] });
    for (const tc of C_FEATURES) {
        if (!tc.code || tc.lang === "cpp") continue;
        const { file, dir } = writeSrc(`feature_${tc.id}`, tc.code, tc.files || {});
        jobs.push({ key: `feature/${tc.id}`, src: file, args: [`-std=${tc.std || "c17"}`, "-I", dir, ...(tc.args || []).filter((a) => !a.startsWith("-l"))] });
    }
    for (const f of cFilesIn(path.join(ROOT, "tests", "fixtures", "c-testsuite", "tests", "single-exec"))) {
        jobs.push({ key: `c-testsuite/${path.basename(f, ".c")}`, src: f, args: [] });
    }
    for (const f of cFilesIn(path.join(ROOT, "runtime", "libc", "src"))) jobs.push({ key: `libc/${path.basename(f, ".c")}`, src: f, args: [] });
    for (const f of [path.join(ROOT, "runtime", "webgpu", "webgpu.c")]) jobs.push({ key: "runtime/webgpu", src: f, args: [] });
    // The compiler's own sources are a large test input, but refactoring changes them. They are copied
    // when the baseline is saved, and that copy is compiled every time.
    const snap = path.join(OUT, "self_snapshot");
    if (save || !fs.existsSync(snap)) {
        fs.rmSync(snap, { recursive: true, force: true });
        for (const dir of ["core", path.join("lang", "c")]) fs.cpSync(path.join(ROOT, dir), path.join(snap, dir), { recursive: true });
        fs.cpSync(path.join(ROOT, "tests", "compiler", "selfhost_entry.c"), path.join(snap, "tests", "selfhost_entry.c"));
    }
    const selfInc = ["-I", path.join(snap, "core"), "-I", path.join(snap, "lang", "c")];
    for (const f of [...cFilesUnder(path.join(snap, "core")), ...cFilesUnder(path.join(snap, "lang", "c")), path.join(snap, "tests", "selfhost_entry.c")]) {
        jobs.push({ key: `self/${path.relative(snap, f).replace(/\\/g, "/")}`, src: f, args: selfInc });
    }
    const stb = writeSrc("stb", '#define STB_IMAGE_IMPLEMENTATION\n#include "stb_image.h"\nint main(void) { return 0; }\n');
    jobs.push({ key: "stb/stb_image", src: stb.file, args: ["-I", path.join(ROOT, "tests", "fixtures")] });
    // Each program with and without -g (debug info and safety checks take a different lowering path).
    return jobs.flatMap((j) => [{ ...j, variant: "" }, { ...j, key: `${j.key} -g`, variant: "-g" }]);
}

function compile(compiler, job, outFile) {
    return new Promise((resolve) => {
        const args = ["-c", ...INC, ...job.args, ...(job.variant ? [job.variant] : []), job.src, "-o", outFile];
        fs.rmSync(outFile, { force: true });
        const child = spawn(compiler, args, { cwd: path.dirname(job.src) });
        const err = [];
        child.stderr.on("data", (d) => err.push(d));
        child.stdout.on("data", (d) => err.push(d));
        child.on("close", (status) => {
            const bytes = fs.existsSync(outFile) ? fs.readFileSync(outFile) : null;
            resolve({ status, out: bytes ? sha(bytes) : "-", msg: sha(Buffer.concat(err).toString().replace(/\r\n/g, "\n")) });
        });
    });
}

async function runAll(jobs) {
    const results = {};
    const mismatchCpp = [];
    const objDir = path.join(OUT, "obj");
    fs.mkdirSync(objDir, { recursive: true });
    let next = 0;
    const worker = async (w) => {
        while (next < jobs.length) {
            const job = jobs[next++];
            const base = path.join(objDir, `w${w}`);
            const r = await compile(WASMICC, job, `${base}.o`);
            results[job.key] = `${r.status} ${r.out} ${r.msg}`;
            const rpp = await compile(WASMICCPP, job, `${base}_pp.o`);
            if (rpp.out !== r.out || rpp.status !== r.status) mismatchCpp.push(job.key);
        }
    };
    await Promise.all(Array.from({ length: Math.max(2, os.cpus().length) }, (_, w) => worker(w)));
    return { results, mismatchCpp };
}


for (const bin of [WASMICC, WASMICCPP]) {
    if (!fs.existsSync(bin)) { console.error(`[c-identity] missing ${bin}; build with xmake first`); process.exit(2); }
}
fs.mkdirSync(OUT, { recursive: true });
const jobs = collectJobs();
const t0 = Date.now();
const { results, mismatchCpp } = await runAll(jobs);
const secs = ((Date.now() - t0) / 1000).toFixed(1);
let failed = mismatchCpp.length > 0;
for (const k of mismatchCpp.sort()) console.error(`[c-identity] wasmicc++ differs from wasmicc: ${k}`);

if (save) {
    const sorted = Object.fromEntries(Object.entries(results).sort(([a], [b]) => a.localeCompare(b)));
    fs.writeFileSync(BASELINE, JSON.stringify(sorted, null, 1));
    console.log(`[c-identity] saved baseline: ${jobs.length} compiles in ${secs} s -> ${path.relative(ROOT, BASELINE)}`);
} else {
    if (!fs.existsSync(BASELINE)) { console.error("[c-identity] no baseline; run with --save on a known-good tree first"); process.exit(2); }
    const base = JSON.parse(fs.readFileSync(BASELINE, "utf8"));
    const changed = Object.keys(base).filter((k) => base[k] !== results[k]).sort();
    const added = Object.keys(results).filter((k) => !(k in base)).sort();
    for (const k of changed) console.error(`[c-identity] changed: ${k}  (${base[k]} -> ${results[k] ?? "missing"})`);
    for (const k of added) console.error(`[c-identity] not in baseline: ${k}`);
    if (changed.length || added.length) failed = true;
    console.log(`[c-identity] ${jobs.length} compiles in ${secs} s: ${changed.length} changed, ${added.length} new, ${mismatchCpp.length} wasmicc++ mismatches`);
}
if (failed) { console.error("[c-identity] FAILED"); process.exit(1); }
if (!save) console.log("[c-identity] ALL IDENTICAL");
