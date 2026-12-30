// Asks Clang which GCC tests are strict standard C or C++, so GCC-only behaviour can be told apart.
// Usage: node tests/external/external_reference.mjs gcc-c-run|gcc-c-std|gcc-cpp
// Writes build/conformance/results/<suite>.clang.json: test id -> true when Clang agrees with GCC.
import fs from "node:fs";
import path from "node:path";
import { pool, run } from "../support/pool.mjs";
import { SUITE_DIR } from "./external_suites.mjs";

const JOBS = 4;
const suite = process.argv[2];
const dir = path.join(SUITE_DIR, "results");
const rows = JSON.parse(fs.readFileSync(path.join(dir, `${suite}.json`), "utf8")).filter((r) => !r.skip);

/** Header folders and macros that zig gives Clang for one language. */
async function targetArgs(cpp) {
    const probe = path.join(SUITE_DIR, cpp ? "probe.cpp" : "probe.c");
    fs.writeFileSync(probe, `int main(void) { return 0; } // ${Date.now()}\n`);
    const r = await run("zig", [cpp ? "c++" : "cc", "-target", "wasm32-wasi", "-c", probe, "-o", `${probe}.o`, "-v"]);
    const line = r.stderr.split("\n").find((l) => l.includes("-cc1") && l.includes("-isystem"));
    if (!line) throw new Error(`cannot read zig's Clang options: ${r.stderr.slice(0, 300)}`);
    const words = (line.match(/"(?:\\.|[^"\\])*"|\S+/g) || []).map((w) => (w[0] === "\"" ? JSON.parse(w) : w));
    return words.flatMap((w, i) => (w === "-isystem" || w === "-D" ? [w, words[i + 1]] : []));
}

const TARGET = { c: await targetArgs(false), cpp: await targetArgs(true) };

/** True when Clang accepts a correct program under strict rules, or rejects a wrong one. */
async function agrees(t) {
    const cpp = t.lang === "cpp";
    const args = ["clang", "--target=wasm32-wasi", "-nostdinc", ...TARGET[t.lang], "-fsyntax-only", "-pedantic-errors"];
    args.push(...(cpp ? ["-std=c++17", "-fno-exceptions", "-fno-rtti", "-x", "c++"] : [`-std=${/^(iso9899|c)/.test(t.std ?? "") ? t.std : "c17"}`]));
    const c = await run("zig", [...args, ...t.args.filter((a) => /^-D/.test(a)), t.file], { timeout: 60000 });
    return t.kind === "reject" ? c.status !== 0 : c.status === 0;
}

const t0 = Date.now();
const answers = await pool(rows, JOBS, agrees);
fs.writeFileSync(path.join(dir, `${suite}.clang.json`), JSON.stringify(Object.fromEntries(rows.map((r, i) => [r.id, answers[i]]))));
console.log(`${suite}: Clang agrees on ${answers.filter(Boolean).length} of ${rows.length}, ${((Date.now() - t0) / 1000).toFixed(0)} s`);
