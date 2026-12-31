import fs from "node:fs";
import path from "node:path";
import { spawnSync } from "node:child_process";
import { C_CORRECT, C_MISTAKES } from "./c_mistakes.mjs";
import { CPP_MISTAKES, CPP_REPEATS, CPP_UNSUPPORTED, CPP_WARNINGS } from "./cpp_mistakes.mjs";

function countSubstr(str, sub) {
    let n = 0;
    let idx = 0;
    while ((idx = str.indexOf(sub, idx)) !== -1) {
        n++;
        idx += sub.length;
    }
    return n;
}

const PRIVATE_USE_CPP = `/* Every line marked "bad" uses a private function that this code may not use. */
class Shelf {
    static int put(int a, int b) { return a * 10 + b; }
    int get(int, int) const { return n; }
    template <typename T> int show(T *) const { return -1; }
    int n = 7;
    Shelf &operator+=(const char *) { return *this; }
    void hidden() {}
    struct Inner { private: int own() { return 1; } int x = 0; };
public:
    int put(int a) { return put(a, 1); }
    int get(int) const { return 1; }
    template <typename T> int show(T v) const { return (int)v; }
    Shelf &operator+=(int k) { n += k; return *this; }
    int inner() { Inner i; return i.own(); } /* bad */
};
class Wide : public Shelf {
public:
    int down() { return get(1, 2); } /* bad */
};
int main() {
    Shelf s;
    int v = 0;
    s.put(1, 2);                          /* bad */
    s.get(1, 2);                          /* bad */
    s.show(&v);                           /* bad */
    s += "x";                             /* bad */
    int (*f)(int, int) = &Shelf::put;     /* bad */
    void (Shelf::*h)() = &Shelf::hidden;  /* bad */
    int (Shelf::*g)(int, int) const = &Shelf::get; /* bad */
    return s.put(1) + s.get(1) + s.show(2);
}
`;

const UNION_USE_CPP = `struct Loud {
    int id;
    Loud() : id(1) {}
    Loud(const Loud &o) : id(o.id) {}
    ~Loud() {}
};
struct Bare {
    union { int i; Loud loud; };
};
struct Kept {
    union { int i; Loud loud; };
    Kept() : i(1) {}
    ~Kept() {}
};
int main() {
    Bare b;        /* bad */
    Kept k;
    Kept copy(k);  /* bad */
}
`;

const CONSTANT_ARGS_CPP = `enum class K { a, b };
template <K V> struct S {};
template <int N> struct I {};
int main() {
    K changing = K::a;
    constexpr double real = 1.0;
    const K fixed = K::b;
    S<fixed> fine;
    S<changing> one;             /* bad */
    I<real> two;                 /* bad */
    int size = 3;
    I<size> three;               /* bad */
}
`;

const NARROW_VALUES_CPP = `#include <cstddef>
#include <initializer_list>
#include <vector>
struct Point { int x, y; };
struct Pair { Point a; float f; };
struct Made { Made(int, float); };
struct Late { char c = 300; };
struct Init { short s; Init(int v) : s{v} {} };              /* bad */
struct Field { char c{1000}; };                              /* bad */
struct Bits { unsigned five : 5; int nine : 9; };
struct ToInt { constexpr operator int() const { return 70; } };
enum class Tiny : unsigned char { none };
void take(char);
void takes(std::initializer_list<int>);
void point(Point);
short give(int v) { return {v}; }                            /* bad */
int main() {
    int n = 1;
    double d = 1.5;
    unsigned u = 2;
    const int fixed = 9;
    constexpr double exact = 2.0;
    char c1{n};                                              /* bad */
    char c2{fixed};
    char c3{300};                                            /* bad */
    unsigned char c4{255}, c5{256};                          /* bad */
    unsigned u1{-1};                                         /* bad */
    unsigned u2{n};                                          /* bad */
    int i1{d};                                               /* bad */
    int i2{exact};                                           /* bad */
    int i3 = {u};                                            /* bad */
    int i4 = {3u};
    float f1{d};                                             /* bad */
    float f2{0.1}, f3{16777217};                             /* bad */
    float f4{1e39};                                          /* bad */
    double d1{n};                                            /* bad */
    double d2{9007199254740993};                             /* bad */
    bool b1{n};                                              /* bad */
    bool b2{2};                                              /* bad */
    bool b3{&n};                                             /* bad */
}
`;

