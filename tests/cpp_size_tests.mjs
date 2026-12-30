import fs from "node:fs";
import path from "node:path";
import { spawnSync } from "node:child_process";

const EMPTY = "int main() {}\n";
const HELLO = `#include <iostream>\nint main() { std::cout << "Hello, world\\n"; }\n`;

/** Declares much and uses little of it; nothing of the rest may be left in the program. */
const SHARED = `#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <vector>
template <typename T> struct Box {
    T value;
    T used_member() const { return value + 1; }
    T unused_member() const { return value * 12345; }
    static T unused_static() { return T(54321); }
};
template <typename T> T used_function(T x) { return x * 3; }
template <typename T> T unused_function(T x) { return used_function(x) + 777; }
struct UnusedShape { virtual ~UnusedShape() {} virtual int unused_area() const { return 4242; } };
struct UnusedSquare : UnusedShape { int unused_area() const override { return 2424; } };
inline int unused_inline(int x) { return unused_function(x) + UnusedSquare().unused_area(); }
inline int unused_map() { std::map<std::string, std::vector<int>> m; m["a"].push_back(1); return static_cast<int>(m.size()); }
int other(int x);
`;
const MAIN = `${SHARED}template struct Box<long>;
template long unused_function<long>(long);
template <typename T> T unused_template_here(T x) { return x - 99; }
static int unused_local(int x) { return unused_template_here(x) + unused_map() + unused_inline(x); }
int main() { return Box<int>{ 4 }.used_member() + used_function(5) + other(1) - 28; }
`;
const OTHER = `${SHARED}int other(int x) { return Box<int>{ x }.used_member() + used_function(x + 1); }
int unused_in_other_file(int x) { return unused_map() + unused_inline(x) + Box<int>{ x }.unused_member() + Box<int>::unused_static(); }
`;
/** The same program with only the parts it uses. */
const SMALL = `template <typename T> struct Box { T value; T used_member() const { return value + 1; } };
template <typename T> T used_function(T x) { return x * 3; }
int other(int x);
`;
const SMALL_MAIN = `${SMALL}int main() { return Box<int>{ 4 }.used_member() + used_function(5) + other(1) - 28; }\n`;
const SMALL_OTHER = `${SMALL}int other(int x) { return Box<int>{ x }.used_member() + used_function(x + 1); }\n`;

/** Uses an extern variable template before its definition, which Clang's linker refuses; ends with 0. */
const EARLY = `template <typename T> extern const T unit;
int early() { return unit<int>; }
template <typename T> extern const T unit = T(42);
int main() { return early() - 42; }
`;

const HELLO_LIMIT = 12 * 1024, EMPTY_LIMIT = 200;

/** Checks the size of small C++ programs, and that unused and repeated template code does not reach them. */
export async function runCppSizeTests({ WASMICCPP, OUT_DIR, fail }) {
    const dir = path.join(OUT_DIR, "cpp_size");
    fs.mkdirSync(dir, { recursive: true });
    const build = (name, sources, args = []) => {
        const out = path.join(dir, `${name}.wasm`);
        const files = sources.map((text, i) => {
            const file = path.join(dir, `${name}_${i}.cpp`);
            fs.writeFileSync(file, text, "utf8");
            return file;
        });
        const r = spawnSync(WASMICCPP, [...args, ...files, "--sysroot", path.resolve("build/dist/sysroot"), "-o", out], { encoding: "utf8" });
        if (r.status !== 0) { fail(`cpp_size ${name}: compile failed:\n${r.stderr}`); return null; }
        return fs.readFileSync(out);
    };
    const run = (name) => spawnSync("node", ["--no-warnings", "platform/host_abi/wasmicc_run.mjs", path.join(dir, `${name}.wasm`)], { encoding: "utf8" });

    const empty = build("empty", [EMPTY]), hello = build("hello", [HELLO]);
    if (empty !== null && hello !== null) {
        console.log(`[size] C++ programs: empty=${empty.length} B (<= ${EMPTY_LIMIT}), hello world with cout=${hello.length} B (<= ${HELLO_LIMIT})`);
        if (empty.length > EMPTY_LIMIT) fail(`cpp_size: an empty C++ program is ${empty.length} B`);
        if (hello.length > HELLO_LIMIT) fail(`cpp_size: hello world with cout is ${hello.length} B`);
        const r = run("hello");
        if (r.stdout !== "Hello, world\n") fail(`cpp_size: hello world printed ${JSON.stringify(r.stdout)}`);
    }

    const big = build("big", [MAIN, OTHER]), small = build("small", [SMALL_MAIN, SMALL_OTHER]);
    if (big !== null && small !== null) {
        if (big.length !== small.length) fail(`cpp_size: unused code adds ${big.length - small.length} B to a program`);
        const status = run("big").status;
        if (status !== 0) fail(`cpp_size: the program with unused code ended with ${status}`);
    }
    if (build("early", [EARLY]) !== null) {
        const status = run("early").status;
        if (status !== 0) fail(`cpp_size: a variable template used before its definition gave ${status}`);
    }
    const named = build("named", [MAIN, OTHER], ["-g"]);
    if (named !== null) {
        const [section] = WebAssembly.Module.customSections(new WebAssembly.Module(named), "name");
        const names = Buffer.from(section).toString("latin1");
        const left = names.match(/[\w:<> ]*unused\w*/gi);
        if (left !== null) fail(`cpp_size: unused functions are left in a program: ${[...new Set(left)].join(", ")}`);
        for (const name of ["Box<int>::used_member() const", "used_function<int>(int)"]) {
            const count = names.split(name).length - 1;
            if (count !== 1) fail(`cpp_size: '${name}' is in the program ${count} times instead of once`);
        }
    }
}
