// Finds the tests of the public suites (GCC, libc++) that apply to wasmicc, from each suite's own annotations.
// A test that does not apply gets a `skip` reason; nothing is skipped because wasmicc fails it.
import fs from "node:fs";
import path from "node:path";
import { ROOT } from "../../scripts/paths.mjs";

export const SUITE_DIR = path.join(ROOT, "build", "conformance");
export const GCC_DIR = path.join(SUITE_DIR, "gcc", "gcc", "testsuite");
export const LIBCXX_DIR = path.join(SUITE_DIR, "llvm", "libcxx", "test");

/** GCC C++ folders that test the C++ language rather than GCC's own options, extensions or debug output. */
const GXX_DIRS = ["cpp0x", "cpp1y", "cpp1z", "conversion", "expr", "inherit", "init", "lookup", "overload", "parse",
    "template", "tc1", "DRs", "special", "delayedfold", "other", "torture", "opt", "tls"];

/** Lists every file below dir, sorted. */
function walk(dir) {
    return fs.readdirSync(dir, { recursive: true, withFileTypes: true })
        .filter((e) => e.isFile())
        .map((e) => path.join(e.parentPath, e.name))
        .sort();
}

// ---- GCC (DejaGnu) ----

const TRUE_TARGETS = new Set(["int32plus", "int32", "size20plus", "size24plus", "size32plus", "ilp32", "double64", "double64plus",
    "stdint_types", "c99_runtime", "wchar", "inf", "cxa_atexit", "hostedlib", "indirect_jumps", "label_values", "untyped_assembly",
    "trampolines", "return_address", "tls", "tls_runtime", "tls_native", "alloca", "fileio", "unwrapped", "nonpic", "non_bionic",
    "ptr32plus", "ptr_eq_long", "large_double", "longlong64", "long_neq_int", "sync_int_long", "sync_char_short", "native",
    "run_expensive_tests", "store_merge", "int128", "c", "c++", "string_merging", "named_sections", "keeps_null_pointer_checks",
    "float32", "float64", "c99_stdio", "ieee"]);
const FALSE_TARGETS = new Set(["exceptions_enabled", "concepts", "implicit_constexpr", "lp64", "llp64", "int16", "short_eq_int",
    "ptr_eq_short", "has_q_floating_suffix", "has_w_floating_suffix", "msp430_small", "msp430_large", "pthread", "lto", "fpic",
    "shared", "dfp", "dfprt", "fopenmp", "fopenacc", "speculation_barrier_defined", "freestanding", "newlib_nano_io", "mmap",
    "short_enums", "default_packed", "lto_incremental", "strub", "vxworks_kernel", "contracts", "gas", "coroutines", "signal",
    "nvptx_softstack", "newlib", "uclibc", "avr_tiny", "keeps_null_pointer_checks_no", "nonlocal_goto_no"]);

/** Evaluates one word of a target selector; null when it is not known. */
function targetWord(w, std) {
    if (w === "*-*-*" || TRUE_TARGETS.has(w)) return true;
    if (FALSE_TARGETS.has(w)) return false;
    const m = /^c\+\+(\w\w)(_only|_down)?$/.exec(w);
    if (m) {
        const years = { 98: 3, "03": 3, 11: 11, 14: 14, "1z": 17, 17: 17, "2a": 20, 20: 20, 23: 23, 26: 26 };
        const v = years[m[1]];
        if (!v || !std) return null;
        return m[2] === "_only" ? std === v : m[2] === "_down" ? std <= v : std >= v;
    }
    if (/^[\w*?.\[\]+]+-[\w*?.\[\]+-]+$/.test(w)) return /^wasm/.test(w);
    if (/^(vect|arm|aarch64|sse|avx|x86|ppc|powerpc|mips|riscv|s390|ia32|mma|bmi|fma)/.test(w)) return false;
    return null;
}

/** Evaluates a DejaGnu selector such as `{ c++11 && { ! c++17 } }`; null when a word is not known. */
function selector(text, std) {
    const toks = text.match(/\{|\}|&&|\|\||!|[^\s{}!]+/g) || [];
    let i = 0;
    let unknown = false;
    const unary = () => {
        if (toks[i] === "!") { i++; return !unary(); }
        if (toks[i] === "{") {
            i++;
            const v = or();
            if (toks[i] === "}") i++;
            return v;
        }
        const v = targetWord(toks[i++] ?? "", std);
        if (v === null) unknown = true;
        return !!v;
    };
    const and = () => {
        let v = unary();
        while (toks[i] === "&&") { i++; const r = unary(); v = v && r; }
        return v;
    };
    // Words next to each other mean "any of these".
    const or = () => {
        let v = and();
        while (i < toks.length && toks[i] !== "}") {
            if (toks[i] === "||") i++;
            const r = and();
            v = v || r;
        }
        return v;
    };
    const v = or();
    return unknown ? null : v;
}