const NARROW_LISTS_CPP = `#include <cstddef>
#include <initializer_list>
#include <vector>
struct Point { int x, y; };
struct Pair { Point a; float f; };
struct Made { Made(int, float); };
struct Late { char c = 300; };
struct Bits { unsigned five : 5; int nine : 9; };
struct ToInt { constexpr operator int() const { return 70; } };
enum class Tiny : unsigned char { none };
void take(char);
void takes(std::initializer_list<int>);
void point(Point);
int main() {
    int n = 1;
    double d = 1.5;
    unsigned u = 2;
    const int fixed = 9;
    constexpr double exact = 2.0;
    char c1{fixed};
    int arr[] = {1, 2, 3.0};                                 /* bad */
    int grid[2][2] = {{1, 2}, {3, d}};                       /* bad */
    Point p1{1, 2.5};                                        /* bad */
    Point p2 = {u, 1};                                       /* bad */
    Pair q{{1, 2}, d};                                       /* bad */
    Pair q2{1, d, 1};                                        /* bad */
    Made m1{1, d};                                           /* bad */
    Made m2(1, d);
    std::vector<int> v1{1, 2.5};                             /* bad */
    std::vector<char> v2{'a', 98};
    std::vector<unsigned char> v3{1, n};                     /* bad */
    take({n});                                               /* bad */
    takes({1, d});                                           /* bad */
    point({1, d});                                           /* bad */
    c1 = {n};                                                /* bad */
    c1 = char{n};                                            /* bad */
    int *heap = new int{d};                                  /* bad */
    Point *made = new Point{1, u};                           /* bad */
    const char &ref{n};                                      /* bad */
    Bits bits{3, 4};
    short s1{bits.five}, s2{bits.nine};
    unsigned char s3{bits.five};
    unsigned char s4{bits.nine};                             /* bad */
    ToInt seventy;
    char t1{ToInt{}};
    long long t2{seventy};
    std::byte y1{200};
    std::byte y2{256};                                       /* bad */
    Tiny y3{n};                                              /* bad */
    char pick{n ? 'a' : 'b'};
    char pick2{n ? 1 : 2};                                   /* bad */
    char sum{'a' + 1};
    char sum2{c1 + 1};                                       /* bad */
    std::size_t size{sizeof(int)};
    int size2{sizeof(int)};
    float quiet{1.0 / 3.0};
}
`;

/** Checks that a program gives the wanted errors on exactly the lines marked "bad". */
const FRIEND_USE_CPP = `class Base {
    int hidden = 1;
protected:
    int kept = 2;
    int twice() const { return kept * 2; }
    static int shared;
};
int Base::shared = 3;
class Open : public Base { friend class User; friend int read(const Open &); };
class Closed : private Base { friend class User; };
class Plain : public Base {};
class User {
public:
    int good(Open &o, Closed &c) { return o.kept + o.twice() + Open::shared + c.kept + c.twice(); }
    int bad(Open &o, Base &b, Plain &p) {
        int n = 0;
        n += o.hidden; /* bad */
        n += b.kept; /* bad */
        n += p.kept; /* bad */
        n += p.twice(); /* bad */
        n += Plain::shared; /* bad */
        return n;
    }
};
int read(const Open &o) { return o.kept; }
int other(const Open &o) {
    return o.kept; /* bad */
}
int main() {
    Open o;
    Closed c;
    return User().good(o, c) + read(o);
}
`;

const ENDLESS_TEMPLATES_CPP = `struct S {};
template <typename T> T &&make();
template <typename A, typename B, typename = decltype(make<A &>() << make<B>())> /* bad */
A &&operator<<(A &&a, const B &b);
int main() {
    S s;
    s << 1; /* only the endless template is reported */
    return 0;
}
`;

const DELETED_FUNCTIONS_CPP = `void gone(int) = delete;
void gone(long);
void later(int);
void later(int) = delete; /* bad */
void never() = delete;
void never() {} /* bad */
template <typename T> void twice(T) = delete;
template <typename T> void half(T) {}
template <> void half(int) = delete;
int main() {
    gone(1); /* bad */
    gone(1L);
    twice(1); /* bad */
    half(2.0);
    half(2); /* bad */
    void (*p)(int) = gone; /* bad */
    (void)p;
    return 0;
}
`;

