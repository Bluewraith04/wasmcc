import fs from "node:fs";
import path from "node:path";
import { spawnSync } from "node:child_process";
import { wasmiccCreateHost, runMain, trapCalls, trapFrames } from "../../platform/host_abi/wasmicc_host.mjs";
import { readDebugInfo, readValue, globalVars, stackVars, typeText } from "../../platform/playground/debuginfo.mjs";

async function instantiateBytes(bytes) {
    const mod = await WebAssembly.compile(bytes);
    const instance = await WebAssembly.instantiate(mod, { env: {} });
    return { mod, instance };
}

function assertTraps(fn, label, fail) {
    let trapped = false;
    try {
        fn();
    } catch (err) {
        if (err instanceof WebAssembly.RuntimeError || /unreachable/i.test(String(err))) {
            trapped = true;
        } else {
            fail(`${label}: unexpected error type: ${err}`);
            return;
        }
    }
    if (!trapped) {
        fail(`${label}: expected WebAssembly trap, but execution returned normally`);
    }
}

/** Runs a module's main with the given input and returns what it printed and how it ended. */
async function runHosted(bytes, stdin) {
    let out = "";
    let err = "";
    const host = wasmiccCreateHost({ stdin, onStdout: (t) => { out += t; }, onStderr: (t) => { err += t; } });
    const { instance } = await WebAssembly.instantiate(bytes, host.importObject);
    if (instance.exports.memory) host.bindMemory(instance.exports.memory);
    try {
        return { out, err, rc: runMain(instance), get text() { return out + err; } };
    } catch (e) {
        if (!(e instanceof WebAssembly.RuntimeError)) throw e;
        return { trapped: true, calls: trapCalls(e), frames: trapFrames(e), exports: instance.exports, get text() { return out + err; } };
    }
}

const INDEX_CPP = `#include <array>
#include <cstdio>
#include <span>
#include <string>
#include <vector>
constexpr int third() { std::array<int, 3> a{ 1, 2, 3 }; return a[2]; }
static_assert(third() == 3, "checked indexing works in constant expressions");
int main() {
    int which = 0;
    std::size_t i = 0;
    if (std::scanf("%d %zu", &which, &i) != 2) return 2;
    std::vector<int> v{ 1, 2, 3, 4, 5 };
    const std::vector<int> cv(v);
    std::vector<bool> b(40, true);
    const std::vector<bool> cb(b);
    std::string s("hello");
    const std::string cs("a string longer than the short buffer");
    std::array<int, 3> a{ 1, 2, 3 };
    const std::array<int, 3> ca{ 1, 2, 3 };
    std::array<int, 0> none;
    std::span<int> sp(v);
    std::span<int, 3> fixed(a);
    int got = -1;
    switch (which) {
    case 0: got = v[i]; break;
    case 1: got = cv[i]; break;
    case 2: got = b[i]; break;
    case 3: got = cb[i]; break;
    case 4: got = s[i]; break;
    case 5: got = cs[i]; break;
    case 6: got = a[i]; break;
    case 7: got = ca[i]; break;
    case 8: got = sp[i]; break;
    case 9: got = fixed[i]; break;
    case 10: got = none[i]; break;
    }
    std::printf("%d", got);
    return 0;
}
`;

const PLACE_CPP = `#include <array>
#include <cstdio>
#include <map>
#include <span>
#include <string>
#include <vector>
template <typename C> int pick(C &c, int i) {
    return static_cast<int>(c[i]);
}
constexpr int second() { std::array<int, 2> a{ 1, 2 }; return a[1]; }
static_assert(second() == 2, "");
struct Grid {
    std::vector<std::vector<int>> rows;
    int cell(int y, int x) const { return rows[y][x]; }
};
int main() {
    int which = 0;
    std::scanf("%d", &which);
    std::vector<int> v{ 1, 2, 0 }, none;
    std::string s("abc");
    std::array<int, 2> a{ 1, 2 };
    std::span<int> sp(v);
    std::vector<bool> bits(2), empty;
    std::map<int, int> m{ { 9, 9 } };
    Grid g{ { { 1, 2 }, { 3 } } };
    int got = v[v[v[2]]] + g.cell(0, 1);
    if (which == 1) got += v[v[1] + 1];
    if (which == 2) v[v[v[1] + 5]] = 1;
    if (which == 3) got += pick(s, 4);
    if (which == 4) got += pick(a, 2);
    if (which == 5) got += sp[3] + sp[0];
    if (which == 6) bits[2] = true;
    if (which == 7) got += g.cell(1, 1);
    if (which == 8) got += v[0] + empty.front();
    if (which == 9) got += [&](int i) { return v[i] + m[9]; }(7);
    if (which == 10) got += v[m[9]];
    std::printf("%d", got);
}
`;

/** The place of the nth "[" that follows mark in code, as a message shows it. */
function placeOf(file, code, mark, nth = 1) {
    let at = code.indexOf(mark);
    for (let i = 0; i < nth; i++) at = code.indexOf("[", at + (i > 0));
    const before = code.slice(0, at).split("\n");
    return `${file}:${before.length}:${before.at(-1).length + 1}`;
}

/** Checks that a wrong index says where the call is: in nested indexes, templates and lambdas, and not for calls in the library. */
async function checkIndexPlaces({ WASMICCPP, OUT_DIR, fail }) {
    const src = path.join(OUT_DIR, "dbg_place.cpp"), out = path.join(OUT_DIR, "dbg_place.wasm");
    fs.writeFileSync(src, PLACE_CPP, "utf8");
    const r = spawnSync(WASMICCPP, ["-g", "-std=c++20", src, "--sysroot", path.resolve("build/dist/sysroot"), "-lstl_rt", "-lc", "-o", out], { encoding: "utf8" });
    if (r.status !== 0) { fail(`dbg_place compile failed:\n${r.stderr}`); return; }
    const bytes = fs.readFileSync(out);
    const good = await runHosted(bytes, "0\n");
    if (good.trapped || good.text !== "4") fail(`dbg_place: expected 4, got ${JSON.stringify(good.text)}`);
    const cases = [
        ["vector", 3, 3, "got += v[v[1] + 1]"], ["vector", 7, 3, "v[v[v[1] + 5]] = 1", 2], ["string", 4, 3, "c[i]"], ["array", 2, 2, "c[i]"], ["span", 3, 3, "sp[3]"],
        ["vector", 2, 2, "bits[2] = true"], ["vector", 1, 1, "rows[y][x]", 2], ["vector", 0, 0, null], ["vector", 7, 3, "v[i] + m[9]"], ["vector", 9, 3, "v[m[9]]"],
    ];
    for (const [i, [type, index, size, mark, nth]] of cases.entries()) {
        const want = `${type} []: index ${index} out of range for size ${size}${mark === null ? "" : ` (${placeOf(src, PLACE_CPP, mark, nth)})`}\n`;
        const bad = await runHosted(bytes, `${i + 1}\n`);
        if (!bad.trapped || bad.text !== want) fail(`dbg_place case ${i + 1}: expected a trap with ${JSON.stringify(want)}, got ${JSON.stringify(bad.text)}`);
    }
}