/** Returns the balanced `{ ... }` starting at pos, without the outer braces. */
function braces(text, pos) {
    let depth = 0;
    let quoted = false;
    for (let i = pos; i < text.length; i++) {
        if (text[i] === "\\") { i++; continue; }
        if (text[i] === "\"") quoted = !quoted;
        if (quoted) continue;
        if (text[i] === "{") depth++;
        if (text[i] === "}" && --depth === 0) return text.slice(pos + 1, i);
    }
    return null;
}

/** Splits a directive into its words, quoted strings and `{}` groups. */
function dgArgs(text) {
    const out = [];
    for (let i = 0; i < text.length;) {
        if (/\s/.test(text[i])) { i++; continue; }
        if (text[i] === "{") {
            const b = braces(text, i);
            if (b === null) return out;
            out.push({ sel: b.trim() });
            i += b.length + 2;
        } else if (text[i] === "\"") {
            let j = i + 1;
            while (j < text.length && text[j] !== "\"") j += text[j] === "\\" ? 2 : 1;
            out.push({ str: text.slice(i + 1, j) });
            i = j + 1;
        } else {
            const m = /^[^\s{}]+/.exec(text.slice(i));
            if (!m) { i++; continue; }
            out.push({ str: m[0] });
            i += m[0].length;
        }
    }
    return out;
}

/** Lists the `{ dg-... }` directives of a source with their line numbers. */
function directives(src) {
    const list = [];
    src.split("\n").forEach((line, n) => {
        for (const m of line.matchAll(/\{\s*(dg-[a-z-]+)/g)) {
            const body = braces(line, m.index);
            // Like DejaGnu, ignore a directive without a space before its closing brace.
            if (body !== null && /\s$/.test(body)) list.push({ name: m[1], args: dgArgs(body.trim().slice(m[1].length)), line: n + 1 });
        }
    });
    return list;
}

/** Removes comments and string literals. */
const codeOnly = (src) => src
    .replace(/\/\*[\s\S]*?\*\/|\/\/[^\n]*|"(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])*'/g, (m) => (m[0] === "/" ? " " : "\"\""));

/** Says whether an option only asks for optimization, warnings or checks and so cannot change a correct program. */
const harmless = (o) => /^-(O|W|w$|g|pedantic|ansi$|U|D|I|c$)/.test(o)
    || /^-f(no-)?(tree-|ipa-|early-inl|inline|dce|dse|gcse|ivopts|unroll|peel|tracer|sched|selective|reorder|guess|omit-frame|strict-aliasing|strict-overflow|delete-null|cse|crossjump|if-conv|split|web|rename|expensive|caller|combine|forward|thread|move-loop|modulo|branch|optimize|partial|predictive|prefetch|stack-protector|checking|compare-debug|show-column|track-macro|keep-inline|gnu89-inline|section|function-sections|data-sections|toplevel|unit-at|devirt|lifetime-dse|vect|slp|cprop|code-hoist|store-merging|isolate|hoist|align|abi-version|abi-compat|exceptions|asynchronous|message-length|diagnostics|elide-type|const|math-errno|signed-char|wrapv)/.test(o)
        && !/^-f(exceptions|no-signed-char)$/.test(o)
    || o === "-fno-rtti";