const LOSSY_DURATIONS_CPP = `#include <chrono>
#include <ratio>
using namespace std::chrono;
void wait(seconds);
int main() {
    seconds a = 5; /* bad */
    seconds b(5);
    milliseconds c = b;
    seconds d = c; /* bad */
    seconds e(1.5); /* bad */
    duration<double> f = c;
    minutes g = f; /* bad */
    wait(10); /* bad */
    wait(minutes(10));
    system_clock::time_point h = steady_clock::now(); /* bad */
    auto i = steady_clock::now() + steady_clock::now(); /* bad */
    auto j = steady_clock::now() + b;
    return 0;
}
`;

const UNKNOWN_SPECS_CPP = `template <typename T> constexpr int known = 0;
template <typename T> constexpr int known<T *> = 1;
template <typename T> constexpr int unknown<T *> = 1; /* bad */
template <> constexpr int unknown<int> = 2; /* bad */
int main() { return known<int *> - 1; }
`;

const AMBIGUOUS_OPERATORS_CPP = `struct Out { Out &operator<<(const void *); Out &operator<<(int); };
struct Mid : Out {};
struct Log : Mid {};
Out &operator<<(Mid &o, char);
struct Twice { void operator+(long); void operator+(unsigned); };
static int twice(int x) { return 2 * x; }
struct Sink { Sink &operator<<(const void *); };
int main() {
    Log log;
    log << 'c';
    log << 5; /* bad */
    Twice t;
    t + 1L;
    t + 1; /* bad */
    Sink s;
    s << &log;
    s << twice; /* bad */
    return 0;
}
`;

function checkBadLines(id, code, message, { WASMICCPP, OUT_DIR, fail }) {
    const p = path.join(OUT_DIR, `diag_${id}.cpp`);
    fs.writeFileSync(p, code, "utf8");
    const res = spawnSync(WASMICCPP, ["-ferror-limit=100", p, "--sysroot", "build/dist/sysroot", "-o", path.join(OUT_DIR, `diag_${id}.wasm`)], { encoding: "utf8" });
    const want = code.split("\n").flatMap((l, i) => (l.includes("/* bad */") ? [i + 1] : []));
    const got = [...res.stderr.matchAll(new RegExp(`:(\\d+):\\d+: error: (?:${message})`, "g"))].map((m) => +m[1]);
    if (res.status === 0 || got.join() !== want.join() || countSubstr(res.stderr, ": error: ") !== want.length) {
        fail(`diag_${id}: expected errors on lines ${want}, got:\n${res.stderr}`);
    }
}

/** Compiles a C++ program and gives its messages without the file name. */
function cppMessages(id, code, { WASMICCPP, OUT_DIR }, flags = []) {
    const p = path.join(OUT_DIR, `diag_${id}.cpp`);
    fs.writeFileSync(p, code, "utf8");
    const res = spawnSync(WASMICCPP, [p, "-c", "--sysroot", "build/dist/sysroot", "-o", path.join(OUT_DIR, `diag_${id}.o`), ...flags], { encoding: "utf8" });
    const lines = [...res.stderr.matchAll(/^(.*?):(\d+:\d+): ((?:error|warning|note): .*?)\r?$/gm)]
        .map(([, file, at, text]) => `${file.endsWith(`diag_${id}.cpp`) ? at : path.basename(file)}: ${text}`); // a library's lines may move
    return { status: res.status, lines };
}