/** Checks that a bad index stops a -g program with a message, and that other builds have no trace of it. */
async function checkContainerIndexes({ WASMICCPP, OUT_DIR, fail }) {
    const src = path.join(OUT_DIR, "dbg_index.cpp");
    const sysroot = path.join(process.cwd(), "build", "dist", "sysroot");
    fs.writeFileSync(src, INDEX_CPP, "utf8");
    const build = (name, flags) => {
        const out = path.join(OUT_DIR, name);
        const r = spawnSync(WASMICCPP, [...flags, "-std=c++20", src, "--sysroot", sysroot, "-lstl_rt", "-lc", "-o", out], { encoding: "utf8" });
        if (r.status !== 0) fail(`dbg_index ${flags.join(" ")} compile failed:\n${r.stderr}`);
        return r.status === 0 ? fs.readFileSync(out) : null;
    };
    const debug = build("dbg_index_g.wasm", ["-g"]);
    const release = build("dbg_index_rel.wasm", []);
    if (debug === null || release === null) return;

    // [case, container, size, last valid index, value there]; a string may also read its ending '\0'
    const cases = [
        [0, "vector", 5, 4, 5], [1, "vector", 5, 4, 5], [2, "vector", 40, 39, 1], [3, "vector", 40, 39, 1],
        [4, "string", 5, 5, 0], [5, "string", 37, 37, 0], [6, "array", 3, 2, 3], [7, "array", 3, 2, 3],
        [8, "span", 5, 4, 5], [9, "span", 3, 2, 3], [10, "array", 0, -1, 0],
    ];
    for (const [which, name, size, last, value] of cases) {
        if (last >= 0) {
            for (const [kind, bytes] of [["-g", debug], ["release", release]]) {
                const r = await runHosted(bytes, `${which} ${last}\n`);
                if (r.trapped || r.text !== String(value)) fail(`dbg_index ${kind} case ${which} [${last}]: expected ${value}, got ${JSON.stringify(r.text)}`);
            }
        }
        for (const bad of [last + 1, 4294967295]) {
            const want = `${name} []: index ${bad} out of range for size ${size} (${placeOf(src, INDEX_CPP, `case ${which}:`)})\n`;
            const r = await runHosted(debug, `${which} ${bad}\n`);
            if (!r.trapped || r.text !== want) fail(`dbg_index -g case ${which} [${bad}]: expected a trap with ${JSON.stringify(want)}, got ${JSON.stringify(r.text)}`);
        }
    }
    if (!debug.includes("[]: index")) fail("dbg_index: the -g module should hold the index messages");
    if (release.includes("[]: index") || release.includes("out of range")) fail("dbg_index: a build without -g must hold no index check");
}

const DEQUE_AT_CPP = `#include <cstdio>
#include <deque>
int main() {
    int which = 0;
    std::size_t i = 0;
    if (std::scanf("%d %zu", &which, &i) != 2) return 2;
    std::deque<int> d{ 1, 2, 3, 4, 5 };
    const std::deque<int> cd(300, 4);
    std::printf("%d", which == 0 ? d.at(i) : cd.at(i));
    return 0;
}
`;

/** Checks that deque::at stops every build with a message for a bad index. */
async function checkDequeAt({ WASMICCPP, OUT_DIR, fail }) {
    const src = path.join(OUT_DIR, "dbg_deque_at.cpp");
    const out = path.join(OUT_DIR, "dbg_deque_at.wasm");
    const sysroot = path.join(process.cwd(), "build", "dist", "sysroot");
    fs.writeFileSync(src, DEQUE_AT_CPP, "utf8");
    for (const flags of [["-g"], []]) {
        const name = `deque at ${flags.join(" ") || "release"}`;
        const built = spawnSync(WASMICCPP, [...flags, src, "--sysroot", sysroot, "-lstl_rt", "-lc", "-o", out], { encoding: "utf8" });
        if (built.status !== 0) {
            fail(`${name}: compile failed:\n${built.stderr}`);
            continue;
        }
        const bytes = fs.readFileSync(out);
        for (const [which, size, value] of [[0, 5, 5], [1, 300, 4]]) {
            const good = await runHosted(bytes, `${which} ${size - 1}\n`);
            if (good.trapped || good.text !== String(value)) fail(`${name}: expected ${value}, got ${JSON.stringify(good.text)}`);
            for (const bad of [size, 4294967295]) {
                const want = `deque at: index ${bad} out of range for size ${size}\n`;
                const r = await runHosted(bytes, `${which} ${bad}\n`);
                if (!r.trapped || r.text !== want) fail(`${name}: expected a trap with ${JSON.stringify(want)}, got ${JSON.stringify(r.text)}`);
            }
        }
    }
}

const mapAtCpp = (type) => `#include <cstdio>
#include <${type}>
int main() {
    int which = 0, key = 0;
    if (std::scanf("%d %d", &which, &key) != 2) return 2;
    std::${type}<int, int> m{ { 1, 10 }, { 5, 50 } };
    const std::${type}<int, int> cm(m);
    std::printf("%d", which == 0 ? m.at(key) : cm.at(key));
    return 0;
}
`;

/** Checks that the at() of a map type stops every build with a message for a missing key. */
async function checkMapAt(type, { WASMICCPP, OUT_DIR, fail }) {
    const src = path.join(OUT_DIR, `dbg_${type}_at.cpp`);
    const out = path.join(OUT_DIR, `dbg_${type}_at.wasm`);
    const sysroot = path.join(process.cwd(), "build", "dist", "sysroot");
    const want = `${type} at: the key is not in the map\n`;
    fs.writeFileSync(src, mapAtCpp(type), "utf8");
    for (const flags of [["-g"], []]) {
        const name = `${type} at ${flags.join(" ") || "release"}`;
        const built = spawnSync(WASMICCPP, [...flags, src, "--sysroot", sysroot, "-lstl_rt", "-lc", "-o", out], { encoding: "utf8" });
        if (built.status !== 0) {
            fail(`${name}: compile failed:\n${built.stderr}`);
            continue;
        }
        const bytes = fs.readFileSync(out);
        for (const which of [0, 1]) {
            const good = await runHosted(bytes, `${which} 5\n`);
            if (good.trapped || good.text !== "50") fail(`${name}: expected 50, got ${JSON.stringify(good.text)}`);
            for (const key of [0, 3, 9]) {
                const r = await runHosted(bytes, `${which} ${key}\n`);
                if (!r.trapped || r.text !== want) fail(`${name}: expected a trap with ${JSON.stringify(want)}, got ${JSON.stringify(r.text)}`);
            }
        }
    }
}

const BITSET_ERRORS_CPP = `#include <bitset>
#include <cstdio>
#include <string>
int main() {
    int which = 0;
    if (std::scanf("%d", &which) != 1) return 2;
    std::bitset<40> b(7);
    std::bitset<100> big(1);
    const std::string text("0102");
    if (which == 1) b.set(40);
    if (which == 2) b.reset(41);
    if (which == 3) b.flip(99);
    if (which == 4) b.test(40);
    if (which == 5) b = std::bitset<40>(text);
    if (which == 6) b = std::bitset<40>(text, 5);
    if (which == 7) b = std::bitset<40>("abc", 2, 'a', 'c');
    if (which == 8) (b << 30).to_ulong();
    if (which == 9) (big << 64).to_ullong();
    std::printf("%lu %llu", b.set(39).flip(39).to_ulong(), (big << 63 >> 62).to_ullong());
    return 0;
}
`;

const ANY_ERRORS_CPP = `#include <any>
#include <cstdio>
#include <utility>
int main() {
    int which = 0;
    if (std::scanf("%d", &which) != 1) return 2;
    std::any number(5), empty;
    const std::any fixed(6);
    int got = std::any_cast<int>(number) + std::any_cast<const int &>(fixed);
    if (which == 1) got += std::any_cast<char>(number);
    if (which == 2) got += (int)std::any_cast<const long &>(fixed);
    if (which == 3) got += (int)std::any_cast<unsigned>(std::move(number));
    if (which == 4) got += std::any_cast<int &>(empty);
    std::printf("%d", got);
    return 0;
}
`;

