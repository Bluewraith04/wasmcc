import fs from "node:fs";
import path from "node:path";
import { spawnSync } from "node:child_process";
import { fileURLToPath, pathToFileURL } from "node:url";

/** The stack that the browser build may use, in KB; browsers give about 1 MB. */
const STACK_KB = 800;

const LOOP = "constexpr int count(int n) { int s = 0; for (int i = 0; i < n; ++i) s += i & 1; return s; }\n";
const DOWN = "constexpr int down(int n) { return n == 0 ? 0 : 1 + down(n - 1); }\n";
const CLASS = "template <int N> struct F { static constexpr int v = 1 + F<N - 1>::v; };\ntemplate <> struct F<0> { static constexpr int v = 0; };\n";
const FUNC = "template <int N> int f() { if constexpr (N == 0) return 0; else return 1 + f<N - 1>(); }\n";
const FOREVER = "constexpr int f() { for (;;) {} return 1; }\n";

/** Programs that stay within the limits. */
const FINE = {
    steps: `${LOOP}constexpr int v = count(1000000);\nint main() { return v; }\n`,
    calls: `${DOWN}constexpr int v = down(511);\nint main() { return v; }\n`,
    many_calls: "constexpr int fib(int n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }\nconstexpr int v = fib(25);\nstatic_assert(v == 75025, \"\");\nint main() {}\n",
    memory: "struct B { char a[100000]; };\nconstexpr int g(int i) { B b{}; return b.a[i]; }\nconstexpr int f() { int s = 0; for (int i = 0; i < 2000; ++i) s += g(i); return s; }\nconstexpr int v = f();\nint main() { return v; }\n",
    deleted_dtor: "struct A { virtual void f(); virtual ~A() = delete; };\nvoid A::f() {}\nint main() {}\n",
    many_overloads: `template <class T> void f();\n${Array.from({ length: 24 }, (_, i) => `template <class T> auto f() -> decltype(f<void>(), ${i}, *T());\n`).join("")}int main() { f<int>(); }\n`,
    many_symbols: `${Array.from({ length: 600 }, (_, i) => `namespace n { inline int v${i} = ${i}; inline int g(char (*)[${i + 1}]) { return v${i}; } }\n`).join("")}static_assert(sizeof(n::v599) == 4, "");\nint main() { char a[600]; return n::g(&a) == 599 ? 0 : 1; }\n`,
    classes: `${CLASS}int main() { return F<250>::v; }\n`,
    functions: `${FUNC}int main() { return f<1000>(); }\n`,
    not_needed: `${FOREVER}int main() { const int x = f(); return x; }\n`,
};

const STEPS = "note: the evaluation stopped here after 1048576 steps; it may never end";
const CALLS = "note: the evaluation stopped here, 512 calls deep";
const MEMORY = "note: the evaluation stopped here: it needs more than 64 MB of memory";
const DEEP = "error: template instantiation depth exceeds 256";
const NESTED = "error: these template instantiations contain too much nested code";