/** How many steps -ftemplate-backtrace-limit shows; 0 shows them all, also those inside the library. */
const BACKTRACES = [
    { code: "template <class T> void f(T t) { t.go(); }\ntemplate <class T> void e(T t) { f(t); }\ntemplate <class T> void d(T t) { e(t); }\ntemplate <class T> void c(T t) { d(t); }\ntemplate <class T> void b(T t) { c(t); }\ntemplate <class T> void a(T t) { b(t); }\nint main() {\n    a(1);\n}\n", limit: 1, want: [
        "1:35: error: 'int' is not a class, so it has no members",
        "8:5: note: in 'a<int>', used here, 6 steps earlier"
    ] },
    { code: "template <class T> void f(T t) { t.go(); }\ntemplate <class T> void e(T t) { f(t); }\ntemplate <class T> void d(T t) { e(t); }\ntemplate <class T> void c(T t) { d(t); }\ntemplate <class T> void b(T t) { c(t); }\ntemplate <class T> void a(T t) { b(t); }\nint main() {\n    a(1);\n}\n", limit: 2, want: [
        "1:35: error: 'int' is not a class, so it has no members",
        "2:34: note: in 'f<int>', used here",
        "8:5: note: in 'a<int>', used here, 5 steps earlier"
    ] },
    { code: "template <class T> void f(T t) { t.go(); }\ntemplate <class T> void e(T t) { f(t); }\ntemplate <class T> void d(T t) { e(t); }\ntemplate <class T> void c(T t) { d(t); }\ntemplate <class T> void b(T t) { c(t); }\ntemplate <class T> void a(T t) { b(t); }\nint main() {\n    a(1);\n}\n", limit: 0, want: [
        "1:35: error: 'int' is not a class, so it has no members",
        "2:34: note: in 'f<int>', used here",
        "3:34: note: in 'e<int>', used here",
        "4:34: note: in 'd<int>', used here",
        "5:34: note: in 'c<int>', used here",
        "6:34: note: in 'b<int>', used here",
        "8:5: note: in 'a<int>', used here"
    ] },
    { code: "#include <map>\nstruct P { int x; };\nint main() {\n    std::map<P, int> m;\n    m[P()] = 1;\n}\n", limit: 0, want: [
        "5:6: error: no '<' for 'const P' and 'const P'",
        "functional: note: the error is here, inside the library",
        "__wasmicc_tree: note: in 'std::less<P>::operator()', used here",
        "__wasmicc_tree: note: in 'find_place', used here",
        "map: note: in 'add', used here",
        "map: note: in 'std::map<P, int>::try_add', used here",
        "5:6: note: in 'std::map<P, int>::operator[]', used here"
    ] },
];

function checkBacktraces(env) {
    BACKTRACES.forEach(({ code, limit, want }, i) => {
        const { lines } = cppMessages(`backtrace_${i}`, code, env, [`-ftemplate-backtrace-limit=${limit}`]);
        if (lines.join("\n") !== want.join("\n")) env.fail(`diag_backtrace_${i}: expected\n${want.join("\n")}\ngot\n${lines.join("\n")}`);
    });
}

/** Each program is valid and must give exactly these warnings. */
function checkWarnings(env) {
    CPP_WARNINGS.forEach(({ code, want }, i) => {
        const { status, lines } = cppMessages(`warning_${i}`, code, env);
        if (status !== 0 || lines.join("\n") !== want.join("\n")) {
            env.fail(`diag_warning_${i}: expected\n${want.join("\n")}\ngot\n${lines.join("\n")}`);
        }
    });
}

/** Each program must be refused with exactly these messages. */
function checkRefused(env, name, list) {
    list.forEach(({ code, want }, i) => {
        const { status, lines } = cppMessages(`${name}_${i}`, code, env);
        if (status === 0 || lines.join("\n") !== want.join("\n")) {
            env.fail(`diag_${name}_${i}: expected\n${want.join("\n")}\ngot\n${lines.join("\n")}`);
        }
    });
}