const VARIANT_ERRORS_CPP = `#include <cstdio>
#include <utility>
#include <variant>
int main() {
    int which = 0;
    if (std::scanf("%d", &which) != 1) return 2;
    std::variant<int, char> v(5);
    const std::variant<int, char> c('a');
    int got = std::get<0>(v) + std::get<int>(std::move(v));
    if (which == 1) got += std::get<1>(v);
    if (which == 2) got += std::get<char>(v);
    if (which == 3) got += std::get<0>(c);
    if (which == 4) got += std::get<int>(std::move(c));
    std::printf("%d", got);
    return 0;
}
`;

const CHARCONV_ERRORS_CPP = `#include <charconv>
#include <cstdio>
int main() {
    int which = 0, v = 0;
    std::scanf("%d", &which);
    char text[40];
    const auto r = std::to_chars(text, text + 40, 35, which == 1 ? 1 : which == 2 ? 37 : 36);
    std::from_chars(text, r.ptr, v, which == 3 ? 0 : 36);
    std::printf("%d", v);
    return 0;
}
`;

const ASSERT_ERRORS_CPP = `#include <cassert>
#include <cstdio>
struct Tank {
    int level = 0;
    void fill(int n) { assert(n > 0 && "fill needs water"); level += n; }
    ~Tank() { assert(level != 9); }
};
template <typename T> T least(const T *v, int n) {
    assert(v != nullptr);
    return v[n - 1];
}
int main() {
    int which = 0, one[1] = { 7 };
    std::scanf("%d", &which);
    {
        Tank t;
        t.fill(which == 1 ? -1 : which == 2 ? 9 : 5);
    }
    std::printf("%d", least(which == 3 ? nullptr : one, 1));
    return 0;
}
`;

const RANDOM_ERRORS_CPP = `#include <cstdio>
#include <random>
int main() {
    int which = 0;
    std::scanf("%d", &which);
    std::random_device usual("/dev/urandom"), other(which == 1 ? "/dev/dice" : "/dev/urandom");
    std::printf("%d", usual.min() == other.min());
    return 0;
}
`;

const OPTIONAL_ERRORS_CPP = `#include <cstdio>
#include <optional>
#include <utility>
int main() {
    int which = 0;
    if (std::scanf("%d", &which) != 1) return 2;
    std::optional<int> full(5), empty;
    const std::optional<int> none;
    int got = std::as_const(full).value() + full.value() + std::move(full).value();
    if (which == 1) got += empty.value();
    if (which == 2) got += none.value();
    if (which == 3) got += std::move(empty).value();
    if (which == 4) got += std::move(none).value();
    std::printf("%d", got);
    return 0;
}
`;

/** Checks that input 0 makes a program print good, and that input i stops every build with the message wants[i - 1]. */
async function checkTraps(id, code, good, wants, { WASMICCPP, OUT_DIR, fail }) {
    const src = path.join(OUT_DIR, `dbg_${id}.cpp`);
    const out = path.join(OUT_DIR, `dbg_${id}.wasm`);
    const sysroot = path.join(process.cwd(), "build", "dist", "sysroot");
    fs.writeFileSync(src, code, "utf8");
    for (const flags of [["-g"], []]) {
        const name = `${id} errors ${flags.join(" ") || "release"}`;
        const built = spawnSync(WASMICCPP, [...flags, src, "--sysroot", sysroot, "-lstl_rt", "-lc", "-o", out], { encoding: "utf8" });
        if (built.status !== 0) {
            fail(`${name}: compile failed:\n${built.stderr}`);
            continue;
        }
        const bytes = fs.readFileSync(out);
        const ran = await runHosted(bytes, "0\n");
        if (ran.trapped || ran.text !== good) fail(`${name}: expected ${JSON.stringify(good)}, got ${JSON.stringify(ran.text)}`);
        for (const [i, want] of wants.entries()) {
            const r = await runHosted(bytes, `${i + 1}\n`);
            if (!r.trapped || r.text !== want + "\n") fail(`${name}: expected a trap with ${JSON.stringify(want)}, got ${JSON.stringify(r.text)}`);
        }
    }
}

/** Checks the messages for wrong uses of a bitset. */
async function checkBitsetErrors(ctx) {
    const position = (n) => `position ${n} out of range for size 40`;
    const character = "bitset constructor: the text has a character that is neither zero nor one";
    await checkTraps("bitset", BITSET_ERRORS_CPP, "7 2", [
        `bitset set: ${position(40)}`, `bitset reset: ${position(41)}`, `bitset flip: ${position(99)}`, `bitset test: ${position(40)}`,
        character, "bitset constructor: position 5 out of range for size 4", character,
        "bitset to_ulong: the value does not fit in an unsigned long",
        "bitset to_ullong: the value does not fit in an unsigned long long",
    ], ctx);
}