/** Reads one GCC test; `lang` is "c" or "cpp". */
function gccTest(suite, file, lang, fallbackAction) {
    const src = fs.readFileSync(file, "latin1");
    const t = { suite, id: path.relative(GCC_DIR, file).replaceAll("\\", "/"), file, lang, args: [], extra: [], kind: fallbackAction, errors: [], skip: null };
    const skip = (why) => { t.skip ??= why; };
    const dgs = directives(src);
    const isCpp = lang === "cpp";
    let std = isCpp ? 17 : 0;
    let opts = [];
    for (const d of dgs) {
        if (d.name !== "dg-options" && d.name !== "dg-additional-options") continue;
        const sel = d.args.find((a) => a.sel !== undefined && /^target/.test(a.sel));
        if (sel && selector(sel.sel.replace(/^target/, ""), std) !== true) continue;
        const words = (d.args[0]?.str ?? d.args[0]?.sel ?? "").split(/\s+/).filter(Boolean);
        opts = d.name === "dg-options" ? [...words, ...opts.filter((o) => o.extra)] : [...opts, ...words];
    }
    for (const o of opts) {
        if (/^-std=/.test(o)) {
            const v = o.slice(5);
            if (isCpp) { if (!/^(c|gnu)\+\+(17|1z)$/.test(v)) skip("written for another C++ standard"); } else t.std = v;
        } else if (!harmless(o)) skip("needs a GCC-only option");
        else if (/^-[DU]/.test(o)) t.args.push(o);
    }
    for (const d of dgs) {
        const sels = d.args.filter((a) => a.sel !== undefined).map((a) => a.sel);
        if (d.name === "dg-do") {
            const action = d.args[0]?.str;
            const target = sels.find((s) => /^target/.test(s));
            if (target) {
                const v = selector(target.replace(/^target/, ""), std);
                if (v === null) skip("needs a target feature the runner does not know");
                else if (!v) skip(/c\+\+/.test(target) ? "written for another C++ standard" : "written for another target");
            }
            t.kind = action === "run" ? "run" : action === "compile" || action === "assemble" ? "compile" : action === "link" ? "link" : null;
            if (!t.kind) skip("checks preprocessor output only");
        } else if (d.name === "dg-require-effective-target") {
            const v = selector(d.args[0]?.str ?? d.args[0]?.sel ?? "", std);
            if (v !== true) skip(d.args[0]?.str === "exceptions_enabled" ? "needs exceptions" : "written for another target");
        } else if (/^dg-require-(profiling|ifunc|dll|linker-plugin|iconv|fork|mkfifo|gc-sections)/.test(d.name)) {
            skip("written for another target");
        } else if (d.name === "dg-skip-if" && sels[0] !== undefined) {
            if (selector(sels[0], std) === true) skip("written for another target");
        } else if (d.name === "dg-additional-sources") {
            for (const s of (d.args[0]?.str ?? "").split(/\s+/).filter(Boolean)) t.extra.push(path.join(path.dirname(file), s));
        } else if (d.name === "dg-shouldfail") {
            skip("expects a GCC run-time check to stop it");
        } else if (d.name === "dg-error") {
            const target = sels.find((s) => /target/.test(s));
            const on = target ? selector(target.replace(/^.*target/, "").replace(/xfail.*$/, ""), std) : true;
            if (on === null) skip("needs a target feature the runner does not know");
            const at = d.args[3]?.str;
            const line = at === undefined || at === "." ? d.line : /^[.]?[-+]\d+$/.test(at) ? d.line + Number(at.replace(".", "")) : /^\d+$/.test(at) ? Number(at) : 0;
            if (on) t.errors.push(line);
        }
    }
    const code = codeOnly(src);
    if (isCpp) {
        if (/\b(try|catch|throw)\b(?!\s*\(\s*\))/.test(code)) skip("needs exceptions");
        if (/\b(typeid|dynamic_cast)\b/.test(code)) skip("needs RTTI");
    }
    if (/\b(asm|__asm|__asm__)\b/.test(code)) skip("uses inline assembly");
    if (/^\s*#\s*include\s*[<"][^>"]*(mm|arm_\w+|altivec)\.h/m.test(src)) skip("written for another target");
    if (t.errors.length) t.kind = "reject";
    else if (t.kind === "compile" && /_[1-9]\.C$/.test(file) && fs.existsSync(file.replace(/_[1-9]\.C$/, "_0.C"))) skip("part of another test");
    return t;
}

/** The GCC C execution tests. */
export function gccCTorture() {
    const dir = path.join(GCC_DIR, "gcc.c-torture", "execute");
    const top = fs.readdirSync(dir).filter((f) => f.endsWith(".c")).sort().map((f) => path.join(dir, f));
    const ieee = walk(path.join(dir, "ieee")).filter((f) => f.endsWith(".c"));
    return [...top, ...ieee].map((f) => gccTest("gcc-c-run", f, "c", "run"));
}

/** The GCC tests named after a clause or feature of C99, C11 or C17. */
export function gccCStandard() {
    const dir = path.join(GCC_DIR, "gcc.dg");
    return fs.readdirSync(dir).filter((f) => /^c(99|11|17)-.*\.c$/.test(f)).sort()
        .map((f) => gccTest("gcc-c-std", path.join(dir, f), "c", "compile"));
}

/** The GCC C++ language tests. */
export function gccCpp() {
    return GXX_DIRS.flatMap((d) => walk(path.join(GCC_DIR, "g++.dg", d)))
        .filter((f) => f.endsWith(".C"))
        .map((f) => gccTest("gcc-cpp", f, "cpp", "compile"));
}

// ---- libc++ (lit) ----

/** What a C++17 build without exceptions, RTTI, threads and files has, in the names libc++'s own runner uses. */
const LIT_FEATURES = new Set(["c++17", "std-at-least-c++03", "std-at-least-c++11", "std-at-least-c++14", "std-at-least-c++17",
    "no-exceptions", "no-rtti", "no-threads", "no-filesystem", "no-tzdb", "libcpp-has-no-experimental-tzdb",
    "libcpp-has-no-experimental-syncstream", "libcpp-has-no-incomplete-pstl", "long_tests", "target=wasm32-unknown-unknown"]);

/** Evaluates a lit condition such as `c++03 || (c++11 && !windows)`. */
function litExpr(text) {
    const toks = text.match(/&&|\|\||!|\(|\)|(?:\{\{.*?\}\}|[^\s()&|!{}]|\{(?!\{)|\}(?!\}))+/g) || [];
    let i = 0;
    const has = (w) => {
        if (!w.includes("{{")) return LIT_FEATURES.has(w);
        const re = new RegExp(`^${w.split(/(\{\{.*?\}\})/).map((p) => (p.startsWith("{{") ? `(?:${p.slice(2, -2)})` : p.replace(/[.*+?^${}()|[\]\\]/g, "\\$&"))).join("")}$`);
        return [...LIT_FEATURES].some((f) => re.test(f));
    };
    const unary = () => {
        if (toks[i] === "!") { i++; return !unary(); }
        if (toks[i] === "(") { i++; const v = or(); i++; return v; }
        return has(toks[i++]);
    };
    const and = () => { let v = unary(); while (toks[i] === "&&") { i++; const r = unary(); v = v && r; } return v; };
    const or = () => { let v = and(); while (toks[i] === "||") { i++; const r = and(); v = v || r; } return v; };
    return or();
}

/** Splits a comma separated lit list. */
const litList = (text) => text.split(",").map((s) => s.trim()).filter(Boolean);

/** Names the reason a libc++ test does not apply. */
function litReason(cond) {
    if (/no-exceptions/.test(cond)) return "needs exceptions";
    if (/no-rtti/.test(cond)) return "needs RTTI";
    if (/no-threads/.test(cond)) return "needs threads";
    if (/no-filesystem/.test(cond)) return "needs <filesystem>";
    if (/locale\./.test(cond)) return "needs a named system locale";
    if (/c\+\+/.test(cond)) return "written for another C++ standard";
    return "needs something libc++ or a system provides";
}

/** The libc++ tests of the C++ standard library. */
export function libcxx() {
    const std = path.join(LIBCXX_DIR, "std");
    return walk(std).filter((f) => /\.pass\.cpp$/.test(f)).map((file) => {
        const src = fs.readFileSync(file, "utf8");
        const id = path.relative(std, file).replaceAll("\\", "/");
        const t = { suite: "libcxx", id, file, lang: "cpp", args: [], extra: [], errors: [], skip: null, kind: file.endsWith(".compile.pass.cpp") ? "compile" : "run" };
        for (const m of src.matchAll(/^\/\/\s*(UNSUPPORTED|REQUIRES|XFAIL|ADDITIONAL_COMPILE_FLAGS|FILE_DEPENDENCIES)\s*:\s*(.*)$/gm)) {
            const [, key, text] = m;
            if (key === "REQUIRES") for (const c of litList(text)) if (!litExpr(c)) t.skip ??= litReason(c);
            if (key === "UNSUPPORTED" || key === "XFAIL") for (const c of litList(text)) if (litExpr(c)) t.skip ??= litReason(c);
            if (key === "ADDITIONAL_COMPILE_FLAGS") t.args.push(...text.split(/\s+/).filter((a) => /^-D/.test(a)));
            if (key === "FILE_DEPENDENCIES") t.skip ??= "needs input files";
        }
        if (id.startsWith("experimental/")) t.skip ??= "not part of C++17";
        return t;
    });
}