/** Programs beyond a limit, with the start of the first messages and, for templates, the only error. */
const BEYOND = {
    loop: [`${LOOP}constexpr int v = count(1100000);\nint main() { return v; }\n`, ["2:15: error: the value of a constexpr variable must be a constant", `1:69: ${STEPS}`]],
    while_true: ["constexpr int f() { int i = 0; while (true) i ^= 1; return i; }\nconstexpr int v = f();\nint main() { return v; }\n", ["2:15: error: the value of a constexpr variable must be a constant", `1:45: ${STEPS}`]],
    calls: [`${DOWN}constexpr int v = down(512);\nint main() { return v; }\n`, ["2:15: error: the value of a constexpr variable must be a constant", `1:53: ${CALLS}`]],
    object: ["struct P { int x; constexpr P(int n) : x(n) { while (x > -1) x = 1; } };\nconstexpr P p(2);\nint main() { return p.x; }\n", ["2:13: error: the value of a constexpr variable must be a constant", `1:62: ${STEPS}`]],
    memory: ["struct B { char a[40000000]; };\nconstexpr int f() { B b{}; return b.a[7]; }\nconstexpr int v = f();\nint main() { return v; }\n", ["3:15: error: the value of a constexpr variable must be a constant", `2:23: ${MEMORY}`]],
    static_assertion: [`${FOREVER}static_assert(f(), "no");\nint main() {}\n`, ["2:15: error: the condition of static_assert must be a constant", `1:30: ${STEPS}`]],
    array_size: [`${FOREVER}int a[f()];\nint main() {}\n`, ["2:7: error: an array size must be a constant that is not negative", `1:30: ${STEPS}`]],
    case_label: [`${FOREVER}int main(int c, char **) { switch (c) { case f(): return 1; } }\n`, ["2:46: error: a case value must be an integer constant", `1:30: ${STEPS}`]],
    enumerator: [`${FOREVER}enum E { A = f() };\nint main() {}\n`, ["2:14: error: the value of an enumerator must be an integer constant", `1:30: ${STEPS}`]],
    if_constexpr: [`${FOREVER}int main() { if constexpr (f()) return 1; }\n`, ["2:28: error: the condition of 'if constexpr' must be a constant", `1:30: ${STEPS}`]],
    template_argument: [`${FOREVER}template <int N> struct A {};\nint main() { A<f()> a; (void)a; }\n`, ["3:16: error: a template argument must be a constant", `1:30: ${STEPS}`]],
    bit_field: [`${FOREVER}struct A { int x : f(); };\nint main() {}\n`, ["2:20: error: the width of a bit-field must be a constant", `1:30: ${STEPS}`]],
    alignment: [`${FOREVER}alignas(f()) int x;\nint main() {}\n`, ["2:1: error: alignment is not an integer constant", `1:30: ${STEPS}`]],
    library: ["#include <algorithm>\nconstexpr int f() { int m = 0; for (int i = 0; ; ++i) m = std::max(m, i & 7); return m; }\nconstexpr int v = f();\nint main() { return v; }\n", ["3:15: error: the value of a constexpr variable must be a constant", STEPS.slice(6)]],
    class_chain: ["template <int N> struct F { static const int v = F<N - 1>::v; };\nint main() { return F<5>::v; }\n", [DEEP]],
    function_chain: ["template <int N> int f() { return f<N + 1>(); }\nint main() { return f<0>(); }\n", ["error: template instantiation depth exceeds 1024"]],
    result_chain: ["template <int N> auto f() { return f<N + 1>(); }\nint main() { return f<0>(); }\n", [DEEP]],
    growing_type: ["template <class T> struct G { using type = typename G<T *>::type; };\nint main() { G<int>::type x; (void)x; }\n", [DEEP]],
    variable_chain: ["template <int N> constexpr int v = v<N + 1>;\nint main() { return v<0>; }\n", [DEEP]],
    base_chain: ["template <int N> struct B : B<N + 1> { int x = B<N + 1>::x; };\nint main() { return B<0>().x; }\n", [DEEP]],
    argument_chain: ["struct S {};\ntemplate <typename T> T &&make();\ntemplate <typename A, typename B, typename = decltype(make<A &>() << make<B>())>\nA &&operator<<(A &&a, const B &b);\nint main() { S s; s << 1; }\n", [DEEP]],
    lambda_chain: ["template <int N> auto f() { return [](auto x) { if (x > 0) { while (x) { return (1 + (2 * (3 + f<N + 1>()))); } } return x; }(N); }\nint main() { return f<0>(); }\n", [`${DEEP}|${NESTED}`]],
    member_chain: ["template <int N> struct A { template <class T> auto get(T t) { for (int i = 0; i < 3; ++i) { if (i) { return ((((A<N + 1>().get(t) + 1)))); } } return t; } };\nint main() { return A<0>().get(1); }\n", [`${DEEP}|${NESTED}`]],
    call_chain: ["template <class... T> int sum(T... t) { return (0 + ... + t); }\ntemplate <int N> auto f() { return sum(1, sum(2, sum(3, sum(4, f<N + 1>())))); }\nint main() { return f<0>(); }\n", [`${DEEP}|${NESTED}`]],
};
const SEVERAL_ERRORS = "template <int N> struct F { static const int v = F<N - 1>::v; };\nint a = F<5>::v;\nint main() { F<9> f; return f.w + F<8>::v; }\n";