/* The places where the standard library throws: [name, includes, setup, what holds without an error, [expression, message]...]. */
const TOO_LARGE = "the size is too large", BIG = "std::size_t(-1) / 2 + which";
const LIBRARY_ERRORS = [
    ["string", ["string", "string_view"], `const std::string s("hello");
    std::string t(s);
    const std::string_view v("abc");
    char buf[8];
    const std::size_t big = std::size_t(-1) - (which == 0);`, "t.at(4) == 'o' && s.substr(5).empty()", [
        ["t.at(5)", "string at: index 5 out of range for size 5"], ["s.at(9)", "string at: index 9 out of range for size 5"],
        ["std::string(s, 6)", "string constructor: position 6 out of range for size 5"], ["std::string(s, 7, 1)", "string constructor: position 7 out of range for size 5"],
        ["std::string(v, 4, 1)", "string constructor: position 4 out of range for size 3"], ["std::string(big, 'a')", `string constructor: ${TOO_LARGE}`],
        ["t.assign(s, 6, 1)", "string assign: position 6 out of range for size 5"], ["t.assign(v, 4, 1)", "string assign: position 4 out of range for size 3"], ["t.assign(big, 'a')", `string assign: ${TOO_LARGE}`],
        ["t.append(s, 6, 1)", "string append: position 6 out of range for size 5"], ["t.append(v, 4)", "string append: position 4 out of range for size 3"], ["t.append(big, 'a')", `string append: ${TOO_LARGE}`],
        ["t.insert(6, s)", "string insert: position 6 out of range for size 5"], ["t.insert(6, 2, 'a')", "string insert: position 6 out of range for size 5"], ["t.insert(0, s, 6, 1)", "string insert: position 6 out of range for size 5"],
        ["t.insert(0, v, 4)", "string insert: position 4 out of range for size 3"], ["t.insert(0, big, 'a')", `string insert: ${TOO_LARGE}`],
        ["t.erase(6)", "string erase: position 6 out of range for size 5"], ["t.resize(big)", `string resize: ${TOO_LARGE}`], ["t.reserve(big)", `string reserve: ${TOO_LARGE}`],
        ["t.replace(6, 1, s)", "string replace: position 6 out of range for size 5"], ["t.replace(6, 1, 2, 'a')", "string replace: position 6 out of range for size 5"], ["t.replace(0, 1, s, 6, 1)", "string replace: position 6 out of range for size 5"],
        ["t.replace(0, 1, v, 4)", "string replace: position 4 out of range for size 3"], ["t.replace(0, 1, big, 'a')", `string replace: ${TOO_LARGE}`],
        ["s.copy(buf, 1, 6)", "string copy: position 6 out of range for size 5"], ["s.substr(6)", "string substr: position 6 out of range for size 5"],
        ["s.compare(6, 1, s)", "string compare: position 6 out of range for size 5"], ["s.compare(0, 1, s, 6, 1)", "string compare: position 6 out of range for size 5"], ["s.compare(0, 1, v, 4)", "string compare: position 4 out of range for size 3"],
        ["v.at(3)", "string_view at: index 3 out of range for size 3"], ["v.substr(4)", "string_view substr: position 4 out of range for size 3"], ["v.copy(buf, 1, 4)", "string_view copy: position 4 out of range for size 3"],
        ["v.compare(4, 1, v)", "string_view compare: position 4 out of range for size 3"], ["v.compare(0, 1, v, 4, 1)", "string_view compare: position 4 out of range for size 3"], ["v.compare(4, 1, \"a\")", "string_view compare: position 4 out of range for size 3"],
        ["std::wstring(2, L'a').at(2)", "string at: index 2 out of range for size 2"],
    ]],
    ["numbers", ["string"], "", "std::stoi(\"12\") == 12 && std::stod(\"-2.5x\") == -2.5 && std::stoull(\"9\") == 9", [
        ...["stoi", "stol", "stoul", "stoll", "stoull", "stof", "stod", "stold"].flatMap((f) => [
            [`std::${f}("ten")`, `${f}: the text does not start with a number`],
            [`std::${f}("1${/f|d/.test(f) ? "e999" : "0".repeat(30)}")`, `${f}: the number is out of range`],
        ]),
        ["std::stoi(\"\")", "stoi: the text does not start with a number"], ["std::stoi(\"-2147483649\")", "stoi: the number is out of range"],
        ["std::stoi(L\"x1\")", "stoi: the text does not start with a number"], ["std::stod(L\"1e999\")", "stod: the number is out of range"],
    ]],
    ["vector", ["vector", "array", "deque"], `std::vector<int> v{ 1, 2, 3 };
    const std::vector<int> cv(v);
    std::vector<bool> b(3);
    const std::vector<bool> cb(b);
    std::array<int, 2> a{ 1, 2 };
    const std::array<int, 0> none{};
    std::deque<int> d{ 1, 2 };
    const std::size_t big = ${BIG};`, "v.at(2) == 3 && !b.at(2) && a.at(1) == 2 && d.at(1) == 2", [
        ["v.at(3)", "vector at: index 3 out of range for size 3"], ["cv.at(std::size_t(-1))", "vector at: index 4294967295 out of range for size 3"],
        ["b.at(3)", "vector at: index 3 out of range for size 3"], ["cb.at(4)", "vector at: index 4 out of range for size 3"],
        ["std::vector<int>(big)", `vector constructor: ${TOO_LARGE}`], ["std::vector<int>(big, 1)", `vector constructor: ${TOO_LARGE}`], ["std::vector<bool>(big)", `vector constructor: ${TOO_LARGE}`],
        ["v.reserve(big)", `vector reserve: ${TOO_LARGE}`], ["v.resize(big)", `vector resize: ${TOO_LARGE}`], ["v.resize(big, 1)", `vector resize: ${TOO_LARGE}`],
        ["v.assign(big, 1)", `vector assign: ${TOO_LARGE}`], ["v.insert(v.begin(), big, 1)", `vector insert: ${TOO_LARGE}`],
        ["b.reserve(big)", `vector reserve: ${TOO_LARGE}`], ["b.resize(big)", `vector resize: ${TOO_LARGE}`], ["b.assign(big, true)", `vector assign: ${TOO_LARGE}`], ["b.insert(b.begin(), big, true)", `vector insert: ${TOO_LARGE}`],
        ["a.at(2)", "array at: index 2 out of range for size 2"], ["none.at(0)", "array at: index 0 out of range for size 0"],
        ["d.at(2)", "deque at: index 2 out of range for size 2"], ["std::deque<int>(big)", `deque constructor: ${TOO_LARGE}`], ["d.resize(big)", `deque resize: ${TOO_LARGE}`],
        ["d.assign(big, 1)", `deque assign: ${TOO_LARGE}`], ["d.insert(d.begin(), big, 1)", `deque insert: ${TOO_LARGE}`],
    ]],
    ["memory", ["memory", "functional", "variant", "new"], `struct Shared : std::enable_shared_from_this<Shared> {};
    struct Sized { int n; ~Sized() {} };
    std::weak_ptr<int> gone;
    Shared alone;
    std::function<int(int)> f;
    const std::size_t big = std::size_t(-1) / 4 + which;
    volatile int minus = -which;`, "!f && gone.expired()", [
        ["std::shared_ptr<int>(gone)", "shared_ptr constructor: the weak_ptr has expired"], ["alone.shared_from_this()", "shared_ptr constructor: the weak_ptr has expired"],
        ["f(1)", "function: it is empty, so it cannot be called"], ["std::allocator<int>().allocate(big)", `allocator allocate: ${TOO_LARGE}`],
        ["::operator new(std::size_t(-1))", "operator new: out of memory"], ["new int[big]", "operator new: out of memory"], ["new char[minus]", "operator new: out of memory"],
        ["new Sized[minus]", "operator new: out of memory"], ["new int[minus + 9]{ 1, 2, 3 }", "operator new: out of memory"], ["std::make_unique<int[]>(big)", "operator new: out of memory"],
        ["::operator new(big * 3, std::align_val_t(64))", "operator new: out of memory"],
    ]],
    ["streams", ["iostream", "sstream", "fstream", "iomanip"], `std::istringstream in("12 x");
    std::ifstream file;
    std::ostringstream out;
    int n = 0;
    in.exceptions(std::ios::goodbit);
    file.exceptions(std::ifstream::failbit);`, "file.exceptions() == std::ios::failbit && in >> n && n == 12", [
        ["(in.exceptions(std::ios::failbit | std::ios::badbit), in >> n >> n)", "ios clear: failbit was set, and exceptions() asks to stop then"],
        ["(in.exceptions(std::ios::eofbit), in >> n >> std::setw(9) >> *new std::string)", "ios clear: eofbit was set, and exceptions() asks to stop then"],
        ["(file.open(\"/missing\"), 0)", "ios clear: failbit was set, and exceptions() asks to stop then"],
        ["(in >> n >> n, in.exceptions(std::ios::failbit), 0)", "ios clear: failbit was set, and exceptions() asks to stop then"],
        ["(out.exceptions(std::ios::badbit), out.setstate(std::ios::badbit | std::ios::failbit), 0)", "ios clear: badbit was set, and exceptions() asks to stop then"],
        ["(out.copyfmt(file), out.setstate(std::ios::failbit), 0)", "ios clear: failbit was set, and exceptions() asks to stop then"],
    ]],
];