/** Every header that a message names must declare the names it is given for. */
function checkStdNames(env) {
    const rows = [...fs.readFileSync("lang/cpp/cpp_std_names.c", "utf8").matchAll(/\{ "(\w+)", ([01]), CXSTD_\w+,((?:\s*"[^"]*")+) \}/g)];
    if (rows.length < 40) env.fail(`diag_std_names: only ${rows.length} rows read`);
    rows.forEach(([, header, isGlobal, texts], i) => {
        const names = [...texts.matchAll(/"([^"]*)"/g)].map((m) => m[1]).join("").trim().split(" ");
        const uses = names.map((n) => (n === "chrono" ? "namespace use = std::chrono;" : `using std::${n};`));
        const plain = isGlobal === "1" ? `namespace plain {\n${names.map((n) => `using ::${n};`).join("\n")}\n}\n` : "";
        const { status, lines } = cppMessages(`std_names_${i}`, `#include <${header}>\nnamespace known {\n${uses.join("\n")}\n}\n${plain}int main() { return 0; }\n`, env);
        if (status !== 0) env.fail(`diag_std_names: <${header}>:\n${lines.join("\n")}`);
    });
}

/** Each program has one mistake, which must give exactly one error: its place, its text, its fix and its notes. */
function checkMistakes(env) {
    CPP_MISTAKES.forEach(({ code, message, fix, notes = [] }, i) => {
        const at = code.indexOf("@"), before = code.slice(0, at).split("\n");
        const place = `${before.length}:${before[before.length - 1].length + 1}`;
        const want = [`${place}: error: ${message}`, ...(fix ? [`${place}: note: fix: ${fix}`] : []), ...notes];
        const { status, lines } = cppMessages(`mistake_${i}`, code.replace("@", ""), env);
        if (status === 0 || lines.join("\n") !== want.join("\n")) {
            env.fail(`diag_mistake_${i}: expected\n${want.join("\n")}\ngot\n${lines.join("\n")}`);
        }
    });
}

/** Compiles C with both compilers, which must say the same; gives the status and the messages without the path. */
function cMessages(name, code, { WASMICC, WASMICCPP, OUT_DIR, fail }) {
    const file = path.join(OUT_DIR, `diag_${name}.c`);
    fs.writeFileSync(file, code, "utf8");
    const [r, pp] = [WASMICC, WASMICCPP].map((exe) => {
        const { status, stderr } = spawnSync(exe, ["-c", "--sysroot", path.resolve("build/dist/sysroot"), file, "-o", `${file}.o`], { encoding: "utf8" });
        return { status, lines: stderr.replaceAll("\r", "").split("\n").filter(Boolean).map((l) => l.replace(`${file}:`, "")) };
    });
    if (JSON.stringify(r) !== JSON.stringify(pp)) fail(`diag_${name}: wasmicc and wasmicc++ differ`);
    return r;
}

/** Checks that each mistake gives its one message, and that correct code gives none. */
function checkCMistakes(env) {
    C_MISTAKES.forEach(({ code, message, fix, warning }, i) => {
        const at = code.indexOf("@"), before = code.slice(0, at).split("\n");
        const place = `${before.length}:${before[before.length - 1].length + 1}`;
        const want = [`${place}: ${warning ? "warning" : "error"}: ${message}`, ...(fix ? [`${place}: note: fix: ${fix}`] : [])];
        const { status, lines } = cMessages(`c_mistake_${i}`, code.replace("@", ""), env);
        if ((status === 0) !== !!warning || lines.join("\n") !== want.join("\n")) {
            env.fail(`diag_c_mistake_${i}: expected\n${want.join("\n")}\ngot (${status})\n${lines.join("\n")}`);
        }
    });
    const { status, lines } = cMessages("c_correct", C_CORRECT, env);
    if (status !== 0 || lines.length > 0) env.fail(`diag_c_correct: expected no message, got (${status})\n${lines.join("\n")}`);
}

/** Checks that a standard newer than the compiler is refused, in every spelling. */
function checkNewerStandards({ WASMICC, WASMICCPP, OUT_DIR, fail }) {
    const file = path.join(OUT_DIR, "diag_newer.cpp");
    fs.writeFileSync(file, "int main() { return 0; }\n");
    for (const std of ["c++20", "c++2a", "c++23", "c++2b", "c++26", "gnu++20", "gnu++23"]) {
        for (const exe of [WASMICC, WASMICCPP]) {
            const r = spawnSync(exe, [`-std=${std}`, "-c", file, "-o", `${file}.o`], { encoding: "utf8" });
            const want = `wasmicc: error: '${std}' is newer than C++17, the newest that wasmicc++ compiles\n`;
            if (r.status === 0 || r.stderr.replaceAll("\r", "") !== want) fail(`diag_newer_${std}: got ${JSON.stringify(r.stderr)}`);
        }
    }
}

/** C programs that must be refused, or warned about, with exactly these messages. */
const C_MESSAGES = [
    { code: "struct A { char c[4000000000u]; };\nstruct B { struct A a, b; };\nint main(void) { return 0; }\n", want: ["2:28: error: struct is too large"] },
    { code: "char a[4000000000u], b[4000000000u];\nint main(void) { return a[1] + b[2]; }\n", want: ["1:22: error: the variables of this file need more than 4 GB"] },
    { code: "int v __attribute__((vector_size(16)));\nint main(void) { return 0; }\n", want: ["1:22: error: unsupported attribute: vector_size"] },
    { code: "int x __attribute__((aligned(3)));\nint main(void) { return x; }\n", want: ["1:30: error: the alignment must be a power of two"] },
    { code: "struct __attribute__((packed)) S { int a : 3; int b : 31; };\nint main(void) { return 0; }\n", want: ["1:60: error: bit-fields in a packed struct are not supported"] },
    { code: "enum E { A };\nstruct E { int x; };\nint main(void) { return A; }\n", want: ["2:8: error: this name is already a different kind of type (struct, union or enum)"] },
    { code: "#pragma pack(3)\nint main(void) { return 0; }\n", want: ["1:9: error: '#pragma pack' needs 1, 2, 4, 8 or 16"] },
    { code: "#pragma pack(pop)\n#pragma pop_macro(\"X\")\nint main(void) { return 0; }\n", want: ["1:9: warning: '#pragma pack(pop)' without a push", "2:9: warning: pop_macro without a push_macro of this name"] },
];

function checkCMessages({ WASMICC, OUT_DIR, fail }) {
    C_MESSAGES.forEach(({ code, want }, i) => {
        const p = path.join(OUT_DIR, `diag_c_${i}.c`);
        fs.writeFileSync(p, code, "utf8");
        const res = spawnSync(WASMICC, ["-c", p, "-o", p.replace(/c$/, "o")], { encoding: "utf8" });
        const lines = [...res.stderr.matchAll(/:(\d+:\d+: (?:error|warning|note): .*?)\r?$/gm)].map((l) => l[1]);
        if (lines.join("\n") !== want.join("\n") || (res.status === 0) !== want.every((l) => l.includes(": warning: "))) {
            fail(`diag_c_${i}: expected\n${want.join("\n")}\ngot (status ${res.status})\n${res.stderr}`);
        }
    });
}

export async function runDiagTests({ WASMICC, WASMICCPP, OUT_DIR, fail }) {
    checkCMistakes({ WASMICC, WASMICCPP, OUT_DIR, fail });
    checkNewerStandards({ WASMICC, WASMICCPP, OUT_DIR, fail });
    checkCMessages({ WASMICC, OUT_DIR, fail });
    checkMistakes({ WASMICCPP, OUT_DIR, fail });
    checkBacktraces({ WASMICCPP, OUT_DIR, fail });
    checkWarnings({ WASMICCPP, OUT_DIR, fail });
    checkRefused({ WASMICCPP, OUT_DIR, fail }, "repeat", CPP_REPEATS);
    checkRefused({ WASMICCPP, OUT_DIR, fail }, "unsupported", CPP_UNSUPPORTED);
    checkStdNames({ WASMICCPP, OUT_DIR, fail });
    {
        const { lines } = cppMessages("cpp_macro", "#define ADD(x) ((x) + unknown_sym)\nint main() {\n    return ADD(1);\n}\n", { WASMICCPP, OUT_DIR });
        const want = ["3:12: error: use of undeclared identifier 'unknown_sym'", "1:23: note: expanded from macro defined here"];
        if (lines.join() !== want.join()) fail(`diag_cpp_macro: expected ${want.join()}, got ${lines.join()}`);
    }
    checkBadLines("private_use", PRIVATE_USE_CPP, "'[^']+' is private in '(?:Inner|Shelf)'", { WASMICCPP, OUT_DIR, fail });
    checkBadLines("friend_use", FRIEND_USE_CPP, "'[^']+' is (?:private|protected) in 'Base'", { WASMICCPP, OUT_DIR, fail });
    checkBadLines("union_use", UNION_USE_CPP, "'Bare' has no constructor without arguments|this constructor of 'Kept' is deleted", { WASMICCPP, OUT_DIR, fail });
    checkBadLines("constant_args", CONSTANT_ARGS_CPP, "a template argument must be a constant", { WASMICCPP, OUT_DIR, fail });
    checkBadLines("narrow_values", NARROW_VALUES_CPP, "a value in braces must fit", { WASMICCPP, OUT_DIR, fail });
    checkBadLines("narrow_lists", NARROW_LISTS_CPP, "a value in braces must fit", { WASMICCPP, OUT_DIR, fail });
    checkBadLines("endless_templates", ENDLESS_TEMPLATES_CPP, "template instantiation depth exceeds", { WASMICCPP, OUT_DIR, fail });
    checkBadLines("deleted_functions", DELETED_FUNCTIONS_CPP, "a function can only be deleted where|a deleted function cannot have|'(?:gone|twice|half)' is deleted|use of a deleted function", { WASMICCPP, OUT_DIR, fail });
    checkBadLines("lossy_durations", LOSSY_DURATIONS_CPP, "cannot convert '.*' to 'std::chrono::|no constructor of 'std::chrono::seconds' takes \\(double\\)|no '\\+' for 'std::chrono::time_point<", { WASMICCPP, OUT_DIR, fail });
    checkBadLines("unknown_specs", UNKNOWN_SPECS_CPP, "no variable template named 'unknown' was declared", { WASMICCPP, OUT_DIR, fail });
    checkBadLines("ambiguous_operators", AMBIGUOUS_OPERATORS_CPP, "more than one 'operator(?:<<|\\+)' fits this call|no '<<' for 'Sink' and 'int \\(int\\)'", { WASMICCPP, OUT_DIR, fail });
    // 1. Macro expansion backtrace: use site + definition site note (FR-DIAG-02)
    {
        const p = path.join(OUT_DIR, "diag_macro_bt.c");
        fs.writeFileSync(
            p,
            "#define BAD_ADD(x) ((x) + unknown_sym)\nint f(int a) {\n    return BAD_ADD(a);\n}\n",
            "utf8"
        );
        const res = spawnSync(WASMICC, [p, "-o", path.join(OUT_DIR, "diag_macro_bt.wasm")], { encoding: "utf8" });
        if (res.status === 0) {
            fail("diag_macro_bt: expected failure");
        } else if (!res.stderr.includes(":3:12: error: use of undeclared identifier 'unknown_sym'") ||
                   !res.stderr.includes(":1:27: note: expanded from macro defined here")) {
            fail(`diag_macro_bt: expected use site :3:12 and def site :1:27 note, got:\n${res.stderr}`);
        }
    }

    // 2. Actionable fix on missing ';' reported on the ACTUAL line (FR-DIAG-03) + 0 cascades (FR-DIAG-05)
    {
        const p = path.join(OUT_DIR, "diag_missing_semi.c");
        fs.writeFileSync(
            p,
            "int f(void) {\n    int x = 1\n    int y = 2;\n    return x + y;\n}\n",
            "utf8"
        );
        const res = spawnSync(WASMICC, [p, "-o", path.join(OUT_DIR, "diag_missing_semi.wasm")], { encoding: "utf8" });
        if (res.status === 0) {
            fail("diag_missing_semi: expected failure");
        } else {
            const errCount = countSubstr(res.stderr, ": error: ");
            if (errCount !== 1) {
                fail(`diag_missing_semi: expected exactly 1 error (no cascade), got ${errCount}:\n${res.stderr}`);
            } else if (!res.stderr.includes(":2:14: error: expected ';' after declaration") ||
                       !res.stderr.includes("note: fix: insert ';'")) {
                fail(`diag_missing_semi: expected :2:14 and fix note, got:\n${res.stderr}`);
            }
        }
    }

    // 3. Single-mistake zero-cascade corpus (FR-DIAG-05)
    const singleMistakes = [
        { name: "missing_expr_rhs", code: "int f(void) {\n    int x = ;\n    return 0;\n}\n" },
        { name: "missing_rparen", code: "int f(int a) {\n    return (a + 1;\n}\n" },
        { name: "undeclared_var", code: "int f(void) {\n    return missing_v + 1;\n}\n" },
        { name: "bad_member", code: "struct S { int x; };\nint f(void) {\n    struct S s;\n    return s.y;\n}\n" },
        { name: "bad_top_decl", code: "123 invalid decl;\nint ok(void) { return 1; }\n" },
    ];
    for (const sm of singleMistakes) {
        const p = path.join(OUT_DIR, `diag_sm_${sm.name}.c`);
        fs.writeFileSync(p, sm.code, "utf8");
        const res = spawnSync(WASMICC, [p, "-o", path.join(OUT_DIR, `diag_sm_${sm.name}.wasm`)], { encoding: "utf8" });
        const errCount = countSubstr(res.stderr, ": error: ");
        if (res.status === 0 || errCount !== 1) {
            fail(`diag_sm_${sm.name}: expected exactly 1 error, got ${errCount}:\n${res.stderr}`);
        }
    }

    // 4. Multi-error recovery & configurable error limit (FR-DIAG-04)
    {
        const p = path.join(OUT_DIR, "diag_multi25.c");
        let code = "int f(void) {\n    int s = 0;\n";
        for (let i = 0; i < 25; i++) {
            code += `    s += bad_${i};\n`;
        }
        code += "    return s;\n}\n";
        fs.writeFileSync(p, code, "utf8");

        const res20 = spawnSync(WASMICC, [p, "-o", path.join(OUT_DIR, "diag_m20.wasm")], { encoding: "utf8" });
        const c20 = countSubstr(res20.stderr, ": error: ");
        if (res20.status === 0 || c20 !== 20) {
            fail(`diag_multi25 default limit: expected 20 errors, got ${c20}`);
        }

        const res5 = spawnSync(WASMICC, ["-ferror-limit=5", p, "-o", path.join(OUT_DIR, "diag_m5.wasm")], { encoding: "utf8" });
        const c5 = countSubstr(res5.stderr, ": error: ");
        if (res5.status === 0 || c5 !== 5) {
            fail(`diag_multi25 -ferror-limit=5: expected 5 errors, got ${c5}`);
        }
    }

    // 5. Semantic warnings (FR-DIAG-06)
    {
        const p = path.join(OUT_DIR, "diag_warnings.c");
        fs.writeFileSync(
            p,
            `int *ret_local_ptr(void) {
    int x = 5;
    return &x;
}
int *ret_local_arr(void) {
    int a[4] = {0};
    return a;
}
int use_uninit(void) {
    int u;
    return u + 1;
}
int missing_ret(int cond) {
    if (cond) return 1;
}
int ok_all_paths(int cond) {
    int v;
    if (cond) v = 1; else v = 2;
    return v;
}
_Noreturn void ok_noreturn(void) {
    __builtin_trap();
}
void exit(int);
int ok_else_returns(int k) {
    int w;
    if (k == 1) w = 8;
    else if (k == 4) w = 2;
    else return -1;
    return w;
}
int ok_forever(int n) {
    for (;;) { if (n > 9) return n; ++n; }
}
int ok_while_one(int n) {
    while (1) { if (n-- == 0) return 3; }
}
int ok_exit_end(int n) {
    if (n) return 1;
    exit(2);
}
int ok_switch_all(int n) {
    switch (n) { case 0: return 1; default: return 2; }
}
int bad_loop_break(int n) {
    for (;;) { if (n) break; }
}
int bad_switch_no_default(int n) {
    switch (n) { case 0: return 1; case 1: return 2; }
}
int bad_switch_break(int n) {
    switch (n) { case 0: break; default: return 2; }
}
`,
            "utf8"
        );
        const res = spawnSync(WASMICC, [p, "-o", path.join(OUT_DIR, "diag_warnings.wasm")], { encoding: "utf8" });
        if (res.status !== 0) {
            fail(`diag_warnings: expected compilation to succeed with warnings, got status=${res.status}\n${res.stderr}`);
        } else {
            const addrWarns = countSubstr(res.stderr, "warning: returning address of local variable");
            const uninitWarns = countSubstr(res.stderr, "warning: variable 'u' is uninitialized when used here");
            const retWarns = countSubstr(res.stderr, "warning: non-void function does not return a value in all control paths");
            if (addrWarns !== 2) fail(`diag_warnings: expected 2 local-addr warnings, got ${addrWarns}\n${res.stderr}`);
            if (uninitWarns !== 1) fail(`diag_warnings: expected 1 uninit warning, got ${uninitWarns}\n${res.stderr}`);
            if (retWarns !== 4) fail(`diag_warnings: expected 4 missing-return warnings, got ${retWarns}\n${res.stderr}`);
        }
    }
}
