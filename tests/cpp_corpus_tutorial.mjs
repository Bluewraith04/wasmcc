// T series: C++ tutorial topic checks (written for this project; Stages 2-4 use printf/scanf).
const c = String.raw;
const AREA = "C++ tutorial (T series)";
const tut = (o) => ({
    lang: "cpp", area: AREA,
    status: (o.stage >= 2 && o.stage <= 10) ? "supported" : "limitation",
    ...o,
});

export const CPP_TUTORIAL = [
    // ---------------------------------------------------------------- Stage 2: C-compatible core
    tut({
        id: "t_hello_printf", stage: 2, title: "T01: First C++ program with printf",
        note: "not parsed yet (<stdio.h> / C++ core)",
        code: c`#include <stdio.h>
int main() {
    printf("Hello, wasmicc++!\n");
    return 0;
}
`,
    }),
    tut({
        id: "t_variables_scalars", stage: 2, title: "T02: Scalar types, bool, and sizeof",
        note: "not parsed yet / wrong value types",
        code: c`#include <stdio.h>
int main() {
    bool b = true;
    char ch = 'A';
    short s = -12;
    int i = 100;
    unsigned u = 4000000000u;
    long long ll = 5000000000LL;
    float f = 1.5f;
    double d = 2.25;
    printf("%d %c %d %d %u %lld %.1f %.2f %zu\n",
           (int)b, ch, (int)s, i, u, ll, (double)f, d, sizeof(char));
    return 0;
}
`,
    }),
    tut({
        id: "t_operators_all", stage: 2, title: "T03: Arithmetic, bitwise, compound assignment, ?: and comma",
        note: "not parsed yet (%= / <<=)",
        code: c`#include <stdio.h>
int main() {
    int a = 25;
    a %= 7;
    a <<= 2;
    a += 3;
    int b = (a > 10) ? (a - 5) : (a + 5);
    int c = (b += 1, b * 2);
    printf("%d %d %d %d\n", a, b, c, (6 & 3) | (1 << 4));
    return 0;
}
`,
    }),
    tut({
        id: "t_if_else_init", stage: 2, title: "T04: if/else with condition declaration and switch",
        note: "not parsed yet (declaration in if condition)",
        code: c`#include <stdio.h>
static int classify(int v) {
    if (int r = v % 3) {
        switch (r) {
        case 1: return 10;
        case 2: return 20;
        default: return 30;
        }
    } else {
        return 0;
    }
}
int main() {
    printf("%d %d %d\n", classify(6), classify(7), classify(8));
    return 0;
}
`,
    }),
    tut({
        id: "t_loops_flow", stage: 2, title: "T05: for/while/do-while, break, continue, goto",
        note: "not parsed yet",
        code: c`#include <stdio.h>
int main() {
    int sum = 0;
    for (int i = 0; i < 10; i++) {
        if (i % 2 == 0) continue;
        if (i > 7) break;
        sum += i;
    }
    int k = 0;
    do { k++; } while (k < 0);
    if (sum > 0) goto done;
    sum = -1;
done:
    printf("%d %d\n", sum, k);
    return 0;
}
`,
    }),
    tut({
        id: "t_functions_recursion", stage: 2, title: "T06: Functions, inline, and recursion",
        note: "not parsed yet",
        code: c`#include <stdio.h>
inline int sq(int x) { return x * x; }
static int fact(int n) { return n <= 1 ? 1 : n * fact(n - 1); }
int main() {
    printf("%d %d\n", sq(6), fact(6));
    return 0;
}
`,
    }),
    tut({
        id: "t_arrays_1d_2d", stage: 2, title: "T07: 1D/2D arrays and C strings",
        note: "not parsed yet",
        code: c`#include <stdio.h>
static int sum2d(int a[2][3]) {
    int s = 0;
    for (int i = 0; i < 2; i++)
        for (int j = 0; j < 3; j++) s += a[i][j];
    return s;
}
int main() {
    int m[2][3] = { { 1, 2, 3 }, { 4, 5, 6 } };
    const char *msg = "abc";
    printf("%d %s %c\n", sum2d(m), msg, msg[1]);
    return 0;
}
`,
    }),
    tut({
        id: "t_pointers_arith", stage: 2, title: "T08: Pointers, pointer arithmetic, and explicit void* cast",
        note: "not parsed yet",
        code: c`#include <stdio.h>
int main() {
    int arr[4] = { 10, 20, 30, 40 };
    void *vp = arr;
    int *p = (int *)vp;
    printf("%d %d %ld\n", *p, *(p + 2), (long)((p + 3) - p));
    return 0;
}
`,
    }),
    tut({
        id: "t_struct_enum_c", stage: 2, title: "T09: struct and enum tag names as types",
        note: "not parsed yet",
        code: c`#include <stdio.h>
struct Point { int x; int y; };
enum Color { RED = 1, GREEN = 4, BLUE = 9 };
static int dot(Point a, Point b) { return a.x * b.x + a.y * b.y; }
int main() {
    Point p = { 3, 4 };
    Point q = { 2, 5 };
    Color c = GREEN;
    printf("%d %d\n", dot(p, q), (int)c);
    return 0;
}
`,
    }),
    tut({
        id: "t_stdin_scanf", stage: 2, title: "T10: Reading stdin with scanf",
        note: "not parsed yet",
        stdin: "17 25\n",
        code: c`#include <stdio.h>
int main() {
    int a = 0, b = 0;
    if (scanf("%d %d", &a, &b) == 2) {
        printf("%d\n", a + b);
    }
    return 0;
}
`,
    }),
    tut({
        id: "t_multifile_cpp", stage: 2, title: "T11: Multi-file C++ compilation and mangled linkage",
        note: "not parsed yet",
        files: {
            "math_helper.cpp": c`int add_scaled(int a, int b) { return a + b * 10; }
`,
        },
        code: c`#include <stdio.h>
int add_scaled(int a, int b);
int main() {
    printf("%d\n", add_scaled(7, 4));
    return 0;
}
`,
    }),
    tut({
        id: "t_user_variadic", stage: 2, title: "T11b: C-style variadic function in C++ (<stdarg.h>)",
        note: "not parsed yet",
        code: c`#include <stdio.h>
#include <stdarg.h>
static int sum_v(int n, ...) {
    va_list ap;
    va_start(ap, n);
    int s = 0;
    for (int i = 0; i < n; i++) s += va_arg(ap, int);
    va_end(ap);
    return s;
}
int main() {
    printf("%d\n", sum_v(4, 10, 20, 30, 40));
    return 0;
}
`,
    }),

    // ---------------------------------------------------------------- Stage 3: Declarations, scopes and simple types
    tut({
        id: "t_ns_nested_anon", stage: 3, title: "T12: Namespaces (nested, anonymous, inline, alias, using)",
        code: c`#include <stdio.h>
namespace { int secret = 5; }
namespace outer::inner {
    inline namespace v1 { int val() { return 10 + secret; } }
}
namespace oi = outer::inner;
int main() {
    using oi::val;
    printf("%d\n", val());
    return 0;
}
`,
    }),
    tut({
        id: "t_references_const", stage: 3, title: "T13: Lvalue references, reference params, and const T&",
        code: c`#include <stdio.h>
static void swap_i(int &a, int &b) { int t = a; a = b; b = t; }
static int read_cr(const int &x) { return x + 1; }
int main() {
    int x = 3, y = 9;
    swap_i(x, y);
    printf("%d %d %d\n", x, y, read_cr(41));
    return 0;
}
`,
    }),
    tut({
        id: "t_enum_class", stage: 3, title: "T14: enum class with fixed underlying type",
        code: c`#include <stdio.h>
enum class Dir : unsigned char { N = 1, E = 2, S = 3, W = 4 };
int main() {
    Dir d = Dir::S;
    printf("%u %zu\n", (unsigned)d, sizeof(Dir));
    return 0;
}
`,
    }),
    tut({
        id: "t_casts_all", stage: 3, title: "T15: static_cast, const_cast, reinterpret_cast, functional cast",
        code: c`#include <stdio.h>
int main() {
    int x = 7;
    const int *cp = &x;
    int *mp = const_cast<int *>(cp);
    *mp = 9;
    double d = static_cast<double>(x) + double(1);
    unsigned long addr = reinterpret_cast<unsigned long>(mp);
    printf("%d %.1f %d\n", x, d, addr != 0ul ? 1 : 0);
    return 0;
}
`,
    }),
    tut({
        id: "t_nullptr_auto_alias", stage: 3, title: "T16: nullptr, auto, and using type aliases",
        code: c`#include <stdio.h>
using i64 = long long;
int main() {
    int *p = nullptr;
    auto a = 42;
    i64 big = 3000000000LL;
    printf("%d %d %lld\n", p == nullptr ? 1 : 0, a, big);
    return 0;
}
`,
    }),
    tut({
        id: "t_default_args", stage: 3, title: "T17: Default function arguments",
        code: c`#include <stdio.h>
static int step(int base, int delta = 5, int scale = 2) {
    return (base + delta) * scale;
}
int main() {
    printf("%d %d %d\n", step(3), step(3, 1), step(3, 1, 4));
    return 0;
}
`,
    }),
    tut({
        id: "t_literals_raw_bin", stage: 3, title: "T18: Digit separators, 0b literals, and raw strings",
        code: c`#include <stdio.h>
int main() {
    int b = 0b1010'0101;
    int m = 1'000'000;
    const char *r = R"(a\nb)";
    printf("%d %d %s\n", b, m, r);
    return 0;
}
`,
    }),
    tut({
        id: "t_constexpr_static_assert", stage: 3, title: "T19: constexpr variables and static_assert",
        code: c`#include <stdio.h>
constexpr int N = 4 * 5;
static_assert(N == 20, "N must be 20");
static_assert(sizeof(int) == 4);
int main() {
    int arr[N];
    arr[0] = 77;
    printf("%d %zu\n", arr[0], sizeof(arr));
    return 0;
}
`,
    }),
    tut({
        id: "t_inline_multifile", stage: 3, title: "T19b: inline functions and inline variables across translation units",
        files: {
            "other.cpp": c`inline int shared_var = 17;
inline int helper_fn(int x) { return x + shared_var; }
int get_from_other() { return helper_fn(3); }
`,
        },
        code: c`#include <stdio.h>
inline int shared_var = 17;
inline int helper_fn(int x) { return x + shared_var; }
int get_from_other();
int main() {
    printf("%d %d %d\n", shared_var, helper_fn(5), get_from_other());
    return 0;
}
`,
    }),
    tut({
        id: "t_using_reopen", stage: 3, title: "T19c: Reopened namespaces and using namespace directive",
        code: c`#include <stdio.h>
namespace math { int add(int a, int b) { return a + b; } }
namespace math { int mul(int a, int b) { return a * b; } }
int main() {
    using namespace math;
    printf("%d %d\n", add(3, 4), mul(3, 4));
    return 0;
}
`,
    }),

    // ---------------------------------------------------------------- Stage 4: Classes
    tut({
        id: "t_class_access_this", stage: 4, title: "T20: Classes, access control, this, const & static members",
        code: c`#include <stdio.h>
class Box {
    int w_;
public:
    static int count;
    Box(int w) : w_(w) { count++; }
    int width() const { return this->w_; }
};
int Box::count = 0;
int main() {
    Box a(3), b(7);
    printf("%d %d %d\n", a.width(), b.width(), Box::count);
    return 0;
}
`,
    }),
    tut({
        id: "t_ctors_init_list", stage: 4, title: "T21: Constructors, delegating ctors, member init lists",
        code: c`#include <stdio.h>
struct Pair {
    int a;
    int b;
    Pair(int x, int y) : a(x), b(y) {}
    Pair(int x) : Pair(x, x * 2) {}
};
int main() {
    Pair p(5);
    printf("%d %d\n", p.a, p.b);
    return 0;
}
`,
    }),
    tut({
        id: "t_dtor_scope_exits", stage: 4, title: "T22: Destructors at block, break, continue, return exits",
        code: c`#include <stdio.h>
struct Log {
    int id;
    Log(int i) : id(i) { printf("+%d ", id); }
    ~Log() { printf("-%d ", id); }
};
static int run_case() {
    Log a(1);
    for (int i = 0; i < 2; i++) {
        Log b(10 + i);
        if (i == 0) continue;
        break;
    }
    return 0;
}
int main() {
    run_case();
    printf("\n");
    return 0;
}
`,
    }),
    tut({
        id: "t_new_delete_array", stage: 4, title: "T23: new/delete and new[]/delete[] with destructors",
        code: c`#include <stdio.h>
struct Item {
    int v;
    Item() : v(7) { printf("C"); }
    ~Item() { printf("D"); }
};
int main() {
    Item *p = new Item();
    Item *arr = new Item[3];
    printf(" %d %d ", p->v, arr[2].v);
    delete p;
    delete[] arr;
    printf("\n");
    return 0;
}
`,
    }),
    tut({
        id: "t_global_static_init", stage: 4, title: "T24: Global and function-local static init/fini order",
        code: c`#include <stdio.h>
struct Trace {
    int id;
    Trace(int i) : id(i) { printf("+%d ", id); }
    ~Trace() { printf("-%d ", id); }
};
Trace g1(1);
static int once_val() {
    static Trace local_t(2);
    return local_t.id;
}
int main() {
    printf("main:%d:%d ", once_val(), once_val());
    return 0;
}
`,
    }),

    // ---------------------------------------------------------------- Stage 5: Overloading and operators
    tut({
        id: "t_overload_conv", stage: 5, title: "T25: Overload resolution and user-defined conversions",
        code: c`#include <stdio.h>
struct Boxed {
    int v;
    Boxed(int x) : v(x) {}
    operator int() const { return v * 10; }
};
static const char *tag(int) { return "i"; }
static const char *tag(double) { return "d"; }
static const char *tag(const char *) { return "s"; }
static int unbox(int x) { return x + 1; }
int main() {
    Boxed b(4);
    int k = b;
    printf("%s %s %s %d %d\n", tag(1), tag(2.5f), tag("hi"), k, unbox(b));
    return 0;
}
`,
    }),
    tut({
        id: "t_ops_functor_sub", stage: 5, title: "T26: Operator overloading (+, ==, [], (), ++, ->)",
        code: c`#include <stdio.h>
struct Arr2 {
    int d[2];
    int &operator[](int i) { return d[i]; }
    int operator[](int i) const { return d[i]; }
    int operator()(int mul) const { return (d[0] + d[1]) * mul; }
    Arr2 operator+(const Arr2 &o) const { return { d[0] + o.d[0], d[1] + o.d[1] }; }
    Arr2 &operator++() { ++d[0]; return *this; }
    Arr2 operator++(int) { Arr2 c = *this; ++d[1]; return c; }
};
struct PtrWrap {
    Arr2 *p;
    Arr2 *operator->() const { return p; }
};
int main() {
    Arr2 a{ 1, 2 }, b{ 3, 4 };
    Arr2 c = a + b;
    c[0] = 10;
    PtrWrap pw{ &c };
    Arr2 old = c++;
    ++(*pw.operator->());
    printf("%d %d %d %d\n", pw->d[0], pw->d[1], old[1], c(3));
    return 0;
}
`,
    }),
    tut({
        id: "t_adl_stream_ops", stage: 5, title: "T27: Argument-dependent lookup and chained operator<<",
        code: c`#include <stdio.h>
namespace geom {
    struct Pt { int x, y; };
    int mag2(Pt p) { return p.x * p.x + p.y * p.y; }
    Pt operator+(Pt a, Pt b) { return { a.x + b.x, a.y + b.y }; }
}
struct Log {
    Log &operator<<(int v) { printf("[%d]", v); return *this; }
    Log &operator<<(const char *s) { printf("%s", s); return *this; }
};
int main() {
    geom::Pt p{ 3, 4 }, q{ 1, 2 };
    Log out;
    out << mag2(p) << " " << (p + q).x << "\n";
    return 0;
}
`,
    }),
    tut({
        id: "t_addr_overload_refqual", stage: 5, title: "T28: Address of overloaded function and & / const ref-qualifiers",
        code: c`#include <stdio.h>
static int bump(int x) { return x + 1; }
static double bump(double x) { return x + 0.5; }
struct Cell {
    int v;
    int get() & { return v; }
    int get() const & { return v + 100; }
};
int main() {
    int (*pi)(int) = &bump;
    double (*pd)(double) = &bump;
    Cell c{ 7 };
    const Cell cc{ 7 };
    printf("%d %.1f %d %d\n", pi(5), pd(2.0), c.get(), cc.get());
    return 0;
}
`,
    }),
    tut({
        id: "t_inheritance_access_using", stage: 6, title: "T29: Base::using re-exposure, protected members, and qualified base call",
        code: c`#include <stdio.h>
struct Animal {
    int legs;
    Animal(int l) : legs(l) {}
    virtual int sound() const { return legs; }
    int greet(int x) const { return legs + x; }
protected:
    int tag() const { return 7; }
};
class Dog : private Animal {
public:
    using Animal::legs;
    Dog() : Animal(4) {}
    int greet(int a, int b) const { return a + b + tag(); }
    using Animal::greet;
    int base_sound() const { return Animal::sound(); }
};
int main() {
    Dog d;
    printf("%d %d %d %d\n", d.legs, d.greet(10), d.greet(2, 3), d.base_sound());
    return 0;
}
`,
    }),
    tut({
        id: "t_virtual_nonpoly_base", stage: 6, title: "T30: Derived class adding virtual methods onto non-polymorphic base",
        code: c`#include <stdio.h>
struct PlainBase {
    int id;
    PlainBase(int i) : id(i) {}
    int get_id() const { return id; }
};
struct PolyMid : PlainBase {
    int extra;
    PolyMid(int i, int e) : PlainBase(i), extra(e) {}
    virtual int score() const { return id * 10 + extra; }
    virtual ~PolyMid() {}
};
struct PolyLeaf final : PolyMid {
    PolyLeaf(int i, int e) : PolyMid(i, e) {}
    int score() const override { return get_id() * 100 + extra; }
};
int main() {
    PolyLeaf leaf(3, 7);
    PolyMid *pm = &leaf;
    PlainBase *pb = &leaf;
    PolyLeaf *back = static_cast<PolyLeaf *>(pb);
    int PlainBase::*mp = &PlainBase::id;
    int PolyLeaf::*dp = mp;
    printf("%d %d %d %d\n", pm->score(), pb->get_id(), back->score(), leaf.*dp);
    return 0;
}
`,
    }),
    tut({
        id: "t_virtual_dtor_array_delete", stage: 6, title: "T31: Virtual destructor via base pointer and implicit derived dtor",
        code: c`#include <stdio.h>
struct Trace {
    int k;
    Trace(int v) : k(v) { printf("+T%d ", k); }
    ~Trace() { printf("-T%d ", k); }
};
struct Node {
    virtual int val() const = 0;
    virtual ~Node() { printf("~Node "); }
};
struct Leaf : Node {
    Trace t;
    Leaf(int v) : t(v) { printf("+Leaf "); }
    int val() const override { return t.k * 2; }
};
int main() {
    Node *n = new Leaf(5);
    printf("%d ", n->val());
    delete n;
    printf("\n");
    return 0;
}
`,
    }),
    tut({
        id: "t_memptr_virtual", stage: 6, title: "T32: Pointer to virtual member function dispatched on base pointer",
        code: c`#include <stdio.h>
struct Op {
    int k;
    Op(int v) : k(v) {}
    virtual int apply(int x) const { return x + k; }
    int plain(int x) const { return x - k; }
};
struct MulOp : Op {
    MulOp(int v) : Op(v) {}
    int apply(int x) const override { return x * k; }
};
int main() {
    int (Op::*vf)(int) const = &Op::apply;
    int (Op::*nf)(int) const = &Op::plain;
    MulOp m(6);
    Op *p = &m;
    printf("%d %d\n", (p->*vf)(7), (p->*nf)(10));
    return 0;
}
`,
    }),
    // ---------------------------------------------------------------- Stage 7: Value semantics
    tut({
        id: "t_rvalue_move_semantics", stage: 7, title: "T33: Rvalue references, move constructor and move assignment",
        code: c`#include <stdio.h>
struct Box {
    static int copies, moves;
    int v;
    explicit Box(int x = 0) : v(x) {}
    Box(const Box &o) : v(o.v) { ++copies; }
    Box(Box &&o) : v(o.v) { o.v = -1; ++moves; }
    Box &operator=(const Box &o) { v = o.v; ++copies; return *this; }
    Box &operator=(Box &&o) { v = o.v; o.v = -1; ++moves; return *this; }
};
int Box::copies = 0, Box::moves = 0;
static int classify(int &x) { return x + 10; }
static int classify(int &&x) { return x + 100; }
int main() {
    int a = 5;
    Box b1(7), b2(b1), b3(static_cast<Box &&>(b1));
    b2 = b3;
    b3 = static_cast<Box &&>(b2);
    printf("%d %d | %d %d %d | %d %d\n",
           classify(a), classify(5), b1.v, b2.v, b3.v, Box::copies, Box::moves);
    return 0;
}
`,
    }),
    tut({
        id: "t_copy_elision_nrvo", stage: 7, title: "T34: Guaranteed copy elision, NRVO, and defaulted/deleted members",
        code: c`#include <stdio.h>
struct Meter {
    static int ctors, copies, moves, dtors;
    int v;
    Meter(int x = 0) : v(x) { ++ctors; }
    Meter(const Meter &o) : v(o.v) { ++copies; }
    Meter(Meter &&o) : v(o.v) { o.v = -1; ++moves; }
    ~Meter() { ++dtors; }
};
int Meter::ctors = 0, Meter::copies = 0, Meter::moves = 0, Meter::dtors = 0;
struct Pair { Meter a, b; };
struct MoveOnly {
    int v;
    explicit MoveOnly(int x) : v(x) {}
    MoveOnly(const MoveOnly &) = delete;
    MoveOnly &operator=(const MoveOnly &) = delete;
    MoveOnly(MoveOnly &&o) : v(o.v) { o.v = 0; }
    MoveOnly &operator=(MoveOnly &&o) = default;
};
static Meter make_prvalue(int x) { return Meter(x); }
static Meter make_nrvo(int x) { Meter m(x + 1); return m; }
int main() {
    {
        Meter x = make_prvalue(10);
        Meter y = make_nrvo(20);
        Pair p1{ Meter(1), Meter(2) };
        Pair p2 = static_cast<Pair &&>(p1);
        MoveOnly m1(42);
        MoveOnly m2 = static_cast<MoveOnly &&>(m1);
        MoveOnly m3(0);
        m3 = static_cast<MoveOnly &&>(m2);
        printf("%d %d %d %d | %d %d %d\n",
               x.v, y.v, p2.a.v, p2.b.v, m1.v, m2.v, m3.v);
    }
    printf("%d %d %d %d\n", Meter::ctors, Meter::copies, Meter::moves, Meter::dtors);
    return 0;
}
`,
    }),
    tut({
        id: "t_ref_qualifiers", stage: 7, title: "T35: Ref-qualified member overloads (&, const &, &&)",
        code: c`#include <stdio.h>
struct Text {
    const char *s;
    const char *tag() & { return "lval"; }
    const char *tag() const & { return "clval"; }
    const char *tag() && { return "rval"; }
};
static Text make_text() { return Text{ "ok" }; }
int main() {
    Text t{ "a" };
    const Text ct{ "b" };
    printf("%s %s %s\n", t.tag(), ct.tag(), make_text().tag());
    return 0;
}
`,
    }),
    // ---------------------------------------------------------------- Stage 8: Templates
    tut({
        id: "t_func_templates_basic", stage: 8, title: "T36: Function templates, deduction, overloads, and explicit args",
        code: c`#include <stdio.h>
template <typename T> T add_t(T a, T b) { return a + b; }
template <typename R, typename A, typename B> R widen_add(A a, B b) { return (R)a + (R)b; }
template <typename T> const char *pick(T) { return "tmpl"; }
static const char *pick(long) { return "long"; }
template <typename T, int N> int arr_count(T (&)[N]) { return N; }
int main() {
    int xs[5] = { 1, 2, 3, 4, 5 };
    printf("%d %.2f %.2f %s %s %d\n",
           add_t(3, 4), add_t(1.25, 2.5), widen_add<double>(2, 0.75),
           pick(1L), pick(1.0), arr_count(xs));
    return 0;
}
`,
    }),
    tut({
        id: "t_class_templates_nested_rshift", stage: 8, title: "T37: Class templates, >> splitting, defaults, and static members",
        code: c`#include <stdio.h>
template <typename T, int N = 3> struct VecN {
    T data[N];
    static int created;
    int len() const { return N; }
    T sum() const { T s = 0; for (int i = 0; i < N; ++i) s += data[i]; return s; }
};
template <typename T, int N> int VecN<T, N>::created = 0;
template <typename T> struct Wrap { T val; };
int main() {
    VecN<int> a{ { 2, 4, 6 } };
    VecN<Wrap<int>> nested{ { { 1 }, { 2 }, { 3 } } };
    VecN<int, 2>::created += 5;
    printf("%d %d %d %d\n", a.len(), a.sum(), nested.data[2].val, VecN<int, 2>::created);
    return 0;
}
`,
    }),
    tut({
        id: "t_template_specializations", stage: 8, title: "T38: Explicit and partial template specialization",
        code: c`#include <stdio.h>
template <typename T> struct Trait { static const int rank = 1; static const char *label() { return "primary"; } };
template <typename T> struct Trait<T *> { static const int rank = 2; static const char *label() { return "ptr"; } };
template <typename T> struct Trait<const T> { static const int rank = 3; static const char *label() { return "const"; } };
template <> struct Trait<double> { static const int rank = 9; static const char *label() { return "double"; } };
template <typename T> static int id_code(T) { return 10; }
template <> int id_code<bool>(bool) { return 99; }
int main() {
    printf("%d %s | %d %s | %d %s | %d %s | %d %d\n",
           Trait<int>::rank, Trait<int>::label(),
           Trait<char *>::rank, Trait<char *>::label(),
           Trait<const long>::rank, Trait<const long>::label(),
           Trait<double>::rank, Trait<double>::label(),
           id_code(5), id_code(true));
    return 0;
}
`,
    }),
    tut({
        id: "t_member_templates_dependent", stage: 8, title: "T39: Member templates, dependent typename, and template params",
        code: c`#include <stdio.h>
template <typename T> struct Holder {
    struct Entry { T x; };
    T base;
    template <typename U> U scale(U k) const { return (U)base * k; }
    typename Holder<T>::Entry boxed(T d) const { return Entry{ base + d }; }
};
template <typename T> struct Cell { T item; };
template <template <typename> class Box, typename T> struct Adapter {
    Box<T> box;
    T get() const { return box.item; }
};
int main() {
    Holder<int> h{ 7 };
    Adapter<Cell, int> ad{ { 19 } };
    printf("%d %.1f %d %d\n", h.scale<int>(3), h.scale(1.5), h.boxed(4).x, ad.get());
    return 0;
}
`,
    }),
    // ---------------------------------------------------------------- Stage 9: Modern C++ features
    tut({
        id: "t_auto_decltype_range_init", stage: 9, title: "T40: auto, decltype, trailing return, range-for, and init-stmts",
        code: c`#include <stdio.h>
template <typename A, typename B>
auto mix(A a, B b) -> decltype(a + b) { return a + b; }
struct Seq {
    int data[4];
    const int *begin() const { return data; }
    const int *end() const { return data + 4; }
};
int main() {
    auto x = 5;
    decltype(auto) rx = (x);
    rx += 2;
    auto m = mix(x, 1.5);
    int arr[] = {1, 2, 3, 4};
    int sum = 0;
    for (int &v : arr) v *= 2;
    for (const auto &v : arr) sum += v;
    Seq s{{10, 20, 30, 40}};
    for (auto v : s) sum += v;
    if (int k = sum; k > 100) sum += k / 10;
    switch (int t = x % 3; t) {
    case 1: sum += 1000; break;
    default: break;
    }
    printf("%d %.1f %d\n", x, m, sum);
    return 0;
}
`,
    }),
    tut({
        id: "t_lambdas_if_constexpr", stage: 9, title: "T41: Lambdas, generic lambdas, this capture, and if constexpr",
        code: c`#include <stdio.h>
template <typename T> int tag_size(T v) {
    if constexpr (sizeof(T) == 8) return 80 + (int)v;
    else return 32 + (int)v;
}
struct Counter {
    int base = 10;
    int run(int delta) {
        auto by_val = [this](int x) { return base + x; };
        return by_val(delta);
    }
};
static int call_fn(int (*fn)(int), int v) { return fn(v); }
int main() {
    int a = 3, b = 4;
    auto sum_cap = [=]() { return a + b; };
    auto inc_a = [&]() { a += 5; };
    auto mut = [n = 10]() mutable { return ++n; };
    auto dbl = [](auto v) { return v + v; };
    int (*fp)(int) = [](int k) { return k * 3; };
    Counter c;
    inc_a();
    printf("%d %d %d %d %.1f %d %d %d %d\n",
           sum_cap(), a, mut(), dbl(6), dbl(2.5), call_fn(fp, 7),
           c.run(5), tag_size(1), tag_size(2.0));
    return 0;
}
`,
    }),
    tut({
        id: "t_constexpr_bindings_initlist", stage: 9, title: "T42: constexpr, static_assert, structured bindings, and initializer_list",
        code: c`#include <stdio.h>
#include <initializer_list>
constexpr int fact(int n) { return n <= 1 ? 1 : n * fact(n - 1); }
struct Vec2 {
    int x, y;
    constexpr Vec2(int a, int b) : x(a), y(b) {}
    constexpr int dot(const Vec2 &o) const { return x * o.x + y * o.y; }
};
constexpr int F5 = fact(5);
static_assert(F5 == 120, "fact");
constexpr Vec2 v1(3, 4);
[[nodiscard]] static int sum_list(std::initializer_list<int> il) {
    int s = 0;
    for (int x : il) s += x;
    return s;
}
int main() {
    [[maybe_unused]] constexpr int d = v1.dot(v1);
    static_assert(d == 25, "dot");
    int pair_arr[2] = {11, 22};
    auto [p0, p1] = pair_arr;
    Vec2 mutv(5, 6);
    auto &[rx, ry] = mutv;
    rx += 10;
    int ls = sum_list({1, 2, 3, 4, 5});
    printf("%d %d %d %d %d %d\n", F5, d, p0 + p1, mutv.x, ry, ls);
    return 0;
}
`,
    }),
    // ---------------------------------------------------------------- Stage 10: Variadic templates & type traits
    tut({
        id: "t_variadic_fold", stage: 10, title: "T43: Variadic templates, sizeof..., recursive pack & fold expressions",
        code: c`#include <stdio.h>
template <typename... Ts> static int arg_count(Ts...) { return (int)sizeof...(Ts); }
template <typename... Ts> static int sum_right(Ts... xs) { return (xs + ... + 0); }
template <typename... Ts> static int sum_left(Ts... xs) { return (0 + ... + xs); }
template <typename... Ts> static int unary_sum(Ts... xs) { return (xs + ...); }
static int dot_sum() { return 0; }
template <typename T, typename... R> static int dot_sum(T first, R... rest) {
    return first * 2 + dot_sum(rest...);
}
int main() {
    printf("%d %d %d %d %d %d\n",
           arg_count(), arg_count(1, 2.5, 'c'),
           sum_right(1, 2, 3, 4), sum_left(1, 2, 3, 4),
           unary_sum(10, 20, 30), dot_sum(5, 6, 7));
    return 0;
}
`,
    }),
    tut({
        id: "t_traits_sfinae_ctad_forward", stage: 10, title: "T44: <type_traits>, SFINAE enable_if_t, forwarding ref & CTAD",
        code: c`#include <stdio.h>
#include <type_traits>
template <typename T> T &&my_fwd(std::remove_reference_t<T> &x) { return static_cast<T &&>(x); }
static int kind_of(int &) { return 1; }
static int kind_of(int &&) { return 2; }
template <typename T> static int bounce(T &&v) { return kind_of(my_fwd<T>(v)); }
template <typename T, typename = std::enable_if_t<std::is_integral_v<T>>>
static int pick(T x) { return (int)x + 100; }
template <typename T, typename = void, typename = std::enable_if_t<std::is_floating_point_v<T>>>
static int pick(T x) { return (int)x + 200; }
template <typename A, typename B> struct PairBox {
    A first; B second;
    PairBox(A a, B b) : first(a), second(b) {}
};
int main() {
    int lv = 10;
    PairBox pb{ 7, 2.5 };
    printf("%d %d %d %d %d %.1f\n",
           bounce(lv), bounce(42), pick(5), pick(3.25), pb.first, pb.second);
    return 0;
}
`,
    }),
];