/** Checks that each library function stops every build with its own name where the standard says that it throws. */
async function checkLibraryErrors(ctx) {
    for (const [name, headers, setup, good, cases] of LIBRARY_ERRORS) {
        const code = `#include <cstdio>
${headers.map((h) => `#include <${h}>\n`).join("")}int main() {
    int which = 0;
    std::scanf("%d", &which);
    ${setup}
${cases.map(([expr], i) => `    if (which == ${i + 1}) (void)(${expr});\n`).join("")}    std::printf("%s", (${good}) ? "good" : "bad");
    return 0;
}
`;
        await checkTraps(`library_${name}`, code, "good", cases.map((c) => c[1]), ctx);
    }
}

/** Checks code that only broke in large functions or with -g. */
async function checkDebugLowering({ WASMICC, OUT_DIR, FEATURES, fail }) {
    const src = path.join(OUT_DIR, "dbg_lowering.c");
    const steps = Array.from({ length: 700 }, (_, i) => `    { int v${i} = first + ${i}; sum += v${i}; }\n`).join("");
    fs.writeFileSync(src, `#include <wasmicc.h>
static int twice(int x) { return 2 * x; }
WASMICC_EXPORT("many_locals") int many_locals(int first) {
    int sum = 0;
${steps}    return sum + first;
}
WASMICC_EXPORT("through_pointer") int through_pointer(int x) {
    int (*volatile f)(int) = twice;
    int (*g)(int) = &*f;
    return (*f)(x) + g(x);
}
`, "utf8");
    for (const flags of [[], ["-g"]]) {
        const out = path.join(OUT_DIR, `dbg_lowering${flags.join("")}.wasm`);
        const r = spawnSync(WASMICC, [...flags, src, "-o", out], { encoding: "utf8" });
        if (r.status !== 0) { fail(`dbg_lowering ${flags.join("")} compile failed:\n${r.stderr}`); continue; }
        const v = spawnSync("wasm-tools", ["validate", `--features=${FEATURES}`, out], { encoding: "utf8" });
        if (v.status !== 0) { fail(`dbg_lowering ${flags.join("")} wasm-tools validate failed:\n${v.stderr}`); continue; }
        const { instance } = await instantiateBytes(fs.readFileSync(out));
        try {
            const got = [instance.exports.many_locals(5), instance.exports.through_pointer(4)].join(" ");
            if (got !== "248155 16") fail(`dbg_lowering ${flags.join("")}: expected 248155 16, got ${got}`);
        } catch (e) {
            fail(`dbg_lowering ${flags.join("")}: ${e.message}`);
        }
    }
}

const READABLE_NAMES_CPP = `#include <map>
#include <string>
#include <vector>
struct Shape {
    int n = 0;
    Shape(int v) : n(v) {}
    template <class T> Shape(T *v) : n(int(*v)) {}
    ~Shape() { n = 0; }
    virtual int area() const { return n; }
    int &operator[](int) { return n; }
    Shape operator-() const { return Shape(-n); }
    explicit operator bool() const { return n != 0; }
    int once() && { return n; }
    static int count(Shape *const *all, const int (&list)[3]) { return list[0] + (all != nullptr); }
};
struct Square : Shape { using Shape::Shape; };
namespace app {
enum class Mode { off, on };
struct Key { int k; bool operator<(const Key &o) const { return k < o.k; } };
int run(std::map<Key, std::vector<std::string>> &m, int (*f)(double, char), Mode mode) { return int(m.size()) + f(1, 'a') + int(mode); }
template <class T, int N> struct Grid { T cell[N]; T sum(T start) { for (T c : cell) start += c; return start; } };
template <class... A> int many(A...) { return int(sizeof...(A)); }
template <Mode M, bool B, char C> int pick() { return int(M) + B + C; }
}
int member(int (Shape::*f)() const, int Shape::*d, Shape &s) { return (s.*f)() + s.*d; }
long long operator""_km(unsigned long long v) { return (long long)v * 1000; }
int call(double d, char c) { return int(d) + c; }
int vary(const char *f, ...) { return f[0]; }
extern "C" int plain(int x) { return x; }
int main() {
    double half = 1.5;
    Shape a(2), b(&half), *list[1] = {&a};
    Square q(3);
    const int three[3] = {1, 2, 3};
    std::map<app::Key, std::vector<std::string>> m;
    app::Grid<int, 4> g{{1, 2, 3, 4}};
    auto twice = [](int x) { return 2 * x; };
    int r = (-a).area() + a[0] + bool(b) + Shape(1).once() + Shape::count(list, three) + q.n + twice(1);
    r += app::run(m, call, app::Mode::on) + g.sum(1) + app::many(1, 'c') + app::many() + app::pick<app::Mode::on, true, 'a'>();
    return r + member(&Shape::area, &Shape::n, a) + int(5_km) + vary("a", 1) + plain(1);
}
`;

const READABLE_NAMES = [
    "main", "plain", "Shape::Shape(int)", "Shape::Shape<double>(double *)", "Square::Square(int)", "Shape::~Shape()", "Shape::area() const",
    "Shape::operator[](int)", "Shape::operator-() const", "Shape::operator bool() const", "Shape::once() &&",
    "Shape::count(Shape *const *, const int (&)[3])", "lambda::operator()(int) const",
    "app::run(std::map<app::Key, std::vector<std::string>> &, int (*)(double, char), app::Mode)", "app::Grid<int, 4>::sum(int)",
    "app::many<int, char>(int, char)", "app::many<>()", "app::pick<(app::Mode)1, true, 'a'>()",
    "member(int (Shape::*)() const, int Shape::*, Shape &)", 'operator""_km(unsigned long long)', "call(double, char)", "vary(const char *, ...)",
];

/** The function names in a module's name section. */
function functionNames(mod) {
    const bytes = new Uint8Array(WebAssembly.Module.customSections(mod, "name")[0]);
    let at = 1;
    const num = () => {
        let v = 0, shift = 0, b;
        do { b = bytes[at++]; v |= (b & 127) << shift; shift += 7; } while (b & 128);
        return v;
    };
    num();
    return Array.from({ length: num() }, () => {
        num();
        const len = num();
        at += len;
        return new TextDecoder().decode(bytes.subarray(at - len, at));
    });
}

/** Checks the names in the debug data, in the calls of a trap and in the linker's errors. */
async function checkReadableNames({ WASMICCPP, OUT_DIR, fail }) {
    const build = (id, code, flags) => {
        const src = path.join(OUT_DIR, `dbg_${id}.cpp`), out = path.join(OUT_DIR, `dbg_${id}.wasm`);
        fs.writeFileSync(src, code, "utf8");
        const r = spawnSync(WASMICCPP, [...flags, src, "--sysroot", path.resolve("build/dist/sysroot"), "-lstl_rt", "-lc", "-o", out], { encoding: "utf8" });
        return { ...r, src, out };
    };
    const names = build("names", READABLE_NAMES_CPP, ["-g"]);
    if (names.status !== 0) { fail(`dbg_names compile failed:\n${names.stderr}`); return; }
    const got = functionNames(new WebAssembly.Module(fs.readFileSync(names.out)));
    for (const name of READABLE_NAMES) if (!got.includes(name)) fail(`dbg_names: no function is called ${name}`);
    for (const name of got) if (name.startsWith("_Z")) fail(`dbg_names: ${name} is not readable`);

    const code = `struct Node { int value; Node *next; int last() const { return next->value; } };
namespace app { template <class T> int read(const T &t) { return t.last(); } }
int main() { Node n{1, nullptr}; return app::read(n); }
`;
    for (const [flags, want] of [[["-g"], "Node::last() const | app::read<Node>(const Node &) | main"], [[], ""]]) {
        const r = build(`calls${flags.join("")}`, code.replace("return next->value", flags.length ? "return next->value" : "__builtin_trap(); return 0"), flags);
        if (r.status !== 0) { fail(`dbg_calls compile failed:\n${r.stderr}`); continue; }
        const calls = (await runHosted(fs.readFileSync(r.out))).calls?.join(" | ") ?? "no trap";
        if (calls !== want) fail(`dbg_calls ${flags.join("")}: expected "${want}", got "${calls}"`);
    }

    const missing = build("missing", `struct Shape { int area() const; static int count; };
namespace app { int run(const Shape &); }
int main() { Shape s; return s.area() + Shape::count + app::run(s); }
`, []);
    for (const name of ["Shape::area() const", "Shape::count", "app::run(const Shape &)"]) {
        const want = `unresolved symbol '${name}' referenced by `;
        if (missing.status === 0 || !missing.stderr.includes(want)) fail(`dbg_missing: expected "${want}", got:\n${missing.stderr}`);
    }
}

const VALUES_CPP = `#include <cstdio>
#include <memory>
#include <string>
#include <vector>
namespace app {
enum class Mode : unsigned char { off, on = 3 };
struct Point { int x, y; };
struct Shape {
    std::string name;
    Mode mode = Mode::on;
    unsigned low : 3, high : 5;
    Shape(const char *n) : name(n), low(5), high(17) {}
    virtual ~Shape() {}
    virtual double area() const { return 0; }
};
struct Square : Shape {
    double side;
    std::vector<Point> corners{{1, 2}, {3, 4}};
    Square(double s) : Shape("a square with a long name"), side(s) {}
    double area() const override {
        static int calls = 40;
        Point here{7, 8};
        if (++calls > 0 && here.x) __builtin_trap();
        return side * side;
    }
};
int total = 12;
const char *title = "hello";
}
struct Node { int value; Node *next; union { int whole; char bytes[4]; }; };
static std::vector<std::string> make(int n) {
    std::vector<std::string> made;
    for (int i = 0; i < n; ++i) made.push_back(std::string(i + 1, 'a' + i));
    return made;
}
int main() {
    std::unique_ptr<app::Shape> shape = std::make_unique<app::Square>(2.5);
    std::vector<bool> flags{true, false, true};
    std::vector<std::string> words = make(3);
    Node last{2, nullptr, {65}}, first{1, &last, {66}};
    int grid[2][3] = {{1, 2, 3}, {4, 5, 6}};
    std::unique_ptr<int> none;
    float ratio[2] = {0.5f, -2};
    auto add = [first, &grid](int k) { return first.value + grid[1][k]; };
    struct Local { long long big; bool yes; } local{-5000000000LL, true};
    std::printf("%d %s\\n", ++app::total, app::title);
    return int(shape->area()) + add(1) + int(words.size()) + int(local.big) + int(ratio[0]) + (none != nullptr) + flags[0];
}
`;

const SQUARE = [
    "  *: app::Square", "    (base): app::Shape", "      (virtual table) = app::Square", '      name: std::string = "a square with a long name"',
    "      mode: app::Mode = on (3)", "      low: unsigned int : 3 = 5", "      high: unsigned int : 5 = 17", "    side: double = 2.5",
    "    corners: std::vector<app::Point> = 2 elements", "      [0]: app::Point", "        x: int = 1", "        y: int = 2",
    "      [1]: app::Point", "        x: int = 3", "        y: int = 4",
];
const LAST = ["  value: int = 2", "  next: Node * = nullptr", "  whole: int = 65", '  bytes: char[4] = "A"'];
const FIRST = ["  value: int = 1", "  next: Node * = @", "    *: Node", ...LAST.map((l) => "    " + l), "  whole: int = 66", '  bytes: char[4] = "B"'];
const GRID = ["  [0]: int[3] = 3 elements", "    [0]: int = 1", "    [1]: int = 2", "    [2]: int = 3", "  [1]: int[3] = 3 elements", "    [0]: int = 4", "    [1]: int = 5", "    [2]: int = 6"];
const VALUES = [
    "calls: int = 41", "app::total: int = 13", 'app::title: const char * = @ "hello"',
    "app::Square::area() const", "this: const app::Square * = @", ...SQUARE, "here: app::Point", "  x: int = 7", "  y: int = 8",
    "main", "shape: std::unique_ptr<app::Shape> = @", ...SQUARE,
    "flags: std::vector<bool> = 3 elements", "  [0]: bool = true", "  [1]: bool = false", "  [2]: bool = true",
    "words: std::vector<std::string> = 3 elements", '  [0]: std::string = "a"', '  [1]: std::string = "bb"', '  [2]: std::string = "ccc"',
    "last: Node", ...LAST, "first: Node", ...FIRST, "grid: int[2][3] = 2 elements", ...GRID,
    "none: std::unique_ptr<int> = nullptr", "ratio: float[2] = 2 elements", "  [0]: float = 0.5", "  [1]: float = -2",
    "add: lambda", "  first: Node", ...FIRST.map((l) => "  " + l), "  grid: int (&)[2][3] = @", "    &: int[2][3] = 2 elements", ...GRID.map((l) => "    " + l),
    "local: main::Local", "  big: long long = -5000000000", "  yes: bool = true",
];

/** The lines a memory view shows for v and its parts; addresses read "@". */
function valueLines(info, view, v, pad = "", depth = 6) {
    const r = v.text !== undefined ? { text: v.text, parts: [] } : readValue(info, view, v.type, v.addr);
    const type = v.type ? `: ${typeText(v.type)}` : "", text = r.text ? ` = ${r.text.replace(/^0x[0-9a-f]{8}/, "@")}` : "";
    return [`${pad}${v.name}${type}${text}`, ...(depth > 0 ? r.parts.flatMap((p) => valueLines(info, view, p, pad + "  ", depth - 1)) : [])];
}

/** Checks the values that the debug records give for a program's variables when it traps. */
async function checkDebugValues({ WASMICCPP, OUT_DIR, fail }) {
    const lib = ["--sysroot", path.resolve("build/dist/sysroot"), "-lstl_rt", "-lc"];
    const at = (name) => path.join(OUT_DIR, name);
    const build = (args) => {
        const r = spawnSync(WASMICCPP, [...args, ...lib], { encoding: "utf8" });
        if (r.status !== 0) fail(`debug values: compile failed:\n${r.stderr}`);
        return r.status === 0;
    };
    const run = async (file) => {
        const bytes = fs.readFileSync(file), info = readDebugInfo(new WebAssembly.Module(bytes));
        const limit = Error.stackTraceLimit;
        Error.stackTraceLimit = Infinity;
        const r = await runHosted(bytes);
        Error.stackTraceLimit = limit;
        const view = r.exports && new DataView(r.exports.memory.buffer);
        return { ...r, info, view, stack: r.frames && stackVars(info, r.frames, r.exports.__stack_pointer.value) };
    };
    const shown = (r) => [...globalVars(r.info), ...r.stack.flatMap((f) => [f.name, ...f.vars])]
        .flatMap((v) => (typeof v === "string" ? [v] : valueLines(r.info, r.view, v)));

    fs.writeFileSync(at("dbg_values.cpp"), VALUES_CPP, "utf8");
    fs.writeFileSync(at("dbg_other.cpp"), "#include <string>\nstruct Local { std::string s; };\nint other(Local l) { return int(l.s.size()); }\n", "utf8");
    if (!build(["-g", at("dbg_values.cpp"), "-o", at("dbg_values.wasm")])) return;
    // Object files keep the records.
    if (!build(["-g", "-c", at("dbg_values.cpp"), "-o", at("dbg_values.o")]) || !build(["-g", "-c", at("dbg_other.cpp"), "-o", at("dbg_other.o")])) return;
    if (!build([at("dbg_values.o"), at("dbg_other.o"), "-o", at("dbg_linked.wasm")])) return;
    for (const file of ["dbg_values.wasm", "dbg_linked.wasm"]) {
        const r = await run(at(file));
        if (!r.trapped || !r.stack) { fail(`${file}: no trap, or its frames do not add up`); continue; }
        const got = shown(r);
        const i = VALUES.findIndex((line, k) => got[k] !== line);
        if (i >= 0 || got.length !== VALUES.length) fail(`${file}: line ${i + 1}: expected "${VALUES[i]}", got "${got[i]}" (${got.length} lines of ${VALUES.length})`);
    }

    // A parameter and a returned object, an object that is gone, and a call that found no room on the stack.
    fs.writeFileSync(at("dbg_frames.cpp"), `#include <string>
struct Deep { int level; int room[100]; int go(int n) { Deep next{n}; return next.go(n + 1) + room[0]; } };
struct Pair { int a, b; };
static std::string join(std::string left, Pair p) {
    std::string made = left + "!";
    if (p.b == 4) p.a = Deep{0}.go(1);
    return made;
}
int main() { return int(join("hi", {3, 4}).size()); }
`, "utf8");
    if (!build(["-g", at("dbg_frames.cpp"), "-o", at("dbg_frames.wasm")])) return;
    const deep = await run(at("dbg_frames.wasm"));
    if (!deep.trapped || !deep.stack) { fail("dbg_frames: no trap, or its frames do not add up"); return; }
    if (deep.stack[0].vars.length !== 0 || deep.stack[0].name !== "Deep::go(int)") fail("dbg_frames: the call without room must show no variables");
    const calls = deep.stack.filter((f) => f.name === "Deep::go(int)").length;
    const top = valueLines(deep.info, deep.view, deep.stack[1].vars.find((v) => v.name === "next"), "", 1);
    if (top[1] !== `  level: int = ${calls - 1}`) fail(`dbg_frames: expected level ${calls - 1}, got "${top[1]}"`);
    const join = deep.stack.find((f) => f.name.startsWith("join("))?.vars.flatMap((v) => valueLines(deep.info, deep.view, v)).join(" / ");
    const want = 'made: std::string & = @ /   &: std::string = "hi!" / left: std::string & = @ /   &: std::string = "hi" / p: Pair /   a: int = 3 /   b: int = 4';
    if (join !== want) fail(`dbg_frames: expected ${want}\ngot ${join}`);
    if (stackVars(deep.info, deep.frames, deep.exports.__stack_pointer.value - 16) !== null) fail("dbg_frames: frames that do not add up must give nothing");

    // Damaged memory gives no wrong text and never fails.
    const info = deep.info, junk = new DataView(new Uint8Array(4096).fill(0xfd).buffer);
    for (const f of info.funcs.values()) for (const v of f.vars) valueLines(info, junk, { ...v, addr: 64 });
    for (const [type, text] of [["std::string", "(not a string now)"], ["Pair *", "0xfdfdfdfd (outside memory)"]]) {
        const got = readValue(info, junk, type, 64).text;
        if (got !== text) fail(`debug values: ${type} in damaged memory gives "${got}", not "${text}"`);
    }
}

export async function runDebugTests({ WASMICC, WASMICCPP, OUT_DIR, FEATURES, fail }) {
    await checkReadableNames({ WASMICCPP, OUT_DIR, fail });
    await checkDebugValues({ WASMICCPP, OUT_DIR, fail });
    await checkContainerIndexes({ WASMICCPP, OUT_DIR, fail });
    await checkIndexPlaces({ WASMICCPP, OUT_DIR, fail });
    await checkDequeAt({ WASMICCPP, OUT_DIR, fail });
    await checkMapAt("map", { WASMICCPP, OUT_DIR, fail });
    await checkMapAt("unordered_map", { WASMICCPP, OUT_DIR, fail });
    await checkBitsetErrors({ WASMICCPP, OUT_DIR, fail });
    await checkTraps("charconv", CHARCONV_ERRORS_CPP, "35", [...Array(2).fill("to_chars: the base must be from 2 to 36"), "from_chars: the base must be from 2 to 36"], { WASMICCPP, OUT_DIR, fail });
    const assertSrc = path.join(OUT_DIR, "dbg_assert.cpp");
    await checkTraps("assert", ASSERT_ERRORS_CPP, "7", [
        `Assertion failed: n > 0 && "fill needs water" (${assertSrc}:5 in fill)`,
        `Assertion failed: level != 9 (${assertSrc}:6 in ~Tank)`,
        `Assertion failed: v != nullptr (${assertSrc}:9 in least)`,
    ], { WASMICCPP, OUT_DIR, fail });
    await checkTraps("random", RANDOM_ERRORS_CPP, "1", ['random_device: the only source is "/dev/urandom"'], { WASMICCPP, OUT_DIR, fail });
    await checkTraps("optional", OPTIONAL_ERRORS_CPP, "15", Array(4).fill("optional value: the optional is empty"), { WASMICCPP, OUT_DIR, fail });
    await checkTraps("any", ANY_ERRORS_CPP, "11", [...Array(3).fill("any_cast: the any holds another type"), "any_cast: the any is empty"], { WASMICCPP, OUT_DIR, fail });
    await checkTraps("variant", VARIANT_ERRORS_CPP, "10", Array(4).fill("variant get: the variant holds another alternative"), { WASMICCPP, OUT_DIR, fail });
    await checkLibraryErrors({ WASMICCPP, OUT_DIR, fail });
    await checkDebugLowering({ WASMICC, OUT_DIR, FEATURES, fail });
    const ROOT = process.cwd();
    const LIBC_INC = path.join(ROOT, "runtime", "libc", "include");
    const MALLOC_C = path.join(ROOT, "runtime", "libc", "src", "malloc.c");
    const STRING_C = path.join(ROOT, "runtime", "libc", "src", "string.c");
    const MISC_C = path.join(ROOT, "runtime", "libc", "src", "misc.c");

    // 1. -g safety rails: null deref, array OOB, use-after-return, shadow stack overflow
    {
        const cPath = path.join(OUT_DIR, "dbg_rails.c");
        const wDbg = path.join(OUT_DIR, "dbg_rails_g.wasm");
        const wRel = path.join(OUT_DIR, "dbg_rails_rel.wasm");
        fs.writeFileSync(
            cPath,
            `#include <wasmicc.h>

static int g_val = 42;
static int g_arr[4] = {10, 20, 30, 40};

__attribute__((noinline))
static int *escape_local(void) {
    int local_v = 99;
    return &local_v;
}

WASMICC_EXPORT("ok_reads")
int ok_reads(void) {
    int a[4] = {1, 2, 3, 4};
    int *p = &g_val;
    return *p + a[0] + a[3] + g_arr[2];
}

WASMICC_EXPORT("null_deref")
int null_deref(int *p) {
    return *p;
}

WASMICC_EXPORT("oob_high")
int oob_high(int idx) {
    int a[4] = {1, 2, 3, 4};
    return a[idx];
}

WASMICC_EXPORT("use_after_ret")
int use_after_ret(void) {
    int *dangling = escape_local();
    return *dangling;
}

WASMICC_EXPORT("stack_overflow")
int stack_overflow(int n) {
    int buf[256];
    buf[0] = n;
    if (n <= 0) return buf[0];
    return buf[0] + stack_overflow(n - 1);
}

WASMICC_EXPORT("has_dbg_macro")
int has_dbg_macro(void) {
#ifdef __WASMICC_DEBUG__
    return 1;
#else
    return 0;
#endif
}
`,
            "utf8"
        );

        const r1 = spawnSync(WASMICC, ["-g", cPath, "-o", wDbg], { encoding: "utf8" });
        if (r1.status !== 0) {
            fail(`dbg_rails -g compile failed:\n${r1.stderr}`);
            return;
        }
        const r2 = spawnSync(WASMICC, [cPath, "-o", wRel], { encoding: "utf8" });
        if (r2.status !== 0) {
            fail(`dbg_rails release compile failed:\n${r2.stderr}`);
            return;
        }
        const v1 = spawnSync("wasm-tools", ["validate", `--features=${FEATURES}`, wDbg], { encoding: "utf8" });
        if (v1.status !== 0) {
            fail(`dbg_rails -g wasm-tools validate failed:\n${v1.stderr}`);
            return;
        }

        const dbgBytes = fs.readFileSync(wDbg);
        const relBytes = fs.readFileSync(wRel);

        const { mod: dbgMod, instance: dbgInst } = await instantiateBytes(dbgBytes);
        const { mod: relMod, instance: relInst } = await instantiateBytes(relBytes);

        // Valid execution works
        if (dbgInst.exports.ok_reads() !== 77) {
            fail(`dbg_rails ok_reads: expected 77, got ${dbgInst.exports.ok_reads()}`);
        }
        if (dbgInst.exports.has_dbg_macro() !== 1 || relInst.exports.has_dbg_macro() !== 0) {
            fail(`__WASMICC_DEBUG__ mismatch: dbg=${dbgInst.exports.has_dbg_macro()} rel=${relInst.exports.has_dbg_macro()}`);
        }

        // Traps under -g
        assertTraps(() => dbgInst.exports.null_deref(0), "dbg_null_deref", fail);
        assertTraps(() => dbgInst.exports.oob_high(4), "dbg_oob_high", fail);
        assertTraps(() => dbgInst.exports.oob_high(-1), "dbg_oob_neg", fail);
        assertTraps(() => dbgInst.exports.use_after_ret(), "dbg_use_after_ret", fail);
        assertTraps(() => dbgInst.exports.stack_overflow(200), "dbg_stack_overflow", fail);

        // Custom sections present under -g, absent without -g (FR-DBG-03, FR-WASM-05, FR-DBG-05)
        const nameSecs = WebAssembly.Module.customSections(dbgMod, "name");
        const wdbgSecs = WebAssembly.Module.customSections(dbgMod, "wasmicc.debug");
        if (nameSecs.length !== 1 || wdbgSecs.length !== 1) {
            fail(`dbg custom sections missing: name=${nameSecs.length} wasmicc.debug=${wdbgSecs.length}`);
        } else {
            const hdr = new Uint8Array(wdbgSecs[0], 0, 4);
            if (String.fromCharCode(...hdr) !== "WDBG") {
                fail(`wasmicc.debug bad magic: ${Array.from(hdr)}`);
            }
        }
        if (WebAssembly.Module.customSections(relMod, "name").length !== 0 ||
            WebAssembly.Module.customSections(relMod, "wasmicc.debug").length !== 0) {
            fail("release module must have zero debug custom sections (FR-DBG-03)");
        }
        if (relBytes.length >= dbgBytes.length) {
            fail(`release binary (${relBytes.length}) should be smaller than debug binary (${dbgBytes.length})`);
        }
    }

    // 2. Signed integer overflow checks (-ftrapv, FR-DBG-04)
    {
        const cPath = path.join(OUT_DIR, "dbg_trapv.c");
        const wTrap = path.join(OUT_DIR, "dbg_trapv.wasm");
        const wWrap = path.join(OUT_DIR, "dbg_wrap.wasm");
        fs.writeFileSync(
            cPath,
            `#include <wasmicc.h>
WASMICC_EXPORT("sadd") int sadd(int a, int b) { return a + b; }
WASMICC_EXPORT("ssub") int ssub(int a, int b) { return a - b; }
WASMICC_EXPORT("smul") int smul(int a, int b) { return a * b; }
WASMICC_EXPORT("sdiv") int sdiv(int a, int b) { return a / b; }
WASMICC_EXPORT("sadd64") long long sadd64(long long a, long long b) { return a + b; }
`,
            "utf8"
        );
        if (spawnSync(WASMICC, ["-ftrapv", cPath, "-o", wTrap], { encoding: "utf8" }).status !== 0) {
            fail("dbg_trapv compile failed");
            return;
        }
        if (spawnSync(WASMICC, [cPath, "-o", wWrap], { encoding: "utf8" }).status !== 0) {
            fail("dbg_wrap compile failed");
            return;
        }
        const { instance: t } = await instantiateBytes(fs.readFileSync(wTrap));
        const { instance: w } = await instantiateBytes(fs.readFileSync(wWrap));

        if (t.exports.sadd(10, 20) !== 30 || t.exports.smul(6, 7) !== 42) {
            fail("dbg_trapv valid arithmetic failed");
        }
        assertTraps(() => t.exports.sadd(0x7fffffff, 1), "trapv_sadd_max", fail);
        assertTraps(() => t.exports.ssub(-2147483648, 1), "trapv_ssub_min", fail);
        assertTraps(() => t.exports.smul(100000, 100000), "trapv_smul", fail);
        assertTraps(() => t.exports.sdiv(-2147483648, -1), "trapv_sdiv_min", fail);
        assertTraps(() => t.exports.sadd64(0x7fffffffffffffffn, 1n), "trapv_sadd64", fail);

        // Without -ftrapv, signed addition wraps without trapping
        if (w.exports.sadd(0x7fffffff, 1) !== -2147483648) {
            fail("non-trapv sadd should wrap cleanly");
        }
    }

    // 3. Debug malloc/free checks & live heap metadata (LIB-C-12, LIB-C-13)
    {
        const cPath = path.join(OUT_DIR, "dbg_heap.c");
        const wPath = path.join(OUT_DIR, "dbg_heap.wasm");
        fs.writeFileSync(
            cPath,
            `#include <wasmicc.h>
#include <stdlib.h>

size_t __wasmicc_heap_live_blocks(void);
size_t __wasmicc_heap_live_bytes(void);

static void *g_p1 = NULL;

WASMICC_EXPORT("alloc_and_check")
int alloc_and_check(void) {
    void *a = malloc(32);
    void *b = malloc(64);
    int b1 = (int)__wasmicc_heap_live_blocks();
    int bytes1 = (int)__wasmicc_heap_live_bytes();
    free(a);
    int b2 = (int)__wasmicc_heap_live_blocks();
    g_p1 = b;
    return (b1 == 2 && bytes1 >= 96 && b2 == 1) ? 1 : 0;
}

WASMICC_EXPORT("double_free")
void double_free(void) {
    free(g_p1);
    free(g_p1);
}

WASMICC_EXPORT("invalid_free")
void invalid_free(void) {
    int stack_v = 123;
    free(&stack_v);
}
`,
            "utf8"
        );
        const r = spawnSync(
            WASMICC,
            ["-g", `-I${LIBC_INC}`, cPath, MALLOC_C, STRING_C, MISC_C, "-o", wPath],
            { encoding: "utf8" }
        );
        if (r.status !== 0) {
            fail(`dbg_heap compile failed:\n${r.stderr}`);
            return;
        }
        const { instance } = await instantiateBytes(fs.readFileSync(wPath));
        if (instance.exports.alloc_and_check() !== 1) {
            fail("dbg_heap alloc_and_check failed");
        }
        assertTraps(() => instance.exports.double_free(), "dbg_double_free", fail);
        assertTraps(() => instance.exports.invalid_free(), "dbg_invalid_free", fail);
    }
}