/** What the browser build says about each program, as "line:column: severity: message"; runs with little stack. */
async function runBrowserBuild(wasmPath) {
    const { wasmiccCreateCompiler } = await import("../../platform/embed/wasmicc_embed.mjs");
    const compiler = await wasmiccCreateCompiler({ wasmBytes: fs.readFileSync(wasmPath), loadBase: false });
    const include = "runtime/libc/include";
    const headers = Object.fromEntries(fs.readdirSync(include).filter((f) => f.endsWith(".h")).map((f) => [`/include/${f}`, fs.readFileSync(path.join(include, f), "utf8")]));
    const results = {};
    for (const [name, code] of Object.entries(allPrograms())) {
        try {
            const r = await compiler.compile({ files: { ...headers, "/m.cpp": code }, args: ["-I", "/include", "-c", "/m.cpp", "-o", "/m.o"] });
            results[name] = { ok: r.ok, lines: r.diags.map((d) => `${d.line}:${d.col}: ${d.severity}: ${d.message}`) };
        } catch (err) {
            results[name] = { crash: err.message };
        }
    }
    console.log(JSON.stringify(results));
}

function allPrograms() {
    return {
        ...Object.fromEntries(Object.entries(FINE).map(([k, v]) => [`fine_${k}`, v])),
        ...Object.fromEntries(Object.entries(BEYOND).map(([k, v]) => [`beyond_${k}`, v[0]])),
        several_errors: SEVERAL_ERRORS,
    };
}

/** Checks the result of one build for one program. */
function check(build, name, res, fail) {
    const id = `cpp_limit ${name} (${build})`;
    if (res.crash) { fail(`${id}: the compiler crashed: ${res.crash}`); return; }
    if (name.startsWith("fine_")) {
        if (!res.ok || res.lines.length > 0) fail(`${id}: refused: ${res.lines.slice(0, 4).join("\n")}`);
        return;
    }
    const want = name === "several_errors" ? [DEEP] : BEYOND[name.slice("beyond_".length)][1];
    const errors = res.lines.filter((l) => l.includes(": error: "));
    const matches = want.every((w, i) => w.split("|").some((one) => res.lines[i]?.includes(one)));
    if (res.ok || errors.length !== 1 || !matches) fail(`${id}: expected\n${want.join("\n")}\ngot\n${res.lines.slice(0, 6).join("\n").slice(0, 1500)}`);
}

/** Checks the limits on templates and constant evaluation in the native and the browser build of the C++ compiler. */
export function runCppLimitTests({ WASMICCPP, WASM_PATH, OUT_DIR, fail }) {
    const dir = path.join(OUT_DIR, "cpp_limits");
    fs.mkdirSync(dir, { recursive: true });
    for (const [name, code] of Object.entries(allPrograms())) {
        const src = path.join(dir, `${name}.cpp`);
        fs.writeFileSync(src, code, "utf8");
        const r = spawnSync(WASMICCPP, ["-c", "-I", "runtime/libc/include", src, "-o", path.join(dir, `${name}.o`)], { encoding: "utf8", timeout: 20000 });
        const lines = r.stderr.split(/\r?\n/).map((l) => /(\d+:\d+: (?:error|warning|note): .*)$/.exec(l)?.[1]).filter(Boolean);
        check("native", name, r.status === 0 || r.status === 1 ? { ok: r.status === 0, lines } : { crash: `status ${r.status} ${r.signal}` }, fail);
    }
    const self = fileURLToPath(import.meta.url);
    const r = spawnSync("node", [`--stack-size=${STACK_KB}`, "--no-warnings", self, "--browser-build", WASM_PATH], { encoding: "utf8", maxBuffer: 1 << 26 });
    if (r.status !== 0) { fail(`cpp_limit: the browser build ended with ${r.status}: ${r.stderr.slice(0, 1000)}`); return; }
    for (const [name, res] of Object.entries(JSON.parse(r.stdout))) check("browser", name, res, fail);
}

if (process.argv[2] === "--browser-build" && import.meta.url === pathToFileURL(process.argv[1]).href) await runBrowserBuild(process.argv[3]);
