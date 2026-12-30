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
        code: c`#include <stdio.h>
int main() {
    printf("Hello, wasmicc++!\n");
    return 0;
}
`,
    }),
    tut({
        id: "t_variables_scalars", stage: 2, title: "T02: Scalar types, bool, and sizeof",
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

    // ---------------------------------------------------------------- Stage 11: library foundations
    tut({
        id: "t_cctype_classify", stage: 11, status: "supported", title: "T45: <cctype> character tests and case conversion",
        code: c`#include <cctype>
#include <cstdio>
int main() {
    const char *s = "Hi 42, Bob_x!\t";
    int alpha = 0, digit = 0, space = 0, punct = 0, upper = 0;
    for (const char *p = s; *p != '\0'; ++p) {
        unsigned char ch = static_cast<unsigned char>(*p);
        if (std::isalpha(ch)) ++alpha;
        if (std::isdigit(ch)) ++digit;
        if (std::isspace(ch)) ++space;
        if (std::ispunct(ch)) ++punct;
        if (std::isupper(ch)) ++upper;
        std::putchar(std::islower(ch) ? std::toupper(ch) : std::tolower(ch));
    }
    std::printf("|%d %d %d %d %d %d\n", alpha, digit, space, punct, upper, std::isxdigit('f') != 0);
    return 0;
}
`,
    }),
    tut({
        id: "t_cmath_overloads", stage: 11, status: "supported", title: "T46: <cmath> functions and their float/double overloads",
        code: c`#include <cmath>
#include <cstdio>
#include <type_traits>
int main() {
    static_assert(std::is_same<decltype(std::sqrt(2.0f)), float>::value, "float overload");
    static_assert(std::is_same<decltype(std::sqrt(2)), double>::value, "integers convert to double");
    std::printf("%.6f %.6f %.4f\n", std::sqrt(2.0), std::pow(2.0, 0.5), std::hypot(3.0, 4.0));
    std::printf("%.1f %.1f %.1f %.1f\n", std::floor(-2.5), std::ceil(-2.5), std::round(-2.5), std::trunc(-2.5));
    std::printf("%.3f %.3f %d\n", std::abs(-1.25), std::fmod(7.5, 2.0), std::abs(-7));
    std::printf("%.5f %.5f %.5f\n", std::exp(1.0), std::log(10.0), std::atan2(1.0, 1.0));
    std::printf("%d %d %d\n", (int)std::isnan(std::nan("")), (int)std::isinf(HUGE_VAL), (int)std::signbit(-0.0));
    return 0;
}
`,
    }),
    tut({
        id: "t_cstdlib_cstring", stage: 11, status: "supported", title: "T47: <cstdlib> and <cstring>: qsort, bsearch, strtol, memory functions",
        code: c`#include <cstdio>
#include <cstdlib>
#include <cstring>
static int by_value(const void *a, const void *b) {
    int x = *static_cast<const int *>(a), y = *static_cast<const int *>(b);
    return (x > y) - (x < y);
}
int main() {
    int v[] = { 9, 4, 7, 1, 8 };
    std::qsort(v, 5, sizeof(int), by_value);
    int key = 7;
    const int *hit = static_cast<const int *>(std::bsearch(&key, v, 5, sizeof(int), by_value));
    std::printf("%d %d %d at %d\n", v[0], v[2], v[4], (int)(hit - v));
    char *end = nullptr;
    long n = std::strtol("0x1fz", &end, 16);
    std::printf("%ld %s %d %.2f\n", n, end, std::atoi("-37abc"), std::strtod("2.75", nullptr));
    char buf[16];
    std::strcpy(buf, "ab");
    std::strcat(buf, "cd");
    std::size_t len = std::strlen(buf);
    std::memset(buf + len, 'z', 2);
    buf[len + 2] = '\0';
    std::printf("%s %d %s\n", buf, std::strcmp("a", "b") < 0, std::strchr(buf, 'c'));
    std::div_t d = std::div(17, 5);
    std::printf("%d %d\n", d.quot, d.rem);
    return 0;
}
`,
    }),
    tut({
        id: "t_pair_swap_exchange", stage: 11, status: "supported", title: "T48: std::pair, make_pair, swap and exchange",
        code: c`#include <cstdio>
#include <utility>
static std::pair<int, int> div_mod(int a, int b) { return { a / b, a % b }; }
int main() {
    std::pair<int, double> p(3, 1.5);
    auto q = std::make_pair(3, 2.5);
    std::printf("%d %.1f %d %d %d\n", p.first, q.second, p < q, p == q, p != q);
    auto [d, m] = div_mod(17, 5);
    std::printf("%d %d\n", d, m);
    int a = 1, b = 2;
    std::swap(a, b);
    int old = std::exchange(a, 50);
    std::printf("%d %d %d\n", a, b, old);
    int x[3] = { 1, 2, 3 }, y[3] = { 7, 8, 9 };
    std::swap(x, y);
    std::printf("%d %d\n", x[0], y[2]);
    std::pair<int, std::pair<char, int>> nest{ 1, { 'k', 9 } };
    p = std::pair<int, double>(8, 0.25);
    std::printf("%c %d %d %.2f\n", nest.second.first, nest.second.second, std::get<0>(p), std::get<1>(p));
    return 0;
}
`,
    }),
    tut({
        id: "t_std_move_forward", stage: 11, status: "supported", title: "T49: std::move and std::forward",
        code: c`#include <cstdio>
#include <utility>
struct Buf {
    int *p;
    explicit Buf(int v) : p(new int(v)) {}
    Buf(const Buf &o) : p(new int(*o.p)) { std::printf("copy "); }
    Buf(Buf &&o) noexcept : p(o.p) { o.p = nullptr; std::printf("move "); }
    Buf &operator=(Buf &&o) noexcept { std::swap(p, o.p); std::printf("move= "); return *this; }
    ~Buf() { delete p; }
};
template <typename T, typename... A> static T build(A &&...a) { return T(std::forward<A>(a)...); }
int main() {
    Buf a(1);
    Buf b = a;
    Buf c2 = std::move(a);
    std::printf("| %d %d %d\n", a.p == nullptr, *b.p, *c2.p);
    b = Buf(7);
    Buf d = build<Buf>(b);
    Buf e = build<Buf>(std::move(b));
    std::printf("| %d %d %d\n", *d.p, *e.p, b.p == nullptr);
    return 0;
}
`,
    }),
    tut({
        id: "t_numeric_limits_types", stage: 11, status: "supported", title: "T50: std::numeric_limits, <climits> and <cfloat>",
        code: c`#include <cfloat>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <limits>
template <typename T> static T largest(const T *v, int n) {
    T best = std::numeric_limits<T>::lowest();
    for (int i = 0; i < n; ++i) if (v[i] > best) best = v[i];
    return best;
}
int main() {
    std::printf("%d %d %d\n", std::numeric_limits<int>::max() == INT_MAX, std::numeric_limits<int>::min(), SCHAR_MIN);
    std::printf("%lld %llu\n", std::numeric_limits<long long>::min(), std::numeric_limits<unsigned long long>::max());
    std::printf("%d %d %d\n", std::numeric_limits<unsigned char>::max(), std::numeric_limits<std::int16_t>::max(), std::numeric_limits<char>::is_signed);
    std::printf("%d %d %d\n", std::numeric_limits<double>::digits10, std::numeric_limits<float>::digits, std::numeric_limits<int>::digits);
    std::printf("%g %d\n", std::numeric_limits<double>::epsilon(), std::numeric_limits<double>::max() == DBL_MAX);
    double d[] = { -5.5, -2.25, -9.0 };
    std::printf("%.2f %d\n", largest(d, 3), std::numeric_limits<double>::infinity() > DBL_MAX);
    return 0;
}
`,
    }),
    tut({
        id: "t_string_basics", stage: 11, status: "supported", title: "T51: std::string construction, concatenation and element access",
        code: c`#include <cstdio>
#include <string>
int main() {
    std::string a = "Hello", b("World"), empty, dashes(5, '-');
    std::string s = a + ", " + b + '!';
    std::printf("%s %d %d %d\n", s.c_str(), (int)s.size(), (int)s.length(), empty.empty());
    s[0] = 'J';
    s.at(1) = 'u';
    std::printf("%s %c %c %s\n", s.c_str(), s.front(), s.back(), dashes.c_str());
    std::string copy = s;
    copy += " again and again, long enough to need heap storage";
    std::printf("%s|%d\n%s\n", copy.c_str(), (int)copy.size(), s.c_str());
    std::string part(a, 1, 3), few("abcdef", 2);
    std::printf("%s %s %s\n", part.c_str(), few.c_str(), ("x" + part).c_str());
    s.clear();
    std::printf("[%s] %d\n", s.c_str(), (int)s.size());
    return 0;
}
`,
    }),
    tut({
        id: "t_string_find_substr", stage: 11, status: "supported", title: "T52: std::string find, rfind, substr and npos",
        code: c`#include <cstdio>
#include <string>
int main() {
    const std::string s = "the cat and the dog and the bird";
    int count = 0;
    for (std::string::size_type pos = s.find("the"); pos != std::string::npos; pos = s.find("the", pos + 1)) {
        std::printf("%d ", (int)pos);
        ++count;
    }
    std::printf("= %d\n", count);
    std::printf("%d %d %d\n", (int)s.rfind("and"), (int)s.find('d'), s.find("cow") == std::string::npos);
    std::printf("%s|%s\n", s.substr(4, 3).c_str(), s.substr(28).c_str());
    std::printf("%d %d %d\n", (int)s.find_first_of("aeiou"), (int)s.find_last_of("aeiou"), (int)s.find_first_not_of("teh "));
    std::string path = "/usr/local/lib/file.tar.gz";
    std::printf("%s %s\n", path.substr(path.rfind('/') + 1).c_str(), path.substr(path.find('.')).c_str());
    return 0;
}
`,
    }),
    tut({
        id: "t_string_modify", stage: 11, status: "supported", title: "T53: std::string insert, erase, replace, append, push_back, resize",
        code: c`#include <cstdio>
#include <string>
int main() {
    std::string s = "one three";
    s.insert(4, "two ");
    std::printf("%s\n", s.c_str());
    s.replace(0, 3, "1st");
    s.erase(3, 4);
    std::printf("%s\n", s.c_str());
    s.append(" four").append(2, '!');
    s.push_back('?');
    s.pop_back();
    std::printf("%s %d\n", s.c_str(), (int)s.size());
    s.resize(3);
    s.resize(6, '.');
    std::printf("%s\n", s.c_str());
    std::string t = "swap me";
    s.swap(t);
    std::printf("%s %s\n", s.c_str(), t.c_str());
    s.erase(s.begin());
    s.insert(s.begin(), 'S');
    s.assign(s, 0, 4);
    std::printf("%s\n", s.c_str());
    s = "x";
    s = s + s + s;
    std::printf("%s\n", s.c_str());
    return 0;
}
`,
    }),
    tut({
        id: "t_string_convert", stage: 11, status: "supported", title: "T54: std::to_string, stoi, stol, stod",
        code: c`#include <cstdio>
#include <string>
int main() {
    std::string s = std::to_string(42) + "/" + std::to_string(-7L) + "/" + std::to_string(3000000000u);
    std::printf("%s\n", s.c_str());
    std::printf("%s %s\n", std::to_string(3.5).c_str(), std::to_string(1234567890123LL).c_str());
    std::size_t used = 0;
    int n = std::stoi("123abc", &used);
    std::printf("%d %d\n", n, (int)used);
    std::printf("%d %d %d\n", std::stoi("ff", nullptr, 16), std::stoi("-101", nullptr, 2), std::stoi("  77"));
    std::printf("%lld %.3f %.2f\n", std::stoll("-9000000000"), std::stod("6.25e1"), (double)std::stof("0.5"));
    std::printf("%lu\n", std::stoul("4000000000"));
    return 0;
}
`,
    }),
    tut({
        id: "t_string_iterate_compare", stage: 11, status: "supported", title: "T55: Iterating over and comparing std::string",
        code: c`#include <cstdio>
#include <string>
int main() {
    std::string s = "banana";
    int a = 0;
    for (char ch : s) if (ch == 'a') ++a;
    for (char &ch : s) if (ch == 'n') ch = 'N';
    std::string rev(s.rbegin(), s.rend());
    std::printf("%d %s %s\n", a, s.c_str(), rev.c_str());
    for (std::string::iterator it = s.begin(); it != s.end(); it += 2) std::printf("%c", *it);
    std::printf("\n");
    std::string x = "apple", y = "apricot";
    std::printf("%d %d %d %d %d\n", x < y, x == "apple", x != y, x >= y, "b" > x);
    std::printf("%d %d %d\n", x.compare(y) < 0, x.compare("apple"), y.compare(0, 2, "ap"));
    std::string pre = "app";
    std::printf("%d %d\n", pre < x, x.compare(0, pre.size(), pre) == 0);
    return 0;
}
`,
    }),
    tut({
        id: "t_string_view_params", stage: 11, status: "supported", title: "T56: std::string_view parameters, trimming and splitting",
        code: c`#include <cstdio>
#include <string>
#include <string_view>
static std::string_view trim(std::string_view s) {
    while (!s.empty() && s.front() == ' ') s.remove_prefix(1);
    while (!s.empty() && s.back() == ' ') s.remove_suffix(1);
    return s;
}
int main() {
    using namespace std::literals;
    std::string owned = "  red, green ,blue  ";
    std::string_view rest = owned;
    while (true) {
        std::size_t comma = rest.find(',');
        std::string_view word = trim(rest.substr(0, comma));
        std::printf("[%.*s]", (int)word.size(), word.data());
        if (comma == std::string_view::npos) break;
        rest.remove_prefix(comma + 1);
    }
    std::printf("\n");
    constexpr std::string_view k = "constant";
    static_assert(k.size() == 8, "size at compile time");
    std::string back(trim("  ok "sv));
    std::printf("%s %d %d %d\n", back.c_str(), back == "ok"sv, k < "d"sv, k[3] == 's');
    return 0;
}
`,
    }),
    tut({
        id: "t_vector_basics", stage: 11, status: "supported", title: "T57: std::vector creation, access and loops",
        code: c`#include <cstdio>
#include <vector>
static double mean(const std::vector<int> &v) {
    int total = 0;
    for (int x : v) total += x;
    return v.empty() ? 0.0 : (double)total / v.size();
}
int main() {
    std::vector<int> v = { 5, 3, 8 };
    v.push_back(10);
    std::vector<double> zeros(3), halves(2, 0.5);
    std::printf("%d %d %d %.2f\n", (int)v.size(), v.front(), v.back(), mean(v));
    v[1] = 4;
    v.at(0) += 1;
    for (std::size_t i = 0; i < v.size(); ++i) std::printf("%d ", v[i]);
    v.pop_back();
    std::printf("| %d %.1f %.1f\n", (int)v.size(), zeros[2], halves[1]);
    std::vector<int> w = v;
    w[0] = 99;
    std::printf("%d %d %d\n", v[0], w[0], v == w);
    v.clear();
    std::printf("%d %d %.1f\n", v.empty(), v < w, mean(v));
    return 0;
}
`,
    }),
    tut({
        id: "t_vector_insert_erase", stage: 11, status: "supported", title: "T58: std::vector insert, erase, resize, reserve and growth",
        code: c`#include <cstdio>
#include <vector>
static void show(const std::vector<int> &v) {
    for (int x : v) std::printf("%d ", x);
    std::printf("(%d/%d)\n", (int)v.size(), (int)v.capacity());
}
int main() {
    std::vector<int> v;
    for (int i = 1; i <= 9; ++i) {
        v.push_back(i);
        std::printf("%d ", (int)v.capacity());
    }
    std::printf("\n");
    v.insert(v.begin() + 2, 77);
    v.insert(v.end(), 3, 5);
    show(v);
    v.erase(v.begin());
    v.erase(v.begin() + 1, v.begin() + 4);
    show(v);
    int more[] = { 100, 200 };
    v.insert(v.begin() + 1, more, more + 2);
    v.resize(5);
    show(v);
    v.resize(7, -1);
    v.shrink_to_fit();
    show(v);
    std::vector<int> r;
    r.reserve(20);
    r.assign(4, 6);
    show(r);
    r.swap(v);
    show(v);
    return 0;
}
`,
    }),
    tut({
        id: "t_vector_2d", stage: 11, status: "supported", title: "T59: Two-dimensional std::vector",
        code: c`#include <cstdio>
#include <vector>
typedef std::vector<std::vector<int>> Grid;
static Grid multiply(const Grid &a, const Grid &b) {
    Grid r(a.size(), std::vector<int>(b[0].size(), 0));
    for (std::size_t i = 0; i < a.size(); ++i)
        for (std::size_t j = 0; j < b[0].size(); ++j)
            for (std::size_t k = 0; k < b.size(); ++k) r[i][j] += a[i][k] * b[k][j];
    return r;
}
int main() {
    Grid a = { { 1, 2, 3 }, { 4, 5, 6 } };
    Grid b = { { 1, 0 }, { 0, 1 }, { 2, 2 } };
    for (const auto &row : multiply(a, b)) {
        for (int x : row) std::printf("%3d", x);
        std::printf("\n");
    }
    Grid jagged;
    for (int i = 0; i < 4; ++i) {
        jagged.push_back(std::vector<int>());
        for (int j = 0; j <= i; ++j) jagged.back().push_back(i * j);
    }
    std::printf("%d %d %d\n", (int)jagged.size(), (int)jagged[3].size(), jagged[3][2]);
    return 0;
}
`,
    }),
    tut({
        id: "t_vector_objects", stage: 11, status: "supported", title: "T60: std::vector of class objects: emplace_back, moves and destructors",
        code: c`#include <cstdio>
#include <string>
#include <utility>
#include <vector>
struct Pet {
    std::string name;
    int age;
    Pet(std::string n, int a) : name(std::move(n)), age(a) { std::printf("+%s ", name.c_str()); }
    Pet(const Pet &o) : name(o.name), age(o.age) { std::printf("c%s ", name.c_str()); }
    Pet(Pet &&o) noexcept : name(std::move(o.name)), age(o.age) { std::printf("m%s ", name.c_str()); }
    Pet &operator=(Pet &&o) noexcept { name = std::move(o.name); age = o.age; std::printf("=%s ", name.c_str()); return *this; }
    ~Pet() { std::printf("-%d ", age); }
};
int main() {
    {
        std::vector<Pet> pets;
        pets.reserve(2);
        pets.emplace_back("Rex", 3);
        Pet cat("Tom", 5);
        pets.push_back(cat);
        std::printf("|\n");
        pets.push_back(Pet("Kiwi", 1));
        std::printf("|\n");
        pets.erase(pets.begin());
        std::printf("| %d %s\n", (int)pets.size(), pets[0].name.c_str());
    }
    std::printf("\n");
    return 0;
}
`,
    }),
    tut({
        id: "t_std_array", stage: 11, status: "supported", title: "T61: std::array",
        code: c`#include <array>
#include <cstdio>
template <std::size_t N> static int total(const std::array<int, N> &a) {
    int s = 0;
    for (int x : a) s += x;
    return s;
}
int main() {
    std::array<int, 5> a = { 4, 1, 3 };
    std::array<int, 3> b{ { 7, 8, 9 } };
    std::printf("%d %d %d %d\n", (int)a.size(), total(a), total(b), a[4]);
    a.fill(2);
    a.back() = 10;
    std::printf("%d %d %d\n", a.front(), a.at(4), std::get<1>(b));
    std::array<int, 3> c2 = b;
    c2[0] = 0;
    std::printf("%d %d %d\n", b == c2, c2 < b, (int)std::tuple_size<decltype(b)>::value);
    std::array<std::array<int, 2>, 2> m = { { { { 1, 2 } }, { { 3, 4 } } } };
    auto [x, y, z] = b;
    std::printf("%d %d %d\n", m[1][0], x + y + z, *(b.end() - 1));
    for (auto it = b.rbegin(); it != b.rend(); ++it) std::printf("%d ", *it);
    std::printf("\n");
    return 0;
}
`,
    }),
    tut({
        id: "t_unique_ptr", stage: 11, status: "supported", title: "T62: std::unique_ptr ownership, reset, release and arrays",
        code: c`#include <cstdio>
#include <memory>
#include <utility>
#include <vector>
struct Shape { virtual ~Shape() { std::printf("~Shape "); } virtual int area() const = 0; };
struct Sq : Shape { int s; explicit Sq(int n) : s(n) {} ~Sq() override { std::printf("~Sq%d ", s); } int area() const override { return s * s; } };
static std::unique_ptr<Shape> make(int n) { return std::make_unique<Sq>(n); }
int main() {
    std::unique_ptr<Shape> a = make(3);
    std::unique_ptr<Shape> b = std::move(a);
    std::printf("%d %d %d\n", a == nullptr, (bool)b, b->area());
    b.reset(new Sq(4));
    std::printf("| %d\n", (*b).area());
    Shape *raw = b.release();
    std::printf("%d %d\n", b.get() == nullptr, raw->area());
    delete raw;
    std::printf("|\n");
    std::unique_ptr<int[]> arr = std::make_unique<int[]>(4);
    for (int i = 0; i < 4; ++i) arr[i] = i * i;
    std::printf("%d %d\n", arr[2], arr[3]);
    std::vector<std::unique_ptr<Shape>> all;
    for (int i = 1; i <= 3; ++i) all.push_back(make(i));
    int sum = 0;
    for (const auto &s : all) sum += s->area();
    std::printf("%d\n", sum);
    all.clear();
    std::printf("|\n");
    return 0;
}
`,
    }),
    tut({
        id: "t_shared_weak_ptr", stage: 11, status: "supported", title: "T63: std::shared_ptr and std::weak_ptr",
        code: c`#include <cstdio>
#include <memory>
struct Node {
    int v;
    std::shared_ptr<Node> next;
    std::weak_ptr<Node> prev;
    explicit Node(int n) : v(n) {}
    ~Node() { std::printf("~%d ", v); }
};
int main() {
    std::weak_ptr<Node> watch;
    {
        std::shared_ptr<Node> a = std::make_shared<Node>(1);
        std::shared_ptr<Node> b(new Node(2));
        a->next = b;
        b->prev = a;
        watch = b;
        std::printf("%ld %ld %d\n", a.use_count(), b.use_count(), b->prev.lock()->v);
        std::shared_ptr<Node> c2 = a;
        std::printf("%ld %d ", a.use_count(), a == c2);
        c2.reset();
        std::printf("%ld %d %d\n", a.use_count(), c2 == nullptr, watch.expired());
        if (auto s = watch.lock()) std::printf("alive %d %ld\n", s->v, s.use_count());
    }
    std::printf("| %d %d\n", watch.expired(), watch.lock() == nullptr);
    return 0;
}
`,
    }),
    tut({
        id: "t_iterators", stage: 11, status: "supported", title: "T64: Iterators: advance, distance, next, prev, reverse and inserters",
        code: c`#include <cstdio>
#include <iterator>
#include <vector>
template <typename It> static typename std::iterator_traits<It>::value_type sum(It first, It last) {
    typename std::iterator_traits<It>::value_type t = 0;
    for (; first != last; ++first) t += *first;
    return t;
}
int main() {
    std::vector<int> v = { 10, 20, 30, 40, 50 };
    std::vector<int>::iterator it = v.begin();
    std::advance(it, 3);
    std::printf("%d %d %d %d\n", *it, (int)std::distance(v.begin(), it), *std::next(it), *std::prev(it, 2));
    *it = 41;
    for (std::vector<int>::const_iterator ci = v.cbegin(); ci != v.cend(); ++ci) std::printf("%d ", *ci);
    for (std::vector<int>::reverse_iterator r = v.rbegin(); r != v.rend(); ++r) std::printf("%d ", *r);
    int raw[] = { 1, 2, 3 };
    std::printf("\n%d %d %d\n", sum(v.begin(), v.end()), sum(std::begin(raw), std::end(raw)), (int)std::size(raw));
    std::vector<int> out;
    std::back_insert_iterator<std::vector<int>> ins = std::back_inserter(out);
    *ins++ = 5;
    *ins++ = 6;
    std::printf("%d %d %d\n", (int)out.size(), out[1], (int)(v.end() - v.begin()));
    return 0;
}
`,
    }),
    tut({
        id: "t_algo_sort_search", stage: 11, status: "supported", title: "T65: sort, stable_sort, binary_search, lower_bound and min/max",
        code: c`#include <algorithm>
#include <cstdio>
#include <functional>
#include <vector>
struct Item { int key; char tag; };
int main() {
    std::vector<int> v = { 42, 7, 19, 3, 25, 7, 88 };
    std::sort(v.begin(), v.end());
    for (int x : v) std::printf("%d ", x);
    std::printf("| %d %d\n", std::binary_search(v.begin(), v.end(), 19), std::binary_search(v.begin(), v.end(), 20));
    auto lo = std::lower_bound(v.begin(), v.end(), 7), hi = std::upper_bound(v.begin(), v.end(), 7);
    std::printf("%d %d\n", (int)(lo - v.begin()), (int)(hi - lo));
    std::sort(v.begin(), v.end(), std::greater<int>());
    std::printf("%d %d %d\n", v[0], v[6], std::is_sorted(v.rbegin(), v.rend()));
    std::vector<Item> items = { { 2, 'a' }, { 1, 'b' }, { 2, 'c' }, { 1, 'd' }, { 0, 'e' } };
    std::stable_sort(items.begin(), items.end(), [](const Item &a, const Item &b) { return a.key < b.key; });
    for (const Item &i : items) std::printf("%d%c ", i.key, i.tag);
    int raw[] = { 5, 9, 2 };
    std::printf("\n%d %d %d %d\n", *std::min_element(raw, raw + 3), (int)(std::max_element(raw, raw + 3) - raw), std::max(3, 8), std::min({ 4, 2, 6 }));
    auto mm = std::minmax_element(v.begin(), v.end());
    std::printf("%d %d %d\n", *mm.first, *mm.second, std::clamp(15, 0, 10));
    return 0;
}
`,
    }),
    tut({
        id: "t_algo_transform_remove", stage: 11, status: "supported", title: "T66: find, count, transform, copy_if, remove_if, unique, reverse, rotate",
        code: c`#include <algorithm>
#include <cstdio>
#include <iterator>
#include <string>
#include <vector>
static void show(const std::vector<int> &v) {
    std::for_each(v.begin(), v.end(), [](int x) { std::printf("%d ", x); });
    std::printf("\n");
}
int main() {
    std::vector<int> v = { 1, 2, 2, 3, 4, 4, 4, 5, 6 };
    std::printf("%d %d %d\n", (int)(std::find(v.begin(), v.end(), 3) - v.begin()), (int)std::count(v.begin(), v.end(), 4),
        (int)std::count_if(v.begin(), v.end(), [](int x) { return x % 2 == 0; }));
    v.erase(std::unique(v.begin(), v.end()), v.end());
    show(v);
    std::vector<int> sq(v.size()), odd;
    std::transform(v.begin(), v.end(), sq.begin(), [](int x) { return x * x; });
    std::copy_if(sq.begin(), sq.end(), std::back_inserter(odd), [](int x) { return x % 2 != 0; });
    show(sq);
    show(odd);
    sq.erase(std::remove_if(sq.begin(), sq.end(), [](int x) { return x > 10; }), sq.end());
    std::reverse(sq.begin(), sq.end());
    show(sq);
    std::rotate(v.begin(), v.begin() + 2, v.end());
    std::replace(v.begin(), v.end(), 1, 100);
    show(v);
    std::printf("%d %d %d\n", std::all_of(v.begin(), v.end(), [](int x) { return x > 0; }), std::any_of(v.begin(), v.end(), [](int x) { return x == 7; }),
        std::none_of(v.begin(), v.end(), [](int x) { return x < 0; }));
    std::string s = "mixed Case";
    std::transform(s.begin(), s.end(), s.begin(), [](char ch) { return ch >= 'a' && ch <= 'z' ? (char)(ch - 32) : ch; });
    std::fill_n(s.begin(), 2, '*');
    std::printf("%s\n", s.c_str());
    return 0;
}
`,
    }),
    tut({
        id: "t_numeric_heap_permute", stage: 11, status: "supported", title: "T67: <numeric>, heap functions, merge and next_permutation",
        code: c`#include <algorithm>
#include <cstdio>
#include <functional>
#include <numeric>
#include <string>
#include <vector>
int main() {
    std::vector<int> v(6);
    std::iota(v.begin(), v.end(), 1);
    std::printf("%d %d %.1f\n", std::accumulate(v.begin(), v.end(), 0), std::accumulate(v.begin(), v.end(), 1, std::multiplies<int>()),
        std::accumulate(v.begin(), v.end(), 0.5));
    std::vector<int> ps(6);
    std::partial_sum(v.begin(), v.end(), ps.begin());
    std::printf("%d %d %d %d\n", ps[2], ps[5], std::inner_product(v.begin(), v.end(), v.begin(), 0), std::gcd(84, 36) + std::lcm(4, 6));
    std::vector<int> h = { 3, 9, 4, 1 };
    std::make_heap(h.begin(), h.end());
    h.push_back(7);
    std::push_heap(h.begin(), h.end());
    while (!h.empty()) {
        std::pop_heap(h.begin(), h.end());
        std::printf("%d ", h.back());
        h.pop_back();
    }
    int a[] = { 1, 4, 6 }, b[] = { 2, 3, 9 }, m[6];
    std::merge(a, a + 3, b, b + 3, m);
    for (int x : m) std::printf("%d", x);
    std::printf("\n");
    std::string s = "abc";
    do std::printf("%s ", s.c_str()); while (std::next_permutation(s.begin(), s.end()));
    std::printf("%s\n", s.c_str());
    int nth[] = { 9, 1, 8, 2, 7 };
    std::nth_element(nth, nth + 2, nth + 5);
    std::printf("%d\n", nth[2]);
    return 0;
}
`,
    }),
    tut({
        id: "t_std_function", stage: 11, status: "supported", title: "T68: std::function, function objects, std::hash and std::ref",
        code: c`#include <cstdio>
#include <functional>
#include <string>
#include <vector>
static int twice(int x) { return 2 * x; }
struct Adder { int n; int operator()(int x) const { return x + n; } };
static int call_or(const std::function<int(int)> &f, int x) { return f ? f(x) : -1; }
template <typename F> static void bump(F f) { f(); }
int main() {
    int calls = 0;
    std::vector<std::function<int(int)>> fs = { twice, Adder{ 10 }, [&calls](int x) { ++calls; return x * x; } };
    for (const auto &f : fs) std::printf("%d ", call_or(f, 7));
    std::function<int(int)> none;
    std::printf("%d %d\n", call_or(none, 1), calls);
    std::function<int(int)> fact = [&fact](int n) { return n <= 1 ? 1 : n * fact(n - 1); };
    std::function<int(int)> copy = fact;
    std::printf("%d %d\n", copy(5), std::plus<>()(3, 4) + std::negate<int>()(2));
    std::printf("%d %d\n", std::less<int>()(1, 2), std::equal_to<std::string>()("a", "b"));
    std::hash<std::string> h;
    std::printf("%d %d\n", h("key") == h(std::string("k") + "ey"), std::hash<int>()(5) == std::hash<int>()(5));
    auto inc = [n = 0]() mutable { return ++n; };
    bump(std::ref(inc));
    bump(std::ref(inc));
    std::printf("%d\n", inc());
    return 0;
}
`,
    }),
    tut({
        id: "t_ctor_templates", stage: 10, status: "supported", title: "T69: Constructor templates and converting assignment templates",
        code: c`#include <cstdio>
template <typename T> struct Box {
    T v;
    Box() : v() {}
    Box(const T &x) : v(x) {}
    template <typename U> Box(const Box<U> &o) : v(static_cast<T>(o.v)) { std::printf("conv\n"); }
    template <typename U> Box &operator=(const Box<U> &o) { v = static_cast<T>(o.v); return *this; }
};
struct Any {
    int n;
    template <typename A, typename B> Any(A a, B b) : n(static_cast<int>(a + b)) {}
    template <typename... Ts> explicit Any(int, int, Ts... ts) : n(sizeof...(ts)) {}
};
struct FromAll {
    int k;
    FromAll(const FromAll &) = default;
    template <typename T> FromAll(T x, int extra = 5) : k(static_cast<int>(x) + extra) {}
};
static int take(FromAll f) { return f.k; }
int main() {
    Box<int> a(3);
    Box<double> b(a);
    Box<double> c = a;
    Box<int> d;
    d = c;
    Any e(1, 2.5);
    Any f(1, 2, 3, 4);
    FromAll g(1.5, 2);
    FromAll h(g);
    std::printf("%d %.1f %.1f %d %d %d\n", a.v, b.v, c.v, d.v, e.n, f.n);
    std::printf("%d %d %d\n", h.k, take(7), take(g));
    return 0;
}
`,
    }),
    tut({
        id: "t_adl_templates", stage: 10, status: "supported", title: "T70: Operator templates and argument-dependent lookup of templates",
        code: c`#include <cstdio>
namespace lib {
template <typename T> struct Vec { T x, y; };
template <typename T> Vec<T> operator+(const Vec<T> &a, const Vec<T> &b) { return Vec<T>{ a.x + b.x, a.y + b.y }; }
template <typename T> bool operator==(const Vec<T> &a, const Vec<T> &b) { return a.x == b.x && a.y == b.y; }
template <typename T> T dot(const Vec<T> &a, const Vec<T> &b) { return a.x * b.x + a.y * b.y; }
struct Tag {};
template <typename T> int probe(T, Tag) { return 7; }
template <typename T> struct Wrap { T t; };
int peek(const Wrap<Tag> &) { return 9; }
template <typename T> struct Span3 { T v[3]; };
template <typename T> T *begin(Span3<T> &s) { return s.v; }
template <typename T> T *end(Span3<T> &s) { return s.v + 3; }
enum class Bits : unsigned char { none = 0, low = 1, high = 2 };
constexpr Bits operator|(Bits a, Bits b) { return static_cast<Bits>(static_cast<int>(a) | static_cast<int>(b)); }
constexpr Bits operator~(Bits a) { return static_cast<Bits>(~static_cast<int>(a) & 3); }
constexpr bool operator!(Bits a) { return a == Bits::none; }
Bits &operator++(Bits &a) { return a = static_cast<Bits>(static_cast<int>(a) + 1); }
}
int main() {
    lib::Vec<int> a{ 1, 2 }, b{ 3, 4 };
    lib::Vec<int> c = a + b;
    lib::Wrap<lib::Tag> w{};
    lib::Span3<int> s{ { 4, 5, 6 } };
    int sum = 0;
    for (int &x : s) sum += x;
    lib::Bits bits = lib::Bits::low;
    ++bits;
    std::printf("%d %d %d %d %d %d\n", c.x, c.y, a == b, dot(a, b), probe(1, lib::Tag()), peek(w));
    std::printf("%d %d %d %d\n", sum, static_cast<int>(~(bits | lib::Bits::low)), !bits, static_cast<int>(bits));
    return 0;
}
`,
    }),
    tut({
        id: "t_friend_definitions", stage: 10, status: "supported", title: "T71: Friend functions defined in a class, friend templates",
        code: c`#include <cstdio>
template <typename T> class Num {
    T v;
public:
    explicit Num(T x) : v(x) {}
    friend Num operator+(const Num &a, const Num &b) { return Num(a.v + b.v); }
    friend bool operator<(const Num &a, const Num &b) { return a.v < b.v; }
    template <typename U> friend class Num;
    template <typename U> friend U reveal(const Num<U> &n);
    template <typename U> bool same(const Num<U> &o) const { return v == o.v; }
    T get() const { return v; }
};
template <typename U> U reveal(const Num<U> &n) { return n.v; }
int open(const class Plain &p);
class Plain {
    int k = 5;
    friend int open(const Plain &p);
    friend void swap(Plain &a, Plain &b) { int t = a.k; a.k = b.k; b.k = t; }
    template <typename T> friend T scaled(const Plain &p, T by) { return p.k * by; }
    friend class Viewer;
public:
    void set(int x) { k = x; }
};
int open(const Plain &p) { return p.k; }
class Viewer {
public:
    static int look(const Plain &p) { return p.k + 100; }
};
int main() {
    Num<int> a(2), b(3);
    Num<double> d(2.0);
    Plain p, q;
    q.set(8);
    swap(p, q);
    std::printf("%d %d %d %d %d\n", (a + b).get(), a < b, reveal(a), open(p), open(q));
    std::printf("%d %.1f %d\n", a.same(d), scaled(p, 0.5), Viewer::look(q));
    return 0;
}
`,
    }),
    tut({
        id: "t_template_ordering", stage: 10, status: "supported", title: "T72: Choosing between function templates, constraints, unused member bodies",
        code: c`#include <cstdio>
template <typename T> int rank_of(T) { return 0; }
template <typename T> int rank_of(T *) { return 1; }
template <typename T> int rank_of(const T *) { return 2; }
template <bool B, typename T = void> struct on {};
template <typename T> struct on<true, T> { using type = T; };
template <typename T> struct is_ptr { static constexpr bool value = false; };
template <typename T> struct is_ptr<T *> { static constexpr bool value = true; };
template <typename T, typename on<is_ptr<T>::value, int>::type = 0> int kind(T) { return 1; }
template <typename T, typename on<!is_ptr<T>::value, int>::type = 0> int kind(T) { return 2; }
template <typename T> auto has_size(const T &t, int) -> decltype(t.size(), true) { return true; }
template <typename T> bool has_size(const T &, long) { return false; }
struct Sized { int size() const { return 1; } };
int which(float) { return 1; }
int which(double) { return 2; }
int which(long double) { return 3; }
struct Mixed {
    int f(int) { return 1; }
    template <typename T> int f(T) { return 2; }
    int g() { return f(1) * 10 + f('c'); }
};
template <typename T> struct Lazy { T t; void ok() {} void bad() { t.no_such_member(); } };
template <typename T> T twice(T x) { return x + x; }
int apply(int (*fn)(int), int x) { return fn(x); }
int main() {
    int i = 0;
    const int *cp = &i;
    Mixed m;
    Lazy<int> z{};
    z.ok();
    std::printf("%d %d %d\n", rank_of(i), rank_of(&i), rank_of(cp));
    std::printf("%d %d %d %d\n", kind(&i), kind(i), has_size(Sized(), 0), has_size(1, 0));
    std::printf("%d %d %d\n", which(1.0f), which(1.0), which(1.0L));
    std::printf("%d %d %d %d\n", m.f(1), m.f(1.5), m.f<int>(3), m.g());
    std::printf("%d %d\n", apply(twice, 21), apply(twice<int>, 4));
    return 0;
}
`,
    }),
    tut({
        id: "t_member_initializers", stage: 10, status: "supported", title: "T73: Constructor initializers for arrays, bases, unions and empty values",
        code: c`#include <cstdio>
struct Noisy {
    int id;
    Noisy() : id(-1) { std::printf("[default]"); }
    Noisy(int i) : id(i) { std::printf("[%d]", i); }
    Noisy(const Noisy &o) : id(o.id * 10) { std::printf("[copy %d]", o.id); }
    ~Noisy() { std::printf("[~%d]", id); }
};
struct Pair { int a, b; };
template <typename T> struct Base { T t; Base(T x, int more = 1) : t(x + more) {} };
template <typename T> struct Derived : Base<T> {
    using Parent = Base<T>;
    int n;
    Derived(T x) : Parent(x), n{} {}
    Derived(T x, int k) : Base<T>(x, k), n(k) {}
    Derived() : Derived(40, 2) {}
};
struct All {
    int zero[4], some[4];
    Pair p, q;
    char text[6];
    Noisy objs[2];
    Noisy one;
    int *ptr;
    double d;
    union { char none; int num; };
    int filled[3] = { 7, 8 };
    char tag[4] = "ab";
    All(Noisy src) : zero(), some{ 1, 2 }, p{ 3, 4 }, q(), text{ "hey" }, objs{ 5, 6 }, one(src), ptr(), d{}, num(99) {}
};
int main() {
    {
        All a(Noisy(3));
        std::printf("\n%d %d %d %d %d\n", a.zero[3], a.some[1], a.some[3], a.p.b, a.q.a);
        std::printf("%s %d %d %d %.1f %d\n", a.text, a.text[5], a.one.id, a.ptr == nullptr, a.d, a.num);
        std::printf("%d %d %s\n", a.filled[1], a.filled[2], a.tag);
    }
    Derived<int> x, y(5), z(1, 2);
    std::printf("\n%d %d %d %d %d %d\n", x.t, x.n, y.t, y.n, z.t, z.n);
    return 0;
}
`,
    }),
    tut({
        id: "t_wide_printf", stage: 11, status: "supported", title: "T77: Wide output: wprintf, swprintf, fputws, putwchar",
        code: c`#include <clocale>
#include <cstdarg>
#include <cstdio>
#include <cwchar>
static int show(const wchar_t *f, ...) {
    std::va_list ap;
    va_start(ap, f);
    int n = std::vwprintf(f, ap);
    va_end(ap);
    return n;
}
int main() {
    std::setlocale(LC_CTYPE, "C.UTF-8");
    std::wprintf(L"%d|%5d|%-5d|%05d|%+d|%x|%#X|%o\n", 42, 42, 42, 42, 42, 255, 255, 8);
    std::wprintf(L"%lld %llu %hhd %hd %zu %ld\n", -5000000000LL, 18446744073709551615ULL, 300, 70000, sizeof(int), 7L);
    std::wprintf(L"%.3f|%10.2f|%-10.1e|%g|%*.*f\n", 3.14159, 2.5, 12345.678, 0.0001, 8, 3, 1.0);
    std::wprintf(L"[%s] [%ls] [%6s] [%-6ls] [%.2s] [%.3ls]\n", "char", L"wide", "ab", L"cd", "xyz", L"wxyz");
    std::wprintf(L"[%5ls] [%.2ls] [%4s]\n", L"\u00e9\u20ac", L"\u00e9\u20ac\u00fc", "\u00e9");
    std::wprintf(L"%c%lc%3c%-3lc|%%\n", 'a', L'\u03c0', 'b', L'c');
    int at = 0;
    int n = show(L"abc%n %s\n", &at, "va");
    std::wprintf(L"%d %d\n", at, n);
    wchar_t buf[16];
    n = std::swprintf(buf, 16, L"%d-%ls", 12, L"xy");
    std::wprintf(L"%d %ls %zu\n", n, buf, std::wcslen(buf));
    std::wprintf(L"%d %d\n", std::swprintf(buf, 4, L"%d", 12345) < 0, std::swprintf(buf, 6, L"%d", 12345));
    std::fputws(L"line \u2713", stdout);
    std::putwchar(L'\n');
    std::wprintf(L"%d ", (int)(std::fputwc(L'Z', stdout) == L'Z'));
    std::putwc(L'!', stdout);
    std::fwprintf(stdout, L" %u %a\n", 3000000000u, 0.5);
    return 0;
}
`,
    }),
    tut({
        id: "t_wide_scanf", stage: 11, status: "supported", title: "T78: Wide input: wscanf, swscanf, fgetws, getwchar, ungetwc",
        stdin: "12 0x1f 2.5e1 word\nsecond line \u00e9\u20ac\nlast 7;8\n",
        code: c`#include <clocale>
#include <cstdio>
#include <cwchar>
int main() {
    std::setlocale(LC_CTYPE, "C.UTF-8");
    int a = 0, b = 0;
    double d = 0;
    wchar_t w[32] = L"";
    int n = std::wscanf(L"%d %i %lf %ls", &a, &b, &d, w);
    std::wprintf(L"%d: %d %d %.1f %ls\n", n, a, b, d, w);
    std::wint_t c = std::getwchar();
    std::wprintf(L"%d ", c == L'\n');
    c = std::fgetwc(stdin);
    std::ungetwc(c, stdin);
    std::fgetws(w, 32, stdin);
    std::wprintf(L"%d %ls", (int)std::wcslen(w), w);
    std::fwscanf(stdin, L"%*ls %d;%d", &a, &b);
    std::wprintf(L"%d %d\n", a, b);
    std::getwc(stdin);
    std::wprintf(L"%d\n", std::getwchar() == WEOF);
    char s[16] = "";
    wchar_t set[16] = L"", ch[3] = L"";
    int at = 0;
    n = std::swscanf(L"  ab1 xyzw q\u00e9r", L"%2s%d %2lc%l[a-z] %n", s, &a, ch, set, &at);
    std::wprintf(L"%d: %s %d %lc%lc %ls %d\n", n, s, a, ch[0], ch[1], set, at);
    n = std::swscanf(L"q\u00e9r]", L"%s", s);
    std::wprintf(L"%d %s\n", n, s);
    long long big = 0;
    unsigned u = 0;
    short sh = 0;
    float f = 0;
    n = std::swscanf(L"-9000000000 ff 077 1.5,x", L"%lld %x %hi %f%*[,]%l[^y]", &big, &u, &sh, &f, w);
    std::wprintf(L"%d: %lld %u %d %.2f %ls\n", n, big, u, sh, f, w);
    std::wprintf(L"%d %d %d\n", std::swscanf(L"", L"%d", &a), std::swscanf(L"x", L"%d", &a), std::swscanf(L"5 x", L"%d %d", &a, &b));
    std::wprintf(L"%d %d\n", std::swscanf(L"50%", L"%d%%", &a), a);
    return 0;
}
`,
    }),
    tut({
        id: "t_wide_strings", stage: 11, status: "supported", title: "T79: Wide string conversion, splitting, comparison and time",
        code: c`#include <cerrno>
#include <cinttypes>
#include <climits>
#include <clocale>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <cwchar>
static const char *plain(const wchar_t *w) {
    static char text[256];
    std::mbstate_t st{};
    std::wcsrtombs(text, &w, sizeof(text), &st);
    return text;
}
int main() {
    std::setlocale(LC_CTYPE, "C.UTF-8");
    wchar_t *end = nullptr;
    std::printf("%lld %d\n", std::wcstoll(L"  -123abc", &end, 10), *end == L'a');
    std::printf("%lu %llu\n", std::wcstoul(L"0x1F", nullptr, 0), std::wcstoull(L"777", nullptr, 8));
    std::printf("%d", std::wcstoull(L"99999999999999999999999", nullptr, 10) == ULLONG_MAX);
    std::printf("%d", errno == ERANGE);
    std::printf("%d", std::wcstoll(L"-99999999999999999999999", nullptr, 10) == LLONG_MIN);
    const wchar_t *none = L"zz";
    std::printf("%d%d\n", (int)std::wcstoul(none, &end, 10), end == none);
    std::printf("%.3f %.3f\n", std::wcstof(L"1.25x", &end), (double)std::wcstold(L"-2.5e2", nullptr));
    std::printf("%lld %llu\n", (long long)std::wcstoimax(L"-44", nullptr, 10), (unsigned long long)std::wcstoumax(L"z", nullptr, 36));
    wchar_t text[] = L"one,two;;three", *state = nullptr;
    for (wchar_t *t = std::wcstok(text, L",;", &state); t != nullptr; t = std::wcstok(nullptr, L",;", &state)) {
        std::printf("<%s>", plain(t));
    }
    wchar_t copy[8];
    std::printf("\n%d %d %d\n", std::wcscoll(L"a", L"b") < 0, (int)std::wcsxfrm(copy, L"abc", 8), std::wcscmp(copy, L"abc"));
    std::mbstate_t st{};
    const char *mb = "h\u00e9\u20ac!";
    std::printf("%d %d %d\n", (int)std::mbrlen(mb, 9, &st), (int)std::mbrlen(mb + 1, 9, &st), (int)std::mbrlen(mb + 3, 9, &st));
    const char *src = mb;
    wchar_t w[8];
    int n = (int)std::mbsrtowcs(nullptr, &src, 0, &st);
    std::printf("%d %d ", n, src == mb);
    n = (int)std::mbsrtowcs(w, &src, 8, &st);
    std::printf("%d %d %x\n", n, src == nullptr, (unsigned)w[2]);
    const wchar_t *ws = w;
    char back[16];
    n = (int)std::wcsrtombs(back, &ws, 4, &st);
    std::printf("%d %d ", n, (int)(ws - w));
    n = (int)std::wcsrtombs(back + n, &ws, 12, &st);
    std::printf("%d %d %d\n", n, ws == nullptr, std::strcmp(back, mb));
    std::tm t{};
    t.tm_year = 125; t.tm_mon = 11; t.tm_mday = 5; t.tm_wday = 5; t.tm_yday = 338; t.tm_hour = 15; t.tm_min = 4; t.tm_sec = 9;
    wchar_t when[128];
    std::size_t len = std::wcsftime(when, 128, L"%A %a %B %b %d %e %F %D %T %R %I %p %j %u %w %y %C", &t);
    std::printf("%d %s\n", (int)len, plain(when));
    len = std::wcsftime(when, 128, L"%c|%x|%X|%r|%U %W %V %G %g|%h %%", &t);
    std::printf("%d %s\n", (int)len, plain(when));
    std::printf("%d\n", (int)std::wcsftime(when, 5, L"%F", &t));
    return 0;
}
`,
    }),
    tut({
        id: "t_c_library_rest", stage: 11, status: "supported", title: "T80: asctime, ctime, timespec_get, strcoll, strxfrm, mblen, setvbuf modes",
        code: c`#include <clocale>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
int main() {
    std::setvbuf(stdout, nullptr, _IOLBF, BUFSIZ);
    std::time_t t = 86400 * 40 + 3661;
    std::printf("%s", std::ctime(&t));
    std::tm tm = *std::gmtime(&t);
    std::printf("%s", std::asctime(&tm));
    std::timespec ts{};
    std::printf("%d %d\n", std::timespec_get(&ts, TIME_UTC) == TIME_UTC, ts.tv_sec > 1000000);
    char x[8];
    std::printf("%d %d %s\n", std::strcoll("abc", "abd") < 0, (int)std::strxfrm(x, "hello", 8), x);
    std::setlocale(LC_CTYPE, "C.UTF-8");
    std::printf("%d %d %d\n", std::mblen("a", 4), std::mblen("\u00e9", 4), std::mblen("", 1));
    return 0;
}
`,
    }),
    tut({
        id: "t_printf_wide_args", stage: 11, status: "supported", title: "T82: Wide strings and characters in printf and sscanf (%ls, %lc)",
        code: c`#include <clocale>
#include <cstdio>
#include <cwchar>
int main() {
    std::setlocale(LC_CTYPE, "C.UTF-8");
    std::printf("%ls|%lc|%6ls|%-4ls|%.2ls\n", L"wide", L'x', L"ab", L"cd", L"xyz");
    std::printf("%ls %lc\n", L"\u00e9\u20ac", L'\u03c0');
    wchar_t w[16] = L"";
    std::sscanf("some text", "%ls", w);
    std::printf("%d\n", (int)std::wcslen(w));
    return 0;
}
`,
    }),
    tut({
        id: "t_strftime", stage: 11, status: "supported", title: "T83: strftime with every kind of field",
        code: c`#include <cstdio>
#include <ctime>
int main() {
    std::time_t t = 86400LL * 20000 + 3600 * 15 + 61;
    char text[128];
    std::size_t n = std::strftime(text, sizeof(text), "%A %a %B %b %e %j %U %w %y|%I:%M %p|%c|%x %X|%F %T|%G-W%V-%u", std::gmtime(&t));
    std::printf("%d %s\n", (int)n, text);
    std::printf("%d\n", (int)std::strftime(text, 4, "%Y-%m", std::gmtime(&t)));
    return 0;
}
`,
    }),
    tut({
        id: "t_all_c_wrappers", stage: 11, status: "supported", title: "T76: Every C wrapper header, with its names in std",
        code: c`#include <cassert>
#include <cctype>
#include <cerrno>
#include <cfenv>
#include <cfloat>
#include <cinttypes>
#include <climits>
#include <clocale>
#include <cmath>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <cuchar>
#include <cwchar>
#include <cwctype>
#include <type_traits>
template <typename A, typename B> static int same() { return std::is_same<A, B>::value; }
static int total(int n, ...) {
    std::va_list ap;
    va_start(ap, n);
    int s = 0;
    for (int i = 0; i < n; ++i) s += va_arg(ap, int);
    va_end(ap);
    return s;
}
int main() {
    std::printf("%d%d%d%d\n", same<decltype(std::pow(2, 3)), double>(), same<decltype(std::pow(2.0f, 3.0f)), float>(),
        same<decltype(std::pow(2.0f, 3)), double>(), same<decltype(std::sqrt(2.0L)), long double>());
    std::printf("%d%d%d%d\n", same<decltype(abs(2.5)), double>(), same<decltype(std::abs(2L)), long>(),
        same<decltype(std::fma(1.0f, 2.0f, 3)), double>(), same<decltype(std::lround(2.5f)), long>());
    std::printf("%.3f %.3f %.3f\n", std::hypot(1.0, 2.0, 2.0), std::pow(2, 10), std::fmax(1, 2.5f));
    std::printf("%d %d %d\n", (int)std::isless(1, 2.5), (int)std::isunordered(NAN, 1.0), std::ilogb(8));
    std::byte b{ 0x0f };
    b = (b << 4) | std::byte{ 1 };
    std::printf("%d %d\n", std::to_integer<int>(b), std::to_integer<int>(~b & std::byte{ 0xff }));
    errno = ERANGE;
    std::printf("%d %d\n", errno == ERANGE, total(3, 1, 2, 3));
    std::printf("%d %d\n", std::fegetround() == FE_TONEAREST, std::fetestexcept(FE_ALL_EXCEPT) == 0);
    std::printf("%s %d\n", std::localeconv()->decimal_point, std::setlocale(LC_ALL, "C") != nullptr);
    std::printf("%" PRId64 " %d\n", (std::int64_t)std::strtoimax("-99", nullptr, 10), (int)std::imaxabs(-5));
    std::mbstate_t st{};
    char32_t c32 = 0;
    std::printf("%d %x\n", (int)std::mbrtoc32(&c32, "A", 1, &st), (unsigned)c32);
    std::printf("%d %d %d\n", (int)std::wcslen(L"wide"), std::wcscmp(L"a", L"b") < 0, std::iswalpha(L'x') != 0);
    wchar_t w = 0;
    char mb[8] = "";
    std::printf("%d %c %d %s\n", std::mbtowc(&w, "Q", 1), (char)w, std::wctomb(mb, L'R'), mb);
    std::lldiv_t d = std::div(17LL, 5LL);
    std::printf("%d %d %d %d\n", (int)d.quot, (int)d.rem, INT_MAX == 2147483647, DBL_DIG);
    std::printf("%d %d\n", std::toupper('q'), (int)std::strlen("four"));
    std::time_t t = 0;
    assert(std::gmtime(&t)->tm_year == 70);
    return 0;
}
`,
    }),
    tut({
        id: "t_noncopyable_members", stage: 7, status: "supported", title: "T81: Classes with members that cannot be copied or assigned",
        code: c`#include <cstdio>
#include <type_traits>
struct Pinned { int v; Pinned(int x) : v(x) {} Pinned(const Pinned &) = delete; Pinned &operator=(const Pinned &) = delete; };
struct MoveOnly {
    int v;
    MoveOnly(int x) : v(x) {}
    MoveOnly(MoveOnly &&o) : v(o.v) { o.v = -1; std::printf("[move %d]", v); }
    MoveOnly &operator=(MoveOnly &&o) { v = o.v; o.v = -2; std::printf("[assign %d]", v); return *this; }
};
struct Holder { Pinned p; int n; Holder(int a) : p(a), n(a * 2) {} };
struct Derived : Pinned { int extra = 5; Derived() : Pinned(4) {} };
struct Owner { MoveOnly m; int n; Owner(int a) : m(a), n(a + 1) {} };
struct Defaulted { MoveOnly m; Defaulted(int a) : m(a) {} Defaulted(Defaulted &&) = default; Defaulted(const Defaulted &) = default; };
struct Ref { int &r; const int c; Ref(int &x) : r(x), c(x) {} };
template <typename T> struct Box { T t; Box(int x) : t(x) {} };
static Owner make(int n) { Owner o(n); o.n = 100; return o; }
int main() {
    Holder h(3);
    Derived d;
    std::printf("%d %d %d %d\n", h.p.v, h.n, d.v, d.extra);
    Owner a(1);
    Owner b(static_cast<Owner &&>(a));
    std::printf("%d %d %d\n", a.m.v, b.m.v, b.n);
    a = static_cast<Owner &&>(b);
    std::printf("%d %d\n", a.m.v, b.m.v);
    a = make(7);
    std::printf("%d %d\n", a.m.v, a.n);
    Defaulted e(8), f(static_cast<Defaulted &&>(e));
    std::printf("%d %d\n", e.m.v, f.m.v);
    int x = 9;
    Ref r(x), s(r);
    x = 10;
    std::printf("%d %d\n", s.r, s.c);
    Box<Pinned> bp(6);
    std::printf("%d\n", bp.t.v);
    return 0;
}
`,
    }),
    tut({
        id: "t_assignment_results", stage: 10, status: "supported", title: "T75: Using the result of =, += and ++ as an object, and = { }",
        code: c`#include <cstdio>
struct P { int x, y; P &bump() { ++x; return *this; } };
struct V { int n; V(int a = 0, int b = 0) : n(a * 10 + b) {} };
static int &set(int &a, int b) { return a = b; }
static int &up(int &a) { return ++a; }
static void twice(int &a) { a *= 2; }
static int calls = 0;
static int *next(int *p) { ++calls; return p; }
int main() {
    int a = 1, b = 5;
    twice(a = b);
    twice(a += 1);
    set(a, 3) += up(b);
    ++(++a);
    (b = 7) -= 2;
    *&(a += 1) += 4;
    int *q = &(*next(&b) += 10);
    std::printf("%d %d %d %d\n", a, b, *q, calls);
    P p{ 1, 2 }, r;
    r = { 3, 4 };
    (p = r).bump().bump();
    std::printf("%d %d %d\n", p.x, p.y, (r = p).x);
    r = {};
    V v;
    v = { 4, 2 };
    int n = 9;
    n = {};
    std::printf("%d %d %d %d\n", r.x, r.y, v.n, n);
    for (int i = n == 0 ? 2 : 1; i < 4; ++i) std::printf("%d", i);
    return 0;
}
`,
    }),
    tut({
        id: "t_wide_literals", stage: 10, status: "supported", title: "T74: wchar_t, char16_t, char32_t, prefixed literals and __func__",
        code: c`#include <cstdio>
int kind(char) { return 1; }
int kind(wchar_t) { return 2; }
int kind(char16_t) { return 3; }
int kind(char32_t) { return 4; }
int kind(int) { return 5; }
int kind(unsigned) { return 6; }
template <typename T, int N> int length(const T (&)[N]) { return N - 1; }
static const wchar_t *const global_text = L"global";
struct Wide { char16_t s[4]; Wide() : s{ u"xy" } {} const char *name() { return __func__; } };
int main() {
    const wchar_t w[] = L"a\u00e9\U0001F600";
    const char16_t u16[] = u"\U0001F600z";
    const char32_t u32[] = U"\x41\u4e2d";
    const char u8s[] = u8"\u00e9";
    std::printf("%d%d%d%d%d%d\n", kind('a'), kind(L'a'), kind(u'a'), kind(U'a'), kind(+L'a'), kind(+U'a'));
    std::printf("%d %d %d %d\n", length(w), length(u16), length(u32), length(u8s));
    std::printf("%x %x %x %x\n", (unsigned)w[1], (unsigned)w[2], (unsigned)u16[0], (unsigned)u16[1]);
    std::printf("%x %x %x\n", (unsigned)u32[1], (unsigned char)u8s[0], (unsigned char)u8s[1]);
    std::printf("%s|%s\n", "\u20ac", R"x(raw\n)")x" "tail");
    std::printf("%d %d %d\n", (int)global_text[5], (int)sizeof(L"ab" L"c"), (int)(L"ab" "c")[2]);
    Wide v;
    std::printf("%d %d %s %s %d\n", v.s[1], v.s[3], v.name(), __func__, (int)sizeof(__func__));
    return 0;
}
`,
    }),
    tut({
        id: "t_temporary_lifetimes", stage: 11, status: "supported", title: "T84: When temporaries, returned objects and aggregate members are made and destroyed",
        code: c`#include <cstdio>
struct S {
    int v;
    static int live;
    S(int x) : v(x) { ++live; std::printf("+%d ", v); }
    S(const S &o) : v(o.v + 100) { ++live; std::printf("c%d ", v); }
    S(S &&o) : v(o.v + 1000) { ++live; o.v = -o.v; std::printf("m%d ", v); }
    S &operator=(const S &o) { v = o.v; std::printf("=%d ", v); return *this; }
    ~S() { --live; std::printf("-%d ", v); }
    int get() const { return v; }
};
int S::live = 0;
static S make(int n) { return S(n); }
static S pass(S s) { return s; }
static int by_ref(const S &s) { return s.v; }
static int by_val(S s) { return s.v; }
static void end(const char *t) { std::printf("| %s %d\n", t, S::live); }
static int with_default(const S &s = S(77)) { return s.v; }
static int with_conv(const S &s = 78) { return s.v; }
struct M { S a; int b; S c; };
struct H { S m; H() : m(make(5)) {} H(int k) : m(S(k)) {} };
static S both(bool b, const S &x) { return b ? x : S(9); }
struct Conv { operator S() const { return S(60); } };
static S g_s = make(500);
int main() {
    end("global");
    make(1); end("discard");
    std::printf("%d ", make(2).get()); end("member");
    by_ref(make(3)); end("ref");
    by_val(make(4)); end("value");
    by_val(5); end("convert value");
    by_ref(6); end("convert ref");
    { S x = make(7); end("init"); } end("scope");
    { S x(make(8)); S y{ make(9) }; end("init2"); } end("scope");
    { M m{ make(1), 2, 3 }; end("agg"); } end("scope");
    { M *m = new M{ 1, 2, make(3) }; end("new agg"); delete m; } end("deleted");
    { M m[2] = { { 1, 2, 3 }, { make(4), 5, 6 } }; end("arr"); } end("scope");
    { H h; H k(3); end("ctor init"); } end("scope");
    with_default(); end("default"); with_default(); end("default");
    with_conv(); end("default conv");
    { S t = both(true, S(1)); S u = both(false, S(2)); end("cond"); } end("scope");
    { bool f = S::live > 0; S c = f ? make(1) : make(2); end("cond2"); } end("scope");
    { S c = (by_ref(1), make(2)); end("comma"); } end("scope");
    { S c = Conv(); end("conv op"); by_val(Conv()); end("conv arg"); } end("scope");
    pass(pass(S(1))); end("nested");
    { const S &r = make(3); end("extend"); std::printf("%d ", r.v); } end("scope");
    { S a(1); a = make(2); end("assign"); a = { 3 }; end("assign brace"); } end("scope");
    { static S st = make(40); end("static"); }
    if (make(1).get() == 1) end("if");
    for (int i = 0; by_ref(make(i)) < 2; ++i) end("for");
    int k = 0;
    while (make(k).get() < 1) { ++k; end("while"); }
    switch (make(3).get()) { case 3: end("switch"); }
    { S arr[3] = { 1, make(2), S(3) }; end("arr2"); } end("scope");
    auto lam = [](int q) { return S(q); };
    lam(12); end("lambda");
    S (*fp)(int) = make;
    fp(13); end("fn ptr");
    return 0;
}
`,
    }),
    tut({
        id: "t_declaration_lifetimes", stage: 11, status: "supported", title: "T85: Lifetimes in returns, loops, conditions, bindings, statics and captures",
        code: c`#include <cstdio>
#include <initializer_list>
struct L {
    int id;
    L(int i) : id(i) { if (id < 50) std::printf("+%d ", id); }
    L(const L &o) : id(o.id + 100) { std::printf("c%d ", id); }
    L(L &&o) : id(o.id + 1000) { o.id = 0; std::printf("m%d ", id); }
    ~L() { if (id != 60) std::printf("-%d ", id); } // the order of template statics is unspecified
    explicit operator bool() const { return id > 0; }
};
static void nl(const char *t) { std::printf("| %s\n", t); }
struct Agg { L a; int n = 7; L b = 9; };
struct Base { L x; Base(int i) : x(i) {} };
struct Der : Base { L y; Der() : Base(1), y(2) {} };
static L pick(int n) {
    L a(1);
    if (n == 0) return a;
    L b(2);
    if (n == 1) return b;
    return L(3);
}
static L named(int n) { L r(n); r.id += 1; return r; }
static L loop_ret() { for (int i = 0; i < 3; ++i) { L t(i); if (i == 1) return t; } return 99; }
static L from_param(L p) { return p; }
static Agg make_agg() { return { 1, 2, 3 }; }
static int sum(std::initializer_list<L> l) { int s = 0; for (const L &x : l) s += x.id; return s; }
static const L &ref_pass(const L &l) { return l; }
struct Range {
    L items[2];
    Range() : items{ 1, 2 } {}
    ~Range() { std::printf("~Range "); }
    L *begin() { return items; }
    L *end() { return items + 2; }
};
struct Counter { static L shared; static int n; };
L Counter::shared(50);
int Counter::n = 4 + 1;
template <typename T> struct TS { static L s; };
template <typename T> L TS<T>::s(60);
template <typename T> const T tval = T(8);
static L &st() { static L s(70); return s; }
static void early(int n) { static L z(80); if (n) return; std::printf("late "); }
struct NoDef { int v; NoDef(int x) : v(x) {} };
struct HasNo { NoDef m; int k; };
union U { int i; float f; };
int main() {
    nl("start");
    { L v = pick(0); nl("pick0"); } nl("");
    { L v = pick(1); nl("pick1"); } nl("");
    { L v = pick(2); nl("pick2"); } nl("");
    { L v = named(4); nl("named"); } nl("");
    { L v = loop_ret(); nl("loop ret"); } nl("");
    { L v = from_param(5); nl("param"); } nl("");
    { Agg a = make_agg(); std::printf("%d ", a.n); nl("agg ret"); } nl("");
    { Agg a{ 1 }; std::printf("%d %d ", a.n, a.b.id); nl("agg defaults"); } nl("");
    { Der d; Der e(d); nl("derived copy"); } nl("");
    std::printf("%d ", sum({ 1, 2, L(3) })); nl("init list");
    { std::initializer_list<L> l = { 1, 2 }; std::printf("%d ", (int)l.size()); nl("list var"); } nl("");
    std::printf("%d ", ref_pass(6).id); nl("ref pass");
    for (L &l : Range()) { std::printf("i%d ", l.id); } nl("range temp");
    for (L l : { L(1), L(2) }) { if (l.id > 100) { std::printf("br "); break; } } nl("range list break");
    if (L c = 3) { nl("if decl"); } nl("");
    if (L c(0); c) nl("no"); else nl("if init"); nl("");
    int n = 2;
    while (L w = n) { --n; if (n == 1) continue; std::printf("body "); } nl("while decl");
    for (L i(0); i.id < 3; ++i.id) { if (i.id == 1) break; } nl("for init break");
    switch (L s(2); s.id) { case 2: std::printf("two "); break; default: break; } nl("switch init");
    { L arr[3] = { 1, 2 , 3 }; auto &[a, b, c] = arr; std::printf("%d%d%d ", a.id, b.id, c.id); nl("bind arr"); } nl("");
    { auto [a, k, b] = make_agg(); std::printf("%d%d%d ", a.id, k, b.id); nl("bind agg"); } nl("");
    { const auto &[a, k, b] = make_agg(); std::printf("%d%d%d ", a.id, k, b.id); nl("bind ref"); } nl("");
    { L &&r = L(4); const L &s = true ? L(5) : L(6); std::printf("%d%d ", r.id, s.id); nl("extended"); } nl("");
    { const L &m = Agg{ 1, 2, 3 }.b; std::printf("%d ", m.id); nl("member ext"); } nl("");
    std::printf("%d %d %d ", Counter::shared.id, Counter::n, TS<int>::s.id); nl("statics");
    std::printf("%d %d ", tval<int>, (int)tval<double>); nl("var templates");
    std::printf("%d ", st().id); std::printf("%d ", st().id); nl("local static");
    early(1); early(0); nl("early");
    { HasNo h{ 5, 6 }; HasNo hs[2] = { { 1, 2 }, { 3, 4 } }; std::printf("%d%d%d ", h.m.v, hs[1].m.v, hs[0].k); nl("no default"); }
    { auto f = [v = L(3)](int k) { return v.id + k; }; std::printf("%d ", f(1)); auto g = f; std::printf("%d ", g(1)); nl("capture"); } nl("");
    { L o(1); auto f = [o] { return o.id; }; std::printf("%d ", f()); nl("capture copy"); } nl("");
    { U u{ 3 }; U z{}; std::printf("%d%d ", u.i, z.i); nl("union"); }
    { bool t = L(1) && L(0) || L(2); std::printf("%d ", t); nl("short circuit"); }
    { int x = n > 5 ? L(1).id : L(2).id; std::printf("%d ", x); nl("cond temp"); }
    goto done;
done:
    nl("end");
    return 0;
}
`,
    }),
    tut({
        id: "t_function_refs", stage: 11, status: "supported", title: "T86: References to functions in constructors and std::function",
        code: c`#include <cstdio>
#include <functional>
static int sub(int a, int b) { return a - b; }
template <typename F> struct Hold { F f; Hold(F g) : f(static_cast<F &&>(g)) {} };
template <typename F> struct Hold2 { F f; template <typename U> Hold2(U &&g) : f(static_cast<U &&>(g)) {} };
int main() {
    Hold<int (*)(int, int)> h(sub);
    std::printf("%d\n", h.f == sub);
    Hold2<int (*)(int, int)> h2(sub);
    std::printf("%d\n", h2.f == sub);
    std::function<int(int, int)> f(sub);
    std::printf("%d\n", (bool)f);
    std::printf("%d\n", f(9, 4));
    int calls = 0;
    std::function<int(int)> g = [&calls](int x) { ++calls; return x * x; };
    std::printf("%d\n", (bool)g);
    std::printf("%d\n", g(4));
    std::function<int(int, int)> f2 = sub;
    std::printf("%d\n", (bool)f2);
    std::printf("%d\n", f2(9, 4));
    return 0;
}
`,
    }),
    tut({
        id: "t_static_member_constants", stage: 11, status: "supported", title: "T87: Static member constants made from other constants",
        code: c`#include <cstdio>
template <unsigned N> struct Fact { static const unsigned value = N * Fact<N - 1>::value; };
template <> struct Fact<0> { static const unsigned value = 1; };
struct P { static const unsigned value = 3; static const unsigned twice = value * 2; };
int main() {
    std::printf("%d %d %d %d %d\n", (int)P::twice, (int)Fact<0>::value, (int)Fact<1>::value, (int)Fact<2>::value, (int)Fact<10>::value);
    int a[Fact<3>::value];
    std::printf("%d\n", (int)sizeof(a));
    return 0;
}
`,
    }),
    tut({
        id: "t_new_delete_forms", stage: 11, status: "supported", title: "T88: Every form of new and delete",
        code: c`#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <new>
struct T {
    int v;
    T() : v(-1) { std::printf("+d "); }
    T(int x) : v(x) { std::printf("+%d ", v); }
    ~T() { std::printf("-%d ", v); }
};
struct Plain { int a, b; int c = 9; };
template <typename U> struct Box { U u; Box(U x) : u(x) {} };
struct alignas(64) Wide { char c; Wide() : c('w') {} ~Wide() { std::printf("~Wide "); } };
struct D8 { double d; ~D8() { std::printf("~D8 "); } };
using Row = int[3];
struct ToPtr { int *p; operator int *() const { return p; } };
static int pick(int n) { std::printf("[%d]", n); return n; }
static void nl(const char *s) { std::printf("| %s\n", s); }
int main() {
    int *a = new int, *b = new int(), *c = new int(5), *d = new int{ 6 };
    *a = 4;
    std::printf("%d%d%d%d ", *a, *b, *c, *d); nl("int");
    delete a; delete b; delete c; delete d;
    const int *ci = new const int(7);
    int **pp = new int *(nullptr), *const *cp = new int *const(nullptr);
    std::printf("%d %d %d ", *ci, *pp == nullptr, *cp == nullptr); nl("const and pointers");
    delete ci; delete pp; delete cp;
    auto *x = new auto(2.5);
    Box<long> *bx = new Box(8L);
    std::printf("%.1f %ld ", *x, bx->u); nl("deduced");
    delete x; delete bx;
    int n = pick(3);
    int *arr = new int[n](), *lst = new int[5]{ 1, 2 }, *open = new int[]{ 7, 8, 9 };
    char *str = new char[]{ "abc" }, *str2 = new char[6]{ "xy" };
    std::printf("%d %d%d%d %d %s %s %d ", arr[2], lst[0], lst[1], lst[4], open[2], str, str2, str2[5]); nl("arrays");
    delete[] arr; delete[] lst; delete[] open; delete[] str; delete[] str2;
    int(*grid)[4] = new int[n][4]();
    Row *row = new Row[2]{ { 1, 2, 3 }, { 4 } };
    int *one = new Row{ 5, 6, 7 };
    std::printf("%d %d %d %d ", grid[2][3], row[0][2], row[1][0], one[2]); nl("rows");
    delete[] grid; delete[] row; delete[] one;
    int **pa = new int *[2]{ nullptr, &n };
    int (**fa)(int) = new (int (*[2])(int)){ pick, pick };
    std::printf("%d ", *pa[1]); fa[1](4); nl("pointer arrays");
    delete[] pa; delete[] fa;
    T *t = new T[3]{ 1, 2 }; nl("objects"); delete[] t; nl("");
    T(*tt)[2] = new T[n][2]; nl("object rows"); delete[] tt; nl("");
    T *none = new T[0]; delete[] none; nl("empty");
    D8 *d8 = new D8[2]; std::printf("%d ", (int)((std::uintptr_t)d8 % 8)); delete[] d8; nl("double array");
    Wide *w = new Wide, *wa = new Wide[2];
    std::printf("%d %d %c ", (int)((std::uintptr_t)w % 64), (int)((std::uintptr_t)wa % 64), wa[1].c);
    delete w; delete[] wa; nl("aligned");
    Plain *p = new Plain{ 1, 2 }, *pz = new Plain();
    std::printf("%d%d%d %d%d%d ", p->a, p->b, p->c, pz->a, pz->b, pz->c); nl("aggregate");
    delete p; delete pz;
    alignas(T) unsigned char raw[3 * sizeof(T)];
    T *q = new (raw) T(pick(10));
    T *q2 = ::new (static_cast<void *>(raw + sizeof(T))) T{ 11 };
    std::printf("%d %d ", (void *)q == (void *)raw, std::launder(q2)->v); nl("placement");
    q->~T(); q2->~T(); nl("");
    T *q3 = new (raw) T[3]; q3[2].~T(); q3[1].~T(); q3[0].~T(); nl("placement array");
    T *nt = new (std::nothrow) T(12); delete nt;
    volatile unsigned huge = 0x3fffff00u;
    int *volatile big = new (std::nothrow) int[huge];
    T *volatile bigt = new (std::nothrow) T[huge];
    std::printf("%d %d ", big == nullptr, bigt == nullptr); nl("nothrow");
    T *nul = nullptr; delete nul; delete[] nul; delete[] big; nl("null");
    ToPtr conv{ new int(3) }; delete conv;
    void *m = ::operator new(40), *ma = operator new[](24);
    void *mn = ::operator new(8, std::nothrow), *mal = ::operator new(100, std::align_val_t(128));
    std::printf("%d %d %d ", m != nullptr && ma != nullptr, mn != nullptr, (int)((std::uintptr_t)mal % 128)); nl("by name");
    ::operator delete(m); operator delete[](ma); ::operator delete(mn, std::nothrow);
    ::operator delete(mal, std::align_val_t(128));
    T *chain = new T(*new T(20)); delete chain; nl("nested");
    const T &r = *new T(T(30).v + 1); nl("temporary in init"); delete &r; nl("");
    std::printf("%d %d", new int[2] != nullptr, sizeof(std::align_val_t) == sizeof(std::size_t)); nl("");
    return 0;
}
`,
    }),
    tut({
        id: "t_class_new_and_named_operators", stage: 11, status: "supported", title: "T89: Class-specific new and delete, and operator functions called by name",
        code: c`#include <cstdio>
#include <cstdlib>
#include <new>
static void nl(const char *s) { std::printf("| %s\n", s); }
struct Pool {
    static char mem[256];
    static int used;
    void *take(std::size_t n) { char *p = mem + used; used += (int)((n + 7) & ~(std::size_t)7); return p; }
};
char Pool::mem[256];
int Pool::used = 0;
struct C {
    int v;
    C(int x = 0) : v(x) {}
    ~C() { std::printf("~%d ", v); }
    static void *operator new(std::size_t n) { std::printf("new %d ", (int)n); return ::operator new(n); }
    static void operator delete(void *p) { std::printf("del "); ::operator delete(p); }
    void *operator new[](std::size_t n) { std::printf("new[] %d ", (int)n); return ::operator new[](n); }
    void operator delete[](void *p, std::size_t n) { std::printf("del[] %d ", (int)n); ::operator delete[](p); }
    void *operator new(std::size_t n, Pool &pool, const char *tag) { std::printf("pool %s ", tag); return pool.take(n); }
    void *operator new(std::size_t, void *p) { std::printf("in place "); return p; }
    void operator delete(void *, Pool &, const char *) {}
};
struct Sub : C { double d; Sub() : C(5), d(1) {} };
struct Shape {
    virtual ~Shape() { std::printf("~Shape "); }
    virtual int area() const { return 0; }
};
struct Square : Shape {
    int s;
    char pad[20];
    Square(int x) : s(x) {}
    ~Square() override { std::printf("~Square "); }
    int area() const override { return s * s; }
    void *operator new(std::size_t n) { std::printf("square new %d ", (int)n); return std::malloc(n); }
    void operator delete(void *p, std::size_t n) { std::printf("square del %d ", (int)n); std::free(p); }
};
struct Tiny : Square { Tiny() : Square(2) {} };
struct Abstract { virtual ~Abstract() = 0; virtual void go() = 0; };
Abstract::~Abstract() { std::printf("~Abstract "); }
struct Real : Abstract { void go() override { std::printf("go "); } };
template <typename T> struct Counted {
    static int live;
    void *operator new(std::size_t n) { ++live; return ::operator new(n); }
    void operator delete(void *p) { --live; ::operator delete(p); }
};
template <typename T> int Counted<T>::live = 0;
struct Node : Counted<Node> { int k; Node *next; Node(int a, Node *b) : k(a), next(b) {} };
struct Fails {
    int v = 1;
    static void *operator new(std::size_t) noexcept { return nullptr; }
    static void operator delete(void *) { std::printf("never "); }
    Fails() { std::printf("never "); }
};
struct NoHeap { void *operator new(std::size_t) = delete; int v = 3; };
struct Meter {
    int n;
    Meter operator+(int k) const { return Meter{ n + k }; }
    Meter &operator+=(int k) { n = n + k; return *this; }
    int operator()(int k) const { return n * k; }
    int operator[](int k) const { return operator()(k) + this->operator()(1); }
    bool operator==(const Meter &o) const { return n == o.n; }
    Meter &twice() { return operator+=(n); }
};
namespace units {
struct Kilo { int n; };
Kilo operator-(Kilo a, Kilo b) { return { a.n - b.n }; }
int operator*(Kilo a, int b) { return a.n * b; }
template <typename T> int operator<<(Kilo a, T b) { return a.n + (int)b; }
}
struct Base { int b = 1; Base &operator=(const Base &o) { b = o.b + 100; return *this; } };
struct Child : Base { int c = 2; Child &operator=(const Child &o) { Base::operator=(o); c = o.c; return *this; } };
int main() {
    C *c = new C(1); delete c; nl("class new");
    C *a = new C[3]; a[1].v = 1; delete[] a; nl("class array");
    Pool pool; C *q = new (pool, "tag") C(2); q->~C(); std::printf("%d ", Pool::used); nl("extra arguments");
    alignas(C) char raw[sizeof(C)]; C *r = new (raw) C(3); r->~C(); nl("class placement");
    C *g = ::new C(4); ::delete g; nl("global");
    C *s = new Sub; delete static_cast<Sub *>(s); nl("inherited");
    Shape *sh = new Square(3); std::printf("%d ", sh->area()); delete sh; nl("virtual");
    sh = new Tiny; delete sh; nl("derived");
    sh = new Shape; delete sh; nl("base");
    Abstract *ab = new Real; ab->go(); delete ab; nl("abstract");
    Node *n = nullptr;
    for (int i = 0; i < 4; ++i) n = new Node(i, n);
    std::printf("%d ", Node::live);
    while (n != nullptr) { Node *next = n->next; std::printf("%d ", n->k); delete n; n = next; }
    std::printf("%d ", Node::live); nl("template base");
    Fails *f = new Fails; std::printf("%d ", f == nullptr); delete f; nl("null result");
    NoHeap *nh = ::new NoHeap; std::printf("%d ", nh->v); ::delete nh; nl("deleted new");
    void *m = C::operator new(4); C::operator delete(m); nl("member by name");
    Meter m1{ 5 }, m2 = m1.operator+(3);
    std::printf("%d %d %d %d ", m2.n, m1[4], m1.operator==(m2), m1.twice().n); nl("member operators");
    units::Kilo k = units::operator-(units::Kilo{ 9 }, units::Kilo{ 2 });
    std::printf("%d %d %d ", k.n, operator*(k, 3), units::operator<<(k, 1.5)); nl("free operators");
    Child c1, c2; c1.b = 7; c1.c = 8; c2 = c1; std::printf("%d %d ", c2.b, c2.c); nl("base assignment");
    int Meter::*pm = &Meter::n; int (Meter::*call)(int) const = &Meter::operator();
    std::printf("%d %d ", m1.*pm, (m1.*call)(2)); nl("operator address");
    return 0;
}
`,
    }),
    tut({
        id: "t_replaced_new", stage: 11, status: "supported", title: "T90: Replacing the global new and delete, and the new-handler",
        code: c`#include <cstdio>
#include <cstdlib>
#include <new>
static bool talk = false;
static int live = 0;
static void *volatile sink;
template <typename T> static T *keep(T *p) { sink = (void *)p; return static_cast<T *>(sink); }
void *operator new(std::size_t n) {
    void *p = std::malloc(n);
    if (talk) std::printf("new %d ", (int)n);
    ++live;
    return p;
}
void operator delete(void *p) noexcept {
    if (talk) std::printf("del ");
    --live;
    std::free(p);
}
struct D { int v = 1; ~D() {} };
struct V { virtual ~V() {} int x = 0; };
struct W : V { int y[5]; };
int main() {
    talk = true;
    int *a = keep(new int); delete a; std::printf("| int\n");
    double *b = keep(new double[4]); delete[] b; std::printf("| array\n");
    D *d = keep(new D[3]); delete[] d; std::printf("| objects\n");
    V *v = keep(new W); delete v; std::printf("| virtual\n");
    void *p = keep(operator new[](10)); operator delete[](p); std::printf("| by name\n");
    void *q = keep(operator new(6)); operator delete(q, 6u); std::printf("| sized\n");
    talk = false;
    std::printf("%d\n", live);
    std::set_new_handler([] { std::printf("handler\n"); std::exit(0); });
    std::printf("%d\n", std::get_new_handler() != nullptr);
    void *r = keep(::operator new(100, std::align_val_t(256)));
    std::printf("%d\n", (int)(reinterpret_cast<unsigned long>(r) % 256));
    ::operator delete(r, std::align_val_t(256));
    volatile unsigned huge = 0xffffff00u;
    sink = ::operator new(huge, std::align_val_t(64));
    return 1;
}
`,
    }),
    tut({
        id: "t_sized_delete", stage: 11, status: "supported", title: "T91: Which delete function is called, and main without return",
        code: c`#include <cstdio>
#include <cstdlib>
#include <new>
void *operator new(std::size_t n) { std::printf("new %d ", (int)n); return std::malloc(n); }
void operator delete(void *p) noexcept { std::printf("plain "); std::free(p); }
void operator delete(void *p, std::size_t n) noexcept { std::printf("sized %d ", (int)n); std::free(p); }
void operator delete[](void *p) noexcept { std::printf("plain[] "); std::free(p); }
void operator delete[](void *p, std::size_t n) noexcept { std::printf("sized[] %d ", (int)n); std::free(p); }
struct D { int a; ~D() {} };
struct V { virtual ~V() {} };
static void *volatile sink;
template <typename T> static T *keep(T *p) { sink = p; return static_cast<T *>(sink); }
int main() {
    delete keep(new int); std::puts("");
    delete[] keep(new int[3]); std::puts("");
    delete[] keep(new D[3]); std::puts("");
    delete keep(new V); std::puts("");
    delete keep(new D); std::puts("");
}
`,
    }),
    tut({
        id: "t_conversions_by_name", stage: 11, status: "supported", title: "T92: Conversion functions by name and same-named types in two namespaces",
        code: c`#include <cstdio>
#include <cstdlib>
#include <new>
#define SHOW2(x) #x
#define SHOW(x) SHOW2(x)
struct Temp { double d; operator double() const { return d; } operator int() const { return 100; } explicit operator bool() const { return d > 0; } };
struct Warm : Temp { virtual ~Warm() {} int k = 1; };
template <typename T> struct Heap {
    static int used;
    T t;
    static void *operator new(std::size_t n) { used += (int)n; return std::malloc(n); }
    static void operator delete(void *p, std::size_t n) { used -= (int)n; std::free(p); }
};
template <typename T> int Heap<T>::used = 0;
namespace a { struct S { int v; }; enum E { X = 1 }; enum class C { X = 2 }; }
namespace b { struct S { int v; }; enum E { X = 3 }; enum class C { X = 4 }; }
static int f(a::S s) { return s.v; }
static int f(b::S s) { return s.v * 10; }
static int f(a::E e) { return e; }
static int f(b::E e) { return e * 10; }
static int f(a::C e) { return (int)e * 100; }
static int f(b::C e) { return (int)e * 1000; }
template <typename T> int id() { static int n = 0; return ++n; }
template <typename... A, typename B> int count(B) { return (int)sizeof...(A); }
int main() {
    Temp t{ 2.5 };
    std::printf("%d %.1f %d\n", t.operator int(), t.operator double(), (int)t.operator bool());
    Warm w; w.d = 7.5; double wd = w; int wi = w; std::printf("%.1f %d %d %d\n", wd, wi, w.operator int(), w ? 1 : 0);
    void *p = Heap<int>::operator new(12); std::printf("%d ", Heap<int>::used);
    Heap<int>::operator delete(p, 12); std::printf("%d ", Heap<int>::used);
    Heap<double> *h = new Heap<double>{ 1.5 }; std::printf("%d %.1f ", Heap<double>::used, h->t);
    delete h; std::printf("%d\n", Heap<double>::used);
    std::printf("%d %d %d %d %d %d\n", f(a::S{ 1 }), f(b::S{ 2 }), f(a::X), f(b::X), f(a::C::X), f(b::C::X));
    id<a::S>(); id<a::S>();
    std::printf("%d %d %d\n", id<a::S>(), id<b::S>(), count<int, char>(1));
    std::printf("%s %d\n", SHOW(__STDCPP_DEFAULT_NEW_ALIGNMENT__), (int)alignof(std::max_align_t));
}
`,
    }),
    tut({
        id: "t_alignas_alignof", stage: 11, status: "supported", title: "T93: alignas on classes, templates and variables, and alignof",
        code: c`#include <cstdint>
#include <cstdio>
struct alignas(32) A { char c; };
struct [[nodiscard]] alignas(8) alignas(16) B { int i; };
struct Holder { char c; A a; };
template <typename T> struct alignas(sizeof(T) * 4) Pad { T t; };
template <> struct alignas(64) Pad<char> { char t; int u; };
template <typename T, int N> struct alignas(N) Fixed { T t; };
union alignas(16) U { int i; char c; };
struct Derived : A { int more; };
struct alignas(8) Fwd;
struct alignas(8) Fwd { char c; };
struct S { alignas(32) static int stat; alignas(8) char member; char next; };
alignas(32) int S::stat = 5;
alignas(64) char global[3];
alignas(double) char dbl;
template <typename T> alignas(32) T var = T(4);
struct alignas(16) Final final { int i; };
static int off(const volatile void *p, int n) { return (int)((std::uintptr_t)p % (unsigned)n); }
int main() {
    alignas(16) char local[5];
    alignas(8) static char st;
    A arr[3];
    std::printf("%d %d %d %d %d %d\n", (int)sizeof(A), (int)alignof(A), (int)sizeof(B), (int)alignof(B), (int)sizeof(Holder), (int)alignof(Holder));
    std::printf("%d %d %d %d %d %d\n", (int)sizeof(Pad<int>), (int)alignof(Pad<short>), (int)sizeof(Pad<char>), (int)alignof(Pad<char>), (int)sizeof(Fixed<char, 16>), (int)alignof(Fixed<int, 8>));
    std::printf("%d %d %d %d %d %d\n", (int)sizeof(U), (int)alignof(U), (int)sizeof(Derived), (int)alignof(Derived), (int)sizeof(Fwd), (int)sizeof(Final));
    std::printf("%d %d %d %d\n", (int)sizeof(S), off(&S::stat, 32), S::stat, (int)((char *)&arr[2] - (char *)&arr[0]));
    std::printf("%d %d %d %d %d %d\n", off(global, 64), off(&dbl, 8), off(&var<char>, 32), var<char>, off(local, 16), off(&st, 8));
    return 0;
}
`,
    }),
    tut({
        id: "t_defined_outside", stage: 11, status: "supported", title: "T94: Members of classes, nested classes and namespaces defined outside them",
        code: c`#include <cstdio>
struct Outer {
    struct Inner { int v; Inner(int x); int *ptr(); static int made; int twice() const; ~Inner(); operator int() const; };
    enum Kind { A, B };
    using Num = int;
    static const int size = 3;
    int data[size] = { 1, 2, 3 };
    int *at(int i);
    const int &ref(int i) const;
    Kind kind(Kind k, int n = size);
    Inner make(Num n);
    void *operator new[](decltype(sizeof(0)) n);
    int (*pick())(int);
    static int *shared;
    static int table[size];
    static Num counter;
    auto trailing(Kind k) -> Kind;
};
int *Outer::at(int i) { return &data[i]; }
const int &Outer::ref(int i) const { return data[i]; }
Outer::Kind Outer::kind(Kind k, int n) { return n == size ? k : A; }
Outer::Inner Outer::make(Num n) { return Inner(n); }
void *Outer::operator new[](decltype(sizeof(0)) n) { static char buf[256]; std::printf("[%d]", (int)n); return buf; }
static int neg(int x) { return -x; }
int (*Outer::pick())(int) { return neg; }
auto Outer::trailing(Kind k) -> Kind { return k == A ? B : A; }
int *Outer::shared = nullptr;
int Outer::table[size] = { 4, 5, 6 };
Outer::Num Outer::counter = size;
int Outer::Inner::made = 10;
Outer::Inner::Inner(int x) : v(x) { ++made; }
Outer::Inner::~Inner() { --made; }
int *Outer::Inner::ptr() { return &v; }
int Outer::Inner::twice() const { return v * 2; }
Outer::Inner::operator int() const { return v + 100; }
namespace ns {
struct S { int v; S *next(); static S *head; S &add(const S &o); };
int free_fn(int x);
int *free_ptr();
extern int var;
extern S *list;
}
ns::S *ns::S::head = nullptr;
ns::S *ns::S::next() { return this + 1; }
ns::S &ns::S::add(const S &o) { v += o.v; return *this; }
int ns::free_fn(int x) { return x + var; }
int *ns::free_ptr() { return &var; }
int ns::var = 7;
ns::S *ns::list = nullptr;
template <typename T> struct Box {
    T v;
    struct Item { T t; Item *self(); };
    T *get();
    const T &cref() const;
    Item item(T t);
    static T *last;
};
template <typename T> T *Box<T>::get() { last = &v; return last; }
template <typename T> const T &Box<T>::cref() const { return v; }
template <typename T> typename Box<T>::Item Box<T>::item(T t) { return Item{ t }; }
template <typename T> typename Box<T>::Item *Box<T>::Item::self() { return this; }
template <typename T> T *Box<T>::last = nullptr;
int main() {
    Outer o;
    *o.at(1) = 20;
    std::printf("%d %d %d ", o.data[1], o.ref(2), o.kind(Outer::B));
    {
        Outer::Inner in = o.make(5);
        std::printf("%d %d %d %d %d\n", in.v, *in.ptr(), in.twice(), (int)in, Outer::Inner::made);
    }
    std::printf("%d %d %d %d %d ", Outer::Inner::made, o.pick()(4), Outer::shared == nullptr, Outer::table[2], Outer::counter);
    std::printf("%d\n", o.trailing(Outer::A));
    Outer *os = new Outer[2]; std::printf("%d\n", os[1].data[2]);
    ns::S s[2] = { { 1 }, { 2 } };
    std::printf("%d %d %d %d %d\n", s[0].next()->v, s[0].add(s[1]).v, ns::free_fn(1), *ns::free_ptr(), ns::list == ns::S::head);
    Box<int> b{ 3 }; *b.get() = 9;
    std::printf("%d %d %d %d\n", b.cref(), *Box<int>::last, b.item(4).t, b.item(6).self()->t);
    return 0;
}
`,
    }),
    tut({
        id: "t_template_members_outside", stage: 11, status: "supported", title: "T95: Members of class templates defined outside them",
        code: c`#include <cstdio>
#include <cstddef>
template <typename T, int N> class Ring {
public:
    using value_type = T;
    struct Slot { T t; Slot(); explicit Slot(T v); ~Slot(); T &get(); operator T() const; static int live; };
    Ring();
    Ring(const Ring &o);
    ~Ring();
    Ring &operator=(const Ring &o);
    T &operator[](std::size_t i);
    const T &operator[](std::size_t i) const;
    explicit operator bool() const;
    value_type *begin();
    value_type *end();
    void push(value_type v);
    Slot slot(value_type v) const;
    int (*size_fn() const noexcept)(const Ring &);
    static int size_of(const Ring &r);
    static T zero;
    static int counts[N];
private:
    T data[N];
    int used;
};
template <typename T, int N> Ring<T, N>::Slot::Slot() : t() { ++live; }
template <typename T, int N> Ring<T, N>::Slot::Slot(T v) : t(v) { ++live; }
template <typename T, int N> Ring<T, N>::Slot::~Slot() { --live; }
template <typename T, int N> T &Ring<T, N>::Slot::get() { return t; }
template <typename T, int N> Ring<T, N>::Slot::operator T() const { return t; }
template <typename T, int N> int Ring<T, N>::Slot::live = 0;
template <typename T, int N> Ring<T, N>::Ring() : data{}, used(0) {}
template <typename T, int N> Ring<T, N>::Ring(const Ring &o) : used(o.used) {
    for (int i = 0; i < N; ++i) data[i] = o.data[i];
}
template <typename T, int N> Ring<T, N>::~Ring() { std::printf("~Ring %d\n", used); }
template <typename T, int N> Ring<T, N> &Ring<T, N>::operator=(const Ring &o) {
    for (int i = 0; i < N; ++i) data[i] = o.data[i];
    used = o.used;
    return *this;
}
template <typename T, int N> T &Ring<T, N>::operator[](std::size_t i) { return data[i % N]; }
template <typename T, int N> const T &Ring<T, N>::operator[](std::size_t i) const { return data[i % N]; }
template <typename T, int N> Ring<T, N>::operator bool() const { return used > 0; }
template <typename T, int N> typename Ring<T, N>::value_type *Ring<T, N>::begin() { return data; }
template <typename T, int N> auto Ring<T, N>::end() -> value_type * { return data + (used < N ? used : N); }
template <typename T, int N> void Ring<T, N>::push(value_type v) { data[used++ % N] = v; ++counts[0]; }
template <typename T, int N> typename Ring<T, N>::Slot Ring<T, N>::slot(value_type v) const { return Slot(v); }
template <typename T, int N> int (*Ring<T, N>::size_fn() const noexcept)(const Ring &) { return &Ring::size_of; }
template <typename T, int N> int Ring<T, N>::size_of(const Ring &r) { return r.used; }
template <typename T, int N> T Ring<T, N>::zero = T();
template <typename T, int N> int Ring<T, N>::counts[N] = { 100 };

class Defaulted {
public:
    Defaulted();
    Defaulted(const Defaulted &);
    Defaulted &operator=(const Defaulted &);
    ~Defaulted();
    int a = 4;
    Ring<int, 2> r;
};
Defaulted::Defaulted() = default;
Defaulted::Defaulted(const Defaulted &) = default;
Defaulted &Defaulted::operator=(const Defaulted &) = default;
Defaulted::~Defaulted() = default;

class Calc {
    int base;
public:
    constexpr explicit Calc(int b);
    int add(int a, int b) const noexcept;
    int add(int a) const noexcept;
    double add(double a) const;
    auto twice() const;
    static int count;
    Calc &operator+=(const Calc &);
    Calc operator+(const Calc &) const;
    bool operator()(int) const;
    friend Calc operator-(const Calc &, const Calc &);
    int value() const { return base; }
};
constexpr Calc::Calc(int b) : base(b) {}
inline int Calc::add(int a, int b) const noexcept { return base + a + b; }
int Calc::add(int a) const noexcept { return base + a; }
double Calc::add(double a) const { return base + a; }
auto Calc::twice() const { return base * 2L; }
int Calc::count(3);
Calc &Calc::operator+=(const Calc &o) { base += o.base; return *this; }
Calc Calc::operator+(const Calc &o) const { Calc c(*this); c += o; return c; }
bool Calc::operator()(int n) const { return n == base; }
Calc operator-(const Calc &a, const Calc &b) { return Calc(a.base - b.base); }

int main() {
    using R = Ring<int, 3>;
    {
        R r;
        std::printf("%d ", (bool)r);
        r.push(1); r.push(2);
        R s(r);
        s[0] = 7;
        const R &c = s;
        std::printf("%d %d %d %d\n", (bool)r, r[0], c[0], c[4]);
        r = s;
        int sum = 0;
        for (int x : r) sum += x;
        std::printf("%d %d %d %d\n", sum, r.size_fn()(r), R::zero, R::counts[0]);
        {
            R::Slot k = r.slot(5);
            k.get() += 1;
            std::printf("%d %d\n", (int)k, R::Slot::live);
        }
        std::printf("%d\n", R::Slot::live);
    }
    {
        Defaulted d;
        d.a = 9;
        d.r.push(8);
        Defaulted e(d), f;
        f = e;
        std::printf("%d %d %d\n", e.a, f.a, f.r[0]);
    }
    Calc c(10);
    std::printf("%d %d %.1f %ld %d ", c.add(1, 2), c.add(1), c.add(0.5), c.twice(), Calc::count);
    c += Calc(5);
    std::printf("%d %d %d\n", (c + c).value(), c(15), (c - Calc(1)).value());
    return 0;
}
`,
    }),
    tut({
        id: "t_pimpl_member_templates", stage: 11, status: "supported", title: "T96: A hidden implementation class and member templates defined outside",
        code: c`#include <cstdio>
class Widget {
public:
    explicit Widget(int n);
    ~Widget();
    int total() const;
    template <typename U> U scaled(U by, int extra = 1) const;
    template <typename U> U scaled(U *by) const;
    template <typename U> static const U &pick(const U &a, const U &b);
private:
    struct Impl;
    class Helper;
    Impl *impl;
};
struct Widget::Impl {
    int n;
    int doubled() const;
};
class Widget::Helper {
public:
    static int half(const Impl &i) { return i.n / 2; }
};
int Widget::Impl::doubled() const { return n * 2; }
Widget::Widget(int n) : impl(new Impl{ n }) {}
Widget::~Widget() { std::printf("gone %d\n", impl->n); delete impl; }
int Widget::total() const { return impl->doubled() + Helper::half(*impl); }
template <typename V> V Widget::scaled(V by, int extra) const { return by * impl->n + extra; }
template <typename U> U Widget::scaled(U *by) const { return *by + impl->n; }
template <typename U> const U &Widget::pick(const U &a, const U &b) { return a < b ? b : a; }

template <typename T> struct Holder {
    T v;
    template <typename U> Holder(U a, int b);
    template <typename U> U as() const;
    template <typename U> Holder<U> map(U (*f)(T)) const;
    struct Node;
    Node *make();
};
template <typename T> struct Holder<T>::Node { T t; int depth; };
template <typename T> template <typename U> Holder<T>::Holder(U a, int b) : v(static_cast<T>(a + b)) {}
template <typename T> template <typename U> U Holder<T>::as() const { return static_cast<U>(v); }
template <typename T> template <typename U> Holder<U> Holder<T>::map(U (*f)(T)) const { return Holder<U>(f(v), 0); }
template <typename T> typename Holder<T>::Node *Holder<T>::make() { return new Node{ v, 2 }; }
template <> template <> int Holder<char>::as<int>() const { return -v; }

namespace geo {
namespace detail { extern const int scale; int helper(int x); struct Tag; }
template <typename T> T area(T w, T h);
template <typename T> struct Rect { T w, h; T area() const; };
struct Point { int x, y; };
Point operator+(const Point &a, const Point &b);
int twice(int x, int by = 2);
enum class Color { Red, Green };
Color next(Color c);
}
struct geo::detail::Tag { int id; };
const int geo::detail::scale = 10;
int geo::detail::helper(int x) { return x * scale; }
template <typename T> T geo::area(T w, T h) { return w * h * detail::scale; }
template <typename T> T geo::Rect<T>::area() const { return geo::area(w, h); }
geo::Point geo::operator+(const Point &a, const Point &b) { return Point{ a.x + b.x, a.y + b.y }; }
int geo::twice(int x, int by) { return x * by; }
geo::Color geo::next(Color c) { return c == Color::Red ? Color::Green : Color::Red; }

static double third(int x) { return x / 4.0; }
int main() {
    {
        Widget w(10);
        int four = 4;
        std::printf("%d %.1f %d %d %d\n", w.total(), w.scaled(1.5), w.scaled(2, 5), w.scaled(&four), Widget::pick(3, 8));
    }
    Holder<int> h(2.5, 4);
    Holder<char> c('a', 1);
    std::printf("%d %.1f %d %.2f %d\n", h.v, h.as<double>(), c.as<int>(), h.map(third).v, c.as<char>());
    auto *n = h.make();
    std::printf("%d %d\n", n->t, n->depth);
    delete n;
    geo::Rect<int> r{ 2, 3 };
    geo::Point q = geo::Point{ 1, 2 } + geo::Point{ 3, 4 };
    geo::detail::Tag tag{ 6 };
    std::printf("%d %d %d %d %d %d %d %d\n", r.area(), geo::area(2, 2), geo::detail::helper(3), q.x, q.y,
                geo::twice(4), tag.id, geo::next(geo::Color::Red) == geo::Color::Green);
    return 0;
}
`,
    }),
    tut({
        id: "t_names_through_class", stage: 11, status: "supported", title: "T97: Overloads, templates and enumerators named through their class",
        code: c`#include <cstdio>

struct In {
    template <typename U> int one(U, int = 1) const { return 1; }
    template <typename U> int one(U *) const { return 2; }
    template <typename U> int two(U) const { return 1; }
    template <typename U> int two(U *) const { return 2; }
};
struct Out {
    template <typename U> int one(U, int = 1) const;
    template <typename U> int one(U *) const;
    template <typename U> int two(U) const;
    template <typename U> int two(U *) const;
};
template <typename V> int Out::one(V, int) const { return 1; }
template <typename U> int Out::one(U *) const { return 2; }
template <typename V> int Out::two(V) const { return 1; }
template <typename U> int Out::two(U *) const { return 2; }

template <typename U> int free_one(U, int = 1) { return 1; }
template <typename U> int free_one(U *) { return 2; }

struct Outer {
    struct Slot { int value; Slot *next; };
    enum Kind { A, B };
    enum class Mode { Off, On };
    int value = 9;
    static int over(int) { return 1; }
    static int over(double) { return 2; }
    template <typename T> static T twice(T v) { return v + v; }
};
template <typename T> struct Gen {
    static int over(int) { return 3; }
    static int over(double) { return 4; }
};

int main() {
    int n = 0;
    In in;
    Out out;
    std::printf("%d %d %d %d\n", in.one(&n), in.two(&n), out.one(&n), out.two(&n));
    std::printf("%d %d\n", free_one(&n), free_one(n));
    Outer o;
    std::printf("%d %d %d\n", o.value, Outer::over(1), Outer::over(1.5));
    std::printf("%d %d %d\n", Outer::twice(4), Outer::twice<int>(5), (int)Outer::twice(1.5));
    std::printf("%d %d\n", Gen<int>::over(1), Gen<int>::over(1.5));
    std::printf("%d %d\n", (int)Outer::Mode::On, (int)Outer::B);
    return 0;
}
`,
    }),
    tut({
        id: "t_pair_in_depth", stage: 11, status: "supported", title: "T98: std::pair in depth",
        code: c`#include <cstdio>
#include <functional>
#include <type_traits>
#include <utility>
struct Loud {
    int v;
    Loud(int n = 0) : v(n) { std::printf("make%d ", v); }
    Loud(const Loud &o) : v(o.v) { std::printf("copy%d ", v); }
    Loud(Loud &&o) : v(o.v) { o.v = -1; std::printf("move%d ", v); }
    Loud &operator=(const Loud &o) { v = o.v; std::printf("copy=%d ", v); return *this; }
    Loud &operator=(Loud &&o) { v = o.v; o.v = -1; std::printf("move=%d ", v); return *this; }
    ~Loud() { std::printf("~%d ", v); }
};
struct MoveOnly {
    int v;
    explicit MoveOnly(int n) : v(n) {}
    MoveOnly(MoveOnly &&o) : v(o.v) { o.v = 0; }
    MoveOnly &operator=(MoveOnly &&o) { v = o.v; o.v = 0; return *this; }
};
struct Meters { double d; explicit Meters(double x) : d(x) {} };
struct Base { int b = 1; };
struct Derived : Base { int c = 2; };
static std::pair<int, const char *> named(int i) {
    if (i == 0) return { 0, "zero" };
    if (i == 1) return std::make_pair(1, "one");
    return std::pair<int, const char *>(i, "many");
}
static int total(const std::pair<int, int> &p) { return p.first + p.second; }
int main() {
    {
        std::pair<Loud, Loud> a(1, 2);
        std::printf("| ");
        std::pair<Loud, Loud> b = a;
        std::printf("| ");
        std::pair<Loud, Loud> d = std::move(a);
        std::printf("| ");
        b = d;
        std::printf("| ");
        b = std::move(d);
        std::printf("| ");
        Loud x(7);
        auto e = std::make_pair(x, Loud(8));
        std::printf("| %d %d %d\n", e.first.v, e.second.v, a.first.v);
    }
    std::printf("\n");
    std::pair<int, MoveOnly> m(3, MoveOnly(4));
    std::pair<int, MoveOnly> n = std::move(m);
    std::printf("%d %d %d\n", n.first, n.second.v, m.second.v);
    m = std::move(n);
    std::pair<int, MoveOnly> k(5, 6);
    k.swap(m);
    std::printf("%d %d %d %d\n", m.first, m.second.v, k.first, k.second.v);
    std::pair<int, int> z;
    std::pair<short, float> s(short(1), 2.5f);
    std::pair<int, double> w = s;
    w = std::pair<short, float>(short(9), 0.5f);
    std::pair<Base, long> up = std::pair<Derived, int>();
    std::printf("%d %d %d %.2f %d %ld\n", z.first, z.second, w.first, w.second, up.first.b, up.second);
    std::pair<Meters, int> dist(2.5, 1);
    std::printf("%.1f %d %s %s %s\n", dist.first.d, total({ 4, 5 }), named(0).second, named(1).second, named(5).second);
    int i = 1, j = 2;
    std::pair<int &, int> r(i, j);
    r.first = 10;
    r = std::make_pair(20, 30);
    std::pair<int &, int &> both(i, j);
    both = std::make_pair(j, i);
    std::printf("%d %d %d\n", i, j, r.second);
    auto wrapped = std::make_pair(std::ref(i), std::cref(j));
    wrapped.first = 77;
    std::printf("%d %d %d\n", i, std::is_same_v<decltype(wrapped), std::pair<int &, const int &>>, std::is_same_v<decltype(std::make_pair("ab", 1)), std::pair<const char *, int>>);
    using P = std::pair<int, char>;
    P p1(1, 'b'), p2(1, 'c'), p3(2, 'a');
    std::printf("%d %d %d %d %d %d %d\n", p1 < p2, p2 < p3, p3 < p1, p1 <= p1, p3 > p2, p1 >= p2, p1 != p2);
    std::swap(p1, p3);
    std::printf("%d%c %d%c\n", p1.first, p1.second, p3.first, p3.second);
    std::get<0>(p1) = 40;
    std::get<char>(p1) = 'z';
    const P cp = p1;
    std::printf("%d %c %d %c %d\n", std::get<0>(cp), std::get<1>(cp), std::get<int>(cp), std::get<char>(std::move(p1)), (int)std::tuple_size<P>::value);
    std::pair ded(1, 2.5);
    std::pair text("hi", 'c');
    std::printf("%d %d %d %d\n", std::is_same_v<decltype(ded), std::pair<int, double>>, std::is_same_v<decltype(text), std::pair<const char *, char>>,
        std::is_same_v<std::tuple_element_t<1, const P>, const char>, std::is_same_v<std::tuple_element<0, P>::type, int>);
    auto &[f, g] = p3;
    f += 5;
    g = 'q';
    std::printf("%d %c\n", p3.first, p3.second);
    static_assert(std::pair<int, int>(1, 2).second == 2);
    static_assert(std::pair<int, int>(1, 2) < std::make_pair(1, 3));
    static_assert(std::get<1>(std::pair<int, long>(1, 9)) == 9);
    return 0;
}
`,
    }),
    tut({
        id: "t_type_traits_builtin", stage: 11, status: "supported", title: "T99: Type traits for classes, constructors and assignments",
        code: c`#include <cstdio>
#include <type_traits>
#include <utility>
struct Plain { int a; };
struct NoDefault { NoDefault(int) {} };
struct Explicit { explicit Explicit(int) {} };
struct FromInt { FromInt(int) {} };
struct NoCopy { NoCopy() {} NoCopy(const NoCopy &) = delete; NoCopy &operator=(const NoCopy &) = delete; };
struct MoveOnly { MoveOnly() {} MoveOnly(MoveOnly &&) {} MoveOnly &operator=(MoveOnly &&) { return *this; } };
struct ConstMember { const int c = 1; };
struct Two { Two(int, const char *) {} };
class Hidden { Hidden(int) {} ~Hidden() {} friend void make_hidden(); public: Hidden() {} };
struct NoDtor { ~NoDtor() = delete; };
struct Shape { virtual int area() = 0; };
struct AssignInt { AssignInt &operator=(int) { return *this; } };
struct RefAssign { RefAssign &operator=(const RefAssign &) & { return *this; } };
struct Conv { operator int() const { return 1; } explicit operator bool() const { return true; } };
struct Base {};
struct Derived : Base {};
enum Color { RED };
enum class Mode { ON };
#define C(...) std::printf("%d", std::is_constructible<__VA_ARGS__>::value)
#define A(...) std::printf("%d", std::is_assignable<__VA_ARGS__>::value)
#define V(...) std::printf("%d", std::is_convertible<__VA_ARGS__>::value)
#define END std::printf("\n")
template <typename T> static void basics() {
    std::printf("%d%d%d%d%d%d%d ", std::is_default_constructible_v<T>, std::is_copy_constructible_v<T>, std::is_move_constructible_v<T>,
        std::is_copy_assignable_v<T>, std::is_move_assignable_v<T>, std::is_destructible_v<T>, std::is_swappable_v<T>);
}
int main() {
    basics<int>(); basics<const int>(); basics<int &>(); basics<const int &>(); basics<int &&>(); basics<int *>(); basics<int[3]>(); basics<void>(); basics<int()>(); END;
    basics<Plain>(); basics<NoDefault>(); basics<Explicit>(); basics<NoCopy>(); basics<MoveOnly>(); basics<ConstMember>(); basics<Hidden>(); basics<NoDtor>(); basics<Shape>(); END;
    basics<RefAssign>(); basics<Color>(); basics<Mode>(); basics<std::nullptr_t>(); basics<Plain[2]>(); basics<const Plain>(); basics<NoCopy[2]>(); END;
    basics<std::pair<int, int>>(); basics<std::pair<int, NoCopy>>(); basics<std::pair<MoveOnly, int>>(); basics<std::pair<NoDefault, int>>(); basics<std::pair<int &, int>>(); basics<std::pair<const int, int>>(); END;
    C(int, double); C(int, int *); C(int *, int); C(int *, std::nullptr_t); C(void *, int *); C(int *, void *); C(int &, int); C(int &, int &); C(const int &, int); C(int &&, int); C(int &&, int &); C(int &, long &); C(const int &, long); END;
    C(Two, int, const char *); C(Two, int); C(Two); C(Explicit, int); C(FromInt, char); C(Hidden, int); C(Hidden); C(NoDtor); C(Shape); C(void); C(Base, Derived); C(Derived, Base); C(Base &, Derived &); C(Derived &, Base &); C(int, Conv); C(bool, Conv); C(double, Conv); C(char *, Conv); END;
    C(Mode, int); C(int, Mode); C(int, Color); C(Color, int); C(int[2]); C(int (&)[2], int (&)[2]); C(void (*)(), void()); C(void()); END;
    A(int, int); A(int &, int); A(int &, double); A(const int &, int); A(int &, int *); A(AssignInt, int); A(AssignInt &, int); A(AssignInt &, const char *); A(RefAssign, RefAssign); A(RefAssign &, RefAssign); A(Plain, Plain); A(NoCopy &, NoCopy &); A(void, int); A(Base &, Derived); A(int *&, std::nullptr_t); A(Mode &, int); END;
    V(int, double); V(int, Explicit); V(int, FromInt); V(Conv, int); V(Conv, bool); V(Derived *, Base *); V(Base *, Derived *); V(void, void); V(int, void); V(int[3], int *); V(int, int[3]); V(int, int &); V(int &, int &); V(NoCopy, NoCopy); V(MoveOnly, MoveOnly); V(MoveOnly &, MoveOnly); V(Color, int); V(Mode, int); V(Hidden, int); END;
    V(std::pair<int, int>, std::pair<long, double>); V(std::pair<int, int>, std::pair<Explicit, int>); C(std::pair<Explicit, int>, std::pair<int, int>); C(std::pair<int, int>, int, NoCopy); C(std::pair<NoDefault, int>, int, int); C(std::pair<int, MoveOnly>, int, MoveOnly &); C(std::pair<int, MoveOnly>, int, MoveOnly); END;
    std::printf("%d%d%d\n", std::is_swappable_with_v<int &, int &>, std::is_swappable_with_v<int &, long &>, std::is_swappable_v<std::pair<int, NoCopy>>);
    return 0;
}
`,
    }),
    tut({
        id: "t_utility_sequences_new", stage: 11, status: "supported", title: "T100: Integer sequences, swap, initializer_list and placement new",
        code: c`#include <cstdio>
#include <initializer_list>
#include <new>
#include <type_traits>
#include <utility>
namespace shop {
struct Item { int id; Item(int n) : id(n) {} Item(Item &&o) : id(o.id) { std::printf("m "); } Item &operator=(Item &&o) { id = o.id; std::printf("a "); return *this; } };
struct Box { int id; };
static void swap(Box &a, Box &b) { int t = a.id; a.id = b.id; b.id = t; std::printf("own swap "); }
}
struct Ver { int n; };
static bool operator==(const Ver &a, const Ver &b) { return a.n == b.n; }
static bool operator<(const Ver &a, const Ver &b) { return a.n < b.n; }
struct Text { const char *which(int) const { return "const"; } const char *which(int) { return "plain"; } };
template <typename T, T... I> static void show(std::integer_sequence<T, I...> s) {
    std::printf("%d:", (int)s.size());
    ((std::printf(" %d", (int)I)), ...);
    std::printf("\n");
}
static int area(int w, int h) { return w * h; }
template <typename F, typename T, std::size_t... I> static int call(F f, const T (&v)[sizeof...(I)], std::index_sequence<I...>) { return f(v[I]...); }
template <typename... A> static int count_of(std::index_sequence_for<A...>) { return (int)sizeof...(A); }
template <typename T> static const char *kind(T &) { return "lvalue"; }
template <typename T> static const char *kind(const T &) { return "const"; }
template <typename T> static const char *kind(T &&) { return "rvalue"; }
template <typename T> static const char *pass(T &&t) { return kind(std::forward<T>(t)); }
struct Bag {
    int n = 0, sum = 0;
    Bag(std::initializer_list<int> v) : n((int)v.size()) { for (int x : v) sum += x; }
    Bag(std::in_place_t, int a) : n(-1), sum(a) {}
};
static int longest(std::initializer_list<std::pair<const char *, int>> v) {
    int best = 0;
    for (const auto &[name, len] : v) if (len > best) best = len;
    return best;
}
int main() {
    shop::Item a(1), b(2);
    std::swap(a, b);
    std::printf("%d %d\n", a.id, b.id);
    shop::Item xs[2] = { 5, 6 }, ys[2] = { 7, 8 };
    std::swap(xs, ys);
    std::printf("%d %d %d %d\n", xs[0].id, xs[1].id, ys[0].id, ys[1].id);
    shop::Box p{ 1 }, q{ 2 };
    using std::swap;
    swap(p, q);
    std::pair<shop::Box, int> pa(p, 1), pb(q, 2);
    swap(pa, pb);
    shop::Box grid[2][2] = { { { 1 }, { 2 } }, { { 3 }, { 4 } } };
    swap(grid[0], grid[1]);
    std::printf("%d %d %d %d\n", p.id, pa.first.id, pa.second, grid[0][1].id);
    int *ip = new int(4);
    int *old = std::exchange(ip, nullptr);
    std::printf("%d %d ", *old, ip == nullptr);
    delete old;
    shop::Item e(9);
    shop::Item was = std::exchange(e, shop::Item(10));
    std::printf("%d %d\n", was.id, e.id);
    show(std::make_index_sequence<0>());
    show(std::make_index_sequence<1>());
    show(std::make_integer_sequence<int, 9>());
    show(std::integer_sequence<char, 3, 1, 4>());
    int dims[2] = { 6, 7 };
    std::printf("%d %d %d\n", call(area, dims, std::make_index_sequence<2>()), count_of<int, char, long>({}), (int)std::make_index_sequence<300>::size());
    Text t;
    std::printf("%s %s\n", t.which(0), std::as_const(t).which(0));
    const int c = 1;
    int v = 2;
    std::printf("%s %s %s %s\n", pass(v), pass(c), pass(3), pass(std::move(v)));
    std::printf("%d %d\n", std::is_same_v<decltype(std::move(c)), const int &&>, std::is_same_v<decltype(std::forward<int &>(v)), int &>);
    {
        using namespace std::rel_ops;
        Ver x{ 1 }, y{ 2 };
        std::printf("%d %d %d %d\n", x != y, x > y, x <= y, x >= y);
    }
    Bag bag = { 1, 2, 3 }, none({}), one(std::in_place, 5);
    std::initializer_list<int> list = { 4, 5, 6 }, empty;
    std::printf("%d %d %d %d %d\n", bag.n, bag.sum, none.n, one.n, one.sum);
    std::printf("%d %d %d %d\n", (int)list.size(), *(list.begin() + 1), (int)(std::end(list) - std::begin(list)), (int)empty.size());
    std::printf("%d\n", longest({ { "ab", 2 }, { "abcd", 4 }, { "a", 1 } }));
    alignas(shop::Item) unsigned char raw[sizeof(shop::Item)];
    shop::Item *made = new (raw) shop::Item(12);
    std::printf("%d %d\n", made->id, std::launder(reinterpret_cast<shop::Item *>(raw))->id);
    static_assert(std::is_same_v<std::in_place_type_t<int>, std::decay_t<decltype(std::in_place_type<int>)>>);
    static_assert(std::is_same_v<std::in_place_index_t<2>, std::decay_t<decltype(std::in_place_index<2>)>>);
    static_assert(!std::is_convertible_v<int, std::align_val_t>);
    return 0;
}
`,
    }),
    tut({
        id: "t_constant_evaluation", stage: 11, status: "supported", title: "T101: Constant evaluation with objects, arrays, pointers and references",
        code: c`#include <cstdio>
#include <utility>
struct P { int x; int y; constexpr P(int a, int b) : x(a), y(b) {} constexpr int sum() const { return x + y; } };
struct Rect { P a; P b; constexpr int area() const { return (b.x - a.x) * (b.y - a.y); } };
struct Bits { unsigned a : 3; int b : 5; };
template <typename T, int N> struct Arr {
    T v[N];
    constexpr T &operator[](int i) { return v[i]; }
    constexpr const T &operator[](int i) const { return v[i]; }
    constexpr const T *begin() const { return v; }
    constexpr const T *end() const { return v + N; }
};
constexpr Arr<int, 8> primes() {
    Arr<int, 8> r{};
    int n = 0;
    for (int c = 2; n < 8; ++c) {
        bool prime = true;
        for (int d = 2; d * d <= c; ++d) if (c % d == 0) { prime = false; break; }
        if (prime) r[n++] = c;
    }
    return r;
}
constexpr int len(const char *s) { const char *e = s; while (*e) ++e; return (int)(e - s); }
constexpr void bump(int &x) { x += 5; }
constexpr int bumped(int v) { bump(v); bump(v); return v; }
constexpr int day(int d) {
    switch (d) {
    case 0: return 10;
    case 1:
    case 2: d += 5; break;
    default: d = -1;
    }
    return d;
}
constexpr double half(double x) { return x / 2; }
constexpr unsigned hash(const char *s) { unsigned h = 2166136261u; for (; *s; ++s) h = (h ^ (unsigned char)*s) * 16777619u; return h; }
constexpr auto table = primes();
constexpr Rect box{ { 1, 2 }, { 5, 8 } };
constexpr Rect both[2] = { { { 0, 0 }, { 2, 2 } }, { { 0, 0 }, { 3, 3 } } };
constexpr const char *name = "wasm";
constexpr int nums[] = { 3, 1, 4, 1, 5 };
constexpr const int *third = &nums[2];
constexpr Bits bits{ 5, -3 };
constexpr int total() { int s = 0; for (int x : table) s += x; return s; }
constexpr unsigned char wrap = (unsigned char)300;
template <typename T> constexpr T pi = T(3.14159);
template <typename T> T counter;
static_assert(table[7] == 19);
static_assert(total() == 77);
static_assert(box.area() == 24 && box.a.sum() == 3);
static_assert(both[1].area() == 9);
static_assert(len(name) == 4 && name[1] == 'a');
static_assert(*third == 4 && third[1] == 1 && third - nums == 2);
static_assert(bits.a == 5 && bits.b == -3);
static_assert(bumped(1) == 11);
static_assert(day(0) == 10 && day(1) == 6 && day(2) == 7 && day(9) == -1);
static_assert(half(5) == 2.5 && (int)(half(7) * 10) == 35);
static_assert(hash("hello") == 1335831723u);
static_assert(wrap == 44);
static_assert(0xffffffffu + 1u == 0u);
static_assert(-7 / 2 == -3 && -7 % 2 == -1 && (-8 >> 1) == -4);
static_assert(std::pair<int, int>(1, 2).second == 2);
static_assert(pi<int> == 3 && pi<double> > 3.1);
int main() {
    int arr[table[2]] = {};
    char buf[len("abc") + 1] = "abc";
    counter<int> = 4;
    counter<char> = 'x';
    counter<int> += 3;
    const int local = bumped(3);
    static_assert(local == 13);
    constexpr P p(3, 4);
    static_assert(p.sum() == 7);
    int sw = 6;
    switch (sw) { case day(1): std::printf("six\n"); break; case day(0): std::printf("ten\n"); }
    std::printf("%d %s %d %c %d\n", (int)(sizeof(arr) / sizeof(int)), buf, counter<int>, counter<char>, p.sum());
    for (int x : table) std::printf("%d ", x);
    std::printf("%d %s %d %u %d\n", box.area(), name, *third, hash("abc"), bits.b);
    std::printf("%.5f %d %u\n", pi<double>, both[0].area(), wrap);
    return 0;
}
`,
    }),
    tut({
        id: "t_conversions_enums_packs", stage: 11, status: "supported", title: "T102: Conversion functions, enums and packs inside packs",
        code: c`#include <cstdio>
#include <cstddef>
#include <utility>
enum Color { Red, Green };
enum Small : unsigned char { S0, S1 };
enum class Mode { Off, On };
struct Celsius { double d; operator double() const { return d; } };
struct Holder { int v; operator int &() { return v; } operator const char *() const { return "holder"; } };
struct Num { int n; operator int() const { return n; } };
static void set(int &x) { x = 99; }
static int read(const int &x) { return x; }
static long wide(long x) { return x * 2; }
struct Box {
    int a, b;
    Box(int x, int y) : a(x), b(y) {}
    Box(Box &&) = default;
    Box &operator=(Box &&) = default;
    void swap(Box &o) { using std::swap; swap(a, o.a); swap(b, o.b); }
};
static Color pick(bool g) { return g ? Green : Red; }
template <int... I> struct ints {};
template <int... I> using alias = ints<I...>;
template <int... I> static int sum(int start, alias<I...>) { return (start + ... + I); }
template <int... I> static int bounded(int (&v)[sizeof...(I)], alias<I...>) { return (v[I] + ...); }
template <typename... A> static int total(A... a) { return (0 + ... + a); }
template <typename... A> static int nested(A... a) { return total((total(a...) * a)...); }
template <typename... A> static int sized(A... a) { return total((int)(sizeof...(A) + a)...); }
template <int... I, int... J> static int joined(ints<I...>, ints<J...>) { return total((int)(sizeof...(I) * 10 + J)...); }
int main() {
    std::printf("%d %d %d %d\n", nested(1, 2, 3), sized(1, 2), joined(ints<1>(), ints<2, 3, 4>()), joined(ints<1, 2, 3>(), ints<4>()));
    Small s{ 1 };
    Mode m{ 1 };
    std::byte b{ 0x0f };
    Color c = pick(true);
    int k = Green;
    std::printf("%d %d %d %d %d\n", s, (int)m, std::to_integer<int>(b), c, k);
    Holder h{ 5 };
    set(h);
    int &r = h;
    r += 1;
    const char *t = h;
    std::printf("%d %d %s\n", h.v, read(h), t);
    Num n{ 21 };
    double d = Celsius{ 1.5 };
    std::printf("%ld %.1f %d\n", wide(n), d, n + 1);
    Box x(1, 2), y(3, 4);
    x.swap(y);
    std::printf("%d %d %d %d\n", x.a, x.b, y.a, y.b);
    int v[3] = { 10, 20, 30 };
    std::printf("%d %d\n", sum(100, ints<1, 2, 3>()), bounded(v, alias<2, 0, 1>()));
    char *text = (char *)"cast";
    void *p = text;
    bool has = p;
    std::printf("%d %s\n", has, static_cast<char *>(p));
    return 0;
}
`,
    }),
    tut({
        id: "t_generated_copies_and_const", stage: 11, status: "supported", title: "T103: Generated copies of every kind of member, and const members",
        code: c`#include <cstdio>

// What generated copy and move functions do with every kind of member.
struct Tracked {
    int id;
    Tracked(int i = 0) : id(i) {}
    Tracked(const Tracked &o) : id(o.id + 100) {}
    Tracked(Tracked &&o) : id(o.id + 1000) { o.id = -1; }
    Tracked &operator=(const Tracked &o) { id = o.id + 200; return *this; }
    Tracked &operator=(Tracked &&o) { id = o.id + 2000; o.id = -2; return *this; }
};

struct Mixed {
    Tracked t;
    int row[3];
    int grid[2][3];
    char name[8];
    union { int whole; char bytes[4]; };
    struct Point { int x, y; } pts[2];
    Tracked pair[2];
    Tracked deep[2][2];
    double d;
    unsigned lo : 3, hi : 5;
};

static void fill(Mixed &m, int base) {
    m.t.id = base;
    for (int i = 0; i < 3; ++i) m.row[i] = base + i;
    for (int i = 0; i < 6; ++i) m.grid[i / 3][i % 3] = base * 2 + i;
    for (int i = 0; i < 8; ++i) m.name[i] = "abcdefg"[i];
    m.whole = base * 7;
    m.pts[0] = { base, base + 1 };
    m.pts[1] = { base + 2, base + 3 };
    m.pair[0].id = 1;
    m.pair[1].id = 2;
    for (int i = 0; i < 4; ++i) m.deep[i / 2][i % 2].id = 3 + i;
    m.d = base + 0.5;
    m.lo = 5;
    m.hi = 21;
}

static void show(const char *what, const Mixed &m) {
    printf("%s: %d | %d %d %d | %d %d %d %d | %s | %d | %d %d %d %d | %d %d | %d %d %d %d | %.1f %u %u\n", what, m.t.id,
           m.row[0], m.row[1], m.row[2], m.grid[0][0], m.grid[0][2], m.grid[1][0], m.grid[1][2], m.name, m.whole,
           m.pts[0].x, m.pts[0].y, m.pts[1].x, m.pts[1].y, m.pair[0].id, m.pair[1].id, m.deep[0][0].id, m.deep[0][1].id,
           m.deep[1][0].id, m.deep[1][1].id, m.d, (unsigned)m.lo, (unsigned)m.hi);
}

// A constructor that takes anything must not win over the copy constructor of a const member.
struct Greedy {
    int how;
    Greedy() : how(0) {}
    Greedy(const Greedy &) : how(1) {}
    template <typename T> Greedy(T &&) : how(2) {}
    Greedy &operator=(const Greedy &) { how = 3; return *this; }
    template <typename T> Greedy &operator=(T &&) { how = 4; return *this; }
};
struct HoldsGreedy { Greedy g; Greedy arr[2]; };
struct FromGreedy : Greedy { int more = 5; };

// const reaches members, elements and pointers through the object; mutable and references stop it.
struct Counter {
    mutable int reads = 0;
    int value = 7;
    int cells[2] = { 1, 2 };
    int &link;
    int *where;
    explicit Counter(int &r) : link(r), where(&r) {}
    int get() const { ++reads; link += 1; *where += 10; return value; }
};
static const char *kind(int &) { return "int&"; }
static const char *kind(const int &) { return "const int&"; }

struct Inner { int v = 1; int &get() { return v; } const int &get() const { return v; } const char *who() { return "plain"; } const char *who() const { return "const"; } };
struct Outer {
    Inner in;
    mutable Inner cache;
    const char *a() { return in.who(); }
    const char *b() const { return in.who(); }
    const char *c() const { return cache.who(); }
};

// Members with const parts and tags with a defaulted constructor as constants.
struct Tag { explicit Tag() = default; };
constexpr Tag tag{};
struct Base { int b = 4; constexpr Base() = default; };
struct Derived : Base { int d = 5; Tag t{}; };
constexpr Derived dv{};
static_assert(dv.b + dv.d == 9);
constexpr Derived copy_of(Derived x) { x.d += 1; return x; }
static_assert(copy_of(dv).d == 6);

// Class operands of built-in operators go through their conversion functions.
struct Num { int v; operator int() const { return v; } };
struct Ptr { int *p; operator int *() const { return p; } };
struct Flag { bool on; explicit operator bool() const { return on; } };
enum Color { Red, Green, Blue };
struct Shade { Color c; operator Color() const { return c; } };

int main() {
    Mixed a;
    fill(a, 10);
    Mixed b = a;
    show("copy", b);
    Mixed c = static_cast<Mixed &&>(a);
    show("move", c);
    show("from", a);
    Mixed d;
    fill(d, 0);
    d = b;
    show("assign", d);
    fill(b, 30);
    d = static_cast<Mixed &&>(b);
    show("moveassign", d);

    HoldsGreedy g;
    HoldsGreedy h = g;
    printf("%d %d ", h.g.how, h.arr[1].how);
    h = static_cast<const HoldsGreedy &>(g);
    printf("%d %d ", h.g.how, h.arr[1].how);
    FromGreedy f1;
    FromGreedy f2 = f1;
    printf("%d %d\n", f2.how, f2.more);

    int target = 0;
    const Counter ct(target);
    int got = ct.get() + ct.get();
    printf("%d %d %d ", got, ct.reads, target);
    printf("%s %s %s %s %s\n", kind(ct.value), kind(ct.reads), kind(ct.cells[1]), kind(ct.link), kind(*ct.where));
    Outer o;
    const Outer &co = o;
    o.in.get() = 9;
    printf("%s %s %s %d\n", o.a(), o.b(), o.c(), co.in.get());

    Num n{ 21 };
    int cells[5] = { 5, 6, 7, 8, 9 };
    Ptr p{ cells };
    printf("%d %d %d %d %d %d ", n + 1, 2 * n, n % 5, -n, ~n, n << 1);
    printf("%d %d %d ", n > 20, n == 21, n && true);
    printf("%d %d %d %d ", *p, p[2], *(p + 1), (int)(p - cells));
    int total = 1;
    total += n;
    total <<= Num{ 1 };
    printf("%d %d %d ", total, cells[Num{ 3 }], Num{ 4 }[cells]);
    double half = 0.5;
    half += Num{ 2 };
    printf("%.1f %.2f ", half, n / 2.0);
    switch (Num{ 2 }) { case 2: printf("two "); break; default: printf("other "); }
    switch (Shade{ Green }) { case Green: printf("green "); break; default: printf("other "); }
    printf("%d %d %d\n", Flag{ true } && !Flag{ false }, Flag{ true } ? 1 : 2, Shade{ Blue } == Blue);
    return 0;
}
`,
    }),
    tut({
        id: "t_values_or_declarations", stage: 11, status: "supported", title: "T104: Statements that begin with a type",
        code: c`#include <cstdio>
#include <utility>

// Statements that begin with a type but are not declarations, and declarations that look like calls.
struct Log {
    int n;
    Log(int a = 0, int b = 0) : n(a + b) { printf("(%d", n); }
    ~Log() { printf(")"); }
    Log &say(const char *s) { printf(" %s", s); return *this; }
    int operator()(int k) const { return n * k; }
    explicit operator bool() const { return n != 0; }
    static int made() { return 7; }
};
template <typename T> struct Box { T v; Box(T x) : v(x) {} T get() const { return v; } void show() const { printf("<%d>", (int)v); } };
namespace deep { struct Inner { int v; int twice() const { return v * 2; } }; template <typename T> struct Wrap { T w; T get() const { return w; } }; }
struct Agg { int a, b; int sum() const { return a + b; } };
static int twice(int x) { return x * 2; }

template <typename T> void in_template(T x) {
    T{ x };
    T(x).say("dependent");
    typename std::pair<T, int>::first_type{ x }.say("nested");
}

int main() {
    Log(1).say("one");
    Log(1, 2).say("two");
    Log{ 4 }.say("brace");
    Log{};
    Log();
    printf("\n");
    Box<int>(5).show();
    Box<int>{ 6 }.show();
    deep::Inner{ 3 }.twice();
    printf("%d %d ", Agg{ 1, 2 }.sum(), deep::Wrap<int>{ 8 }.get());
    int(3.7);
    int{ 3 };
    void(twice(2));
    Log::made();
    printf("\n");

    int(a) = 4;
    int(b)(5);
    int(c){ 6 };
    int(*pa) = &a;
    int(&rb) = b;
    int(arr)[3] = { 1, 2, 3 };
    int (*fn)(int) = twice;
    int (*fns[2])(int) = { twice, &twice };
    int (Agg::*pm) = &Agg::b;
    Agg ag{ 10, 20 };
    printf("%d %d %d %d %d %d %d %d %d\n", a, b, c, *pa, rb, arr[2], fn(3), fns[1](4), ag.*pm);

    if (Log{ 2 }) printf(" yes ");
    if (Log(0, 0)) printf(" yes "); else printf(" no ");
    if (Log l{ 3 }) printf(" named %d ", l.n);
    while (Log{ 0 }) {}
    for (Log(9).say("init"); a < 6; ++a) printf(" loop");
    switch (Agg{ 1, 1 }.sum()) { case 2: printf(" two"); }
    switch (int k = Agg{ 1, 2 }.sum()) { case 3: printf(" three %d", k); }
    printf("\n%d %d %d\n", (int)sizeof(Agg{ 1, 2 }), (int)sizeof(int(*)(int)), Log(3)(5));
    in_template(Log(1));
    printf("\n");
    return 0;
}
`,
    }),
    tut({
        id: "t_type_traits_objects", stage: 11, status: "supported", title: "T105: Type traits for objects, layout and triviality",
        code: c`#include <cstdio>
#include <type_traits>
struct Plain { int a; };
struct Init { int a = 1; };
struct Empty {};
struct UserDefault { UserDefault() {} int a; };
struct DefaultedAll { DefaultedAll() = default; DefaultedAll(const DefaultedAll &) = default; DefaultedAll &operator=(const DefaultedAll &) = default; ~DefaultedAll() = default; int a; };
struct DefaultedLater { DefaultedLater(); int a; };
DefaultedLater::DefaultedLater() = default;
struct UserCopy { UserCopy() = default; UserCopy(const UserCopy &) {} int a; };
struct UserMove { UserMove() = default; UserMove(UserMove &&) {} UserMove &operator=(UserMove &&) { return *this; } };
struct UserAssign { UserAssign &operator=(const UserAssign &) { return *this; } int a; };
struct UserDtor { ~UserDtor() {} };
struct Virtual { virtual void f() {} int a; };
struct VirtualDtor { virtual ~VirtualDtor() {} };
struct DerivedVD : VirtualDtor { int b; };
struct HoldsCopy { UserCopy c; };
struct HoldsAssign { UserAssign c; int z; };
struct HoldsInit { Init i; };
struct HoldsArray { UserDtor d[2]; };
struct NoCopy { NoCopy() = default; NoCopy(const NoCopy &) = delete; NoCopy &operator=(const NoCopy &) = delete; };
struct NoDefault { NoDefault() = delete; int a; };
struct Conv { operator int() const { return 1; } operator Plain() const { return Plain(); } };
struct FromInt { FromInt(int) {} };
struct ConstMember { const int a; };
struct RefMember { int &r; };
struct Base { int a; };
struct DerivedEmpty : Base {};
struct DerivedMore : Base { int b; };
struct EmptyBase : Empty { int a; };
struct SameFirst : Empty { Empty e; };
class Private { int a; };
class Mixed { public: int a; private: int b; };
class PrivateBase : Base {};
struct WithStatic { static int s; int a; };
struct Bits { int a : 4; int b : 28; };
struct LooseBits { int a : 4; };
struct Padded { char c; int i; };
struct Packed2 { short a; short b; int c; };
struct HasFloat { float f; };
struct Pointers { void *p; int (*f)(int); };
struct Unnamed { union { int a; unsigned b; }; int c; };
struct UnnamedLoose { union { int a; char b; }; };
struct ConstexprCtor { constexpr ConstexprCtor(int x) : v(x) {} private: int v; };
struct PlainCtor { PlainCtor(int x) : v(x) {} int v; };
struct ExplicitDef { explicit ExplicitDef() = default; int a; };
union U { int a; char b; };
union UBad { int a; UserDtor d; };
enum Color { RED };
enum class Mode : short { ON };
#define END std::printf("\n")
template <typename T> static void kinds(const char *n) {
    std::printf("%s %d%d%d%d%d%d%d%d%d%d\n", n, std::is_trivially_default_constructible_v<T>, std::is_trivially_copy_constructible_v<T>,
        std::is_trivially_move_constructible_v<T>, std::is_trivially_copy_assignable_v<T>, std::is_trivially_move_assignable_v<T>,
        std::is_trivially_destructible_v<T>, std::is_trivially_copyable_v<T>, std::is_trivial_v<T>, std::is_standard_layout_v<T>, std::is_pod_v<T>);
}
template <typename T> static void shapes(const char *n) {
    std::printf("%s %d%d%d%d%d%d\n", n, std::is_aggregate_v<T>, std::is_literal_type_v<T>, std::has_virtual_destructor_v<T>,
        std::has_unique_object_representations_v<T>, std::is_empty_v<T>, std::is_polymorphic_v<T>);
}
#define K(...) kinds<__VA_ARGS__>(#__VA_ARGS__), shapes<__VA_ARGS__>(#__VA_ARGS__)
#define C(...) std::printf("%d", std::is_trivially_constructible<__VA_ARGS__>::value)
#define A(...) std::printf("%d", std::is_trivially_assignable<__VA_ARGS__>::value)
int main() {
    K(int); K(const int); K(volatile int); K(int *); K(int &); K(int[3]); K(const int[2]); K(Color); K(Mode); K(std::nullptr_t); K(int Plain::*); K(float); K(bool); K(long long); K(double);
    K(Plain); K(Init); K(Empty); K(UserDefault); K(DefaultedAll); K(DefaultedLater); K(UserCopy); K(UserMove); K(UserAssign); K(UserDtor);
    K(Virtual); K(VirtualDtor); K(DerivedVD); K(HoldsCopy); K(HoldsAssign); K(HoldsInit); K(HoldsArray); K(NoCopy); K(NoDefault);
    K(ConstMember); K(RefMember); K(Base); K(DerivedEmpty); K(DerivedMore); K(EmptyBase); K(SameFirst); K(Private); K(Mixed); K(PrivateBase); K(WithStatic);
    K(Bits); K(LooseBits); K(Padded); K(Packed2); K(HasFloat); K(Pointers); K(Unnamed); K(UnnamedLoose); K(ConstexprCtor); K(PlainCtor); K(ExplicitDef); K(U); K(UBad); K(const Plain); K(Plain[4]); K(FromInt); K(Conv);
    C(int, double); C(int, int *); C(Plain, const Plain &); C(Plain, Plain); C(Plain, Plain &); C(UserCopy, UserCopy); C(UserCopy); C(FromInt, int); C(Base, DerivedMore); C(Base, DerivedMore &); C(int, Conv); C(Plain, Conv); C(int &, int &); C(NoCopy, NoCopy &); C(UserMove, UserMove); C(UserDtor); C(Color, Color); END;
    A(int &, int); A(int &, double); A(int, int); A(Plain &, Plain); A(Plain &, const Plain &); A(UserAssign &, UserAssign &); A(UserMove &, UserMove); A(Base &, DerivedMore &); A(int &, Conv); A(Plain &, Conv); A(HoldsAssign &, HoldsAssign); A(HoldsCopy &, HoldsCopy); A(ConstMember &, ConstMember); END;
    return 0;
}
`,
    }),
    tut({
        id: "t_type_traits_types", stage: 11, status: "supported", title: "T106: Type categories, type changes, common_type and invoke_result",
        code: c`#include <cstdio>
#include <cstddef>
#include <new>
#include <type_traits>
struct S { int f(int) { return 1; } int g() const { return 2; } int d; static int h(double); void operator()(int) {} char operator()(const char *) const { return 'c'; } };
struct D : S {};
union U { int a; };
enum E { E0 };
enum class Small : unsigned char { A };
enum class Big : long long { A };
struct Meters { double v; };
struct Feet { double v; operator Meters() const { return Meters{v * 0.3}; } };
struct Explicit { explicit Explicit(int) {} };
struct Incomplete;
int freefn(int, char);
namespace std { template <> struct common_type<Meters, Feet> { using type = Meters; }; }
#define P(...) std::printf("%d", (int)(__VA_ARGS__))
#define SAME(...) std::printf("%d", (int)std::is_same<__VA_ARGS__>::value)
#define END std::printf("\n")
template <typename T> static void cat(const char *n) {
    std::printf("%s ", n);
    P(std::is_void_v<T>); P(std::is_null_pointer_v<T>); P(std::is_integral_v<T>); P(std::is_floating_point_v<T>); P(std::is_array_v<T>); P(std::is_enum_v<T>); P(std::is_union_v<T>); P(std::is_class_v<T>);
    P(std::is_function_v<T>); P(std::is_pointer_v<T>); P(std::is_lvalue_reference_v<T>); P(std::is_rvalue_reference_v<T>); P(std::is_member_object_pointer_v<T>); P(std::is_member_function_pointer_v<T>);
    std::printf(" ");
    P(std::is_fundamental_v<T>); P(std::is_arithmetic_v<T>); P(std::is_scalar_v<T>); P(std::is_object_v<T>); P(std::is_compound_v<T>); P(std::is_reference_v<T>); P(std::is_member_pointer_v<T>);
    std::printf(" ");
    P(std::is_const_v<T>); P(std::is_volatile_v<T>); P(std::is_signed_v<T>); P(std::is_unsigned_v<T>); P(std::rank_v<T>); P(std::extent_v<T>); P(std::extent_v<T, 1>);
    END;
}
#define CAT(...) cat<__VA_ARGS__>(#__VA_ARGS__)
template <typename T, typename = void> struct has_common : std::false_type {};
template <typename T> struct has_common<T, std::void_t<typename std::common_type<T, int>::type>> : std::true_type {};
template <typename F, typename = void> struct has_result : std::false_type {};
template <typename F> struct has_result<F, std::void_t<std::invoke_result_t<F, int>>> : std::true_type {};
template <typename... B> static int all() { return std::conjunction_v<B...> * 10 + std::disjunction_v<B...>; }
struct Never { template <typename T> struct Fail { static_assert(sizeof(T) == 0, "must not be used"); }; };
int main() {
    CAT(void); CAT(const void); CAT(std::nullptr_t); CAT(bool); CAT(char); CAT(wchar_t); CAT(char16_t); CAT(const unsigned); CAT(volatile long long); CAT(float); CAT(const long double);
    CAT(int[3]); CAT(int[]); CAT(int[2][5]); CAT(const int[4]); CAT(E); CAT(Small); CAT(U); CAT(S); CAT(const S); CAT(int(int)); CAT(void(...)); CAT(int *); CAT(int *const); CAT(int &); CAT(int &&); CAT(S *); CAT(int(*)(int)); CAT(int(&)(int));
    CAT(int S::*); CAT(int (S::*)(int)); CAT(int (S::*)() const); CAT(int (S::*const)(int)); CAT(int *S::*);
    SAME(std::make_signed_t<unsigned>, int); SAME(std::make_signed_t<const unsigned char>, const signed char); SAME(std::make_unsigned_t<char>, unsigned char); SAME(std::make_unsigned_t<volatile long>, volatile unsigned long);
    SAME(std::make_unsigned_t<Small>, unsigned char); SAME(std::make_signed_t<Small>, signed char); SAME(std::make_signed_t<Big>, long long) ; SAME(std::make_unsigned_t<char16_t>, unsigned short); SAME(std::make_signed_t<wchar_t>, int); SAME(std::make_signed_t<unsigned long>, long); END;
    SAME(std::decay_t<int[3]>, int *); SAME(std::decay_t<const int &>, int); SAME(std::decay_t<int(char)>, int (*)(char)); SAME(std::decay_t<const int[2][3]>, const int (*)[3]); SAME(std::decay_t<const char (&)[4]>, const char *); END;
    SAME(std::add_pointer_t<int &>, int *); SAME(std::add_pointer_t<void>, void *); SAME(std::add_lvalue_reference_t<int &&>, int &); SAME(std::add_rvalue_reference_t<int &>, int &); SAME(std::add_lvalue_reference_t<const void>, const void); SAME(std::add_rvalue_reference_t<volatile void>, volatile void); SAME(std::add_cv_t<int>, const volatile int); SAME(std::add_const_t<int &>, int &); END;
    SAME(std::remove_extent_t<int[2][3]>, int[3]); SAME(std::remove_all_extents_t<const int[2][3]>, const int); SAME(std::remove_pointer_t<int *const>, int); SAME(std::remove_cv_t<const volatile int>, int); SAME(std::remove_cv_t<const int *>, const int *); SAME(std::remove_reference_t<int &&>, int); SAME(std::underlying_type_t<Small>, unsigned char); END;
    SAME(std::common_type_t<int>, int); SAME(std::common_type_t<const int &>, int); SAME(std::common_type_t<int, double>, double); SAME(std::common_type_t<char, short, long long>, long long); SAME(std::common_type_t<int, unsigned>, unsigned); SAME(std::common_type_t<S *, const S *>, const S *); SAME(std::common_type_t<D *, S *>, S *); SAME(std::common_type_t<int *, std::nullptr_t>, int *); SAME(std::common_type_t<Meters, Feet>, Meters); SAME(std::common_type_t<void, void>, void); SAME(std::common_type_t<int[3], int *>, int *); P(has_common<double>::value); P(has_common<S>::value); P(has_common<int *>::value); END;
    P(std::is_invocable_v<int(int, char), int, char>); P(std::is_invocable_v<decltype(freefn), int>); P(std::is_invocable_v<int (*)(int), double>); P(std::is_invocable_v<S, const char *>); P(std::is_invocable_v<S &, int>); P(std::is_invocable_v<const S &, int *>); P(std::is_invocable_v<int, int>);
    P(std::is_invocable_v<int (S::*)(int), S &, int>); P(std::is_invocable_v<int (S::*)(int), S *, int>); P(std::is_invocable_v<int (S::*)(int), D &, int>); P(std::is_invocable_v<int (S::*)(int), const S &, int>); P(std::is_invocable_v<int (S::*)() const, const S *>); P(std::is_invocable_v<int S::*, S>); P(std::is_invocable_v<int S::*, int>); P(std::is_invocable_v<int S::*, S *, int>); END;
    P(std::is_invocable_r_v<long, int (*)()>); P(std::is_invocable_r_v<void, int (*)()>); P(std::is_invocable_r_v<int, void (*)()>); P(std::is_invocable_r_v<int *, int (*)()>); P(std::is_invocable_r_v<Explicit, int (*)()>); P(std::is_invocable_r_v<Meters, Feet (*)()>); END;
    SAME(std::invoke_result_t<S &, int>, void); SAME(std::invoke_result_t<const S &, const char *>, char); SAME(std::invoke_result_t<int S::*, S &>, int &); SAME(std::invoke_result_t<int S::*, const S *>, const int &); SAME(std::invoke_result_t<int S::*, S>, int &&); SAME(std::invoke_result_t<int (S::*)(int), S *, int>, int); SAME(std::result_of_t<S(const char *)>, void); SAME(std::result_of_t<decltype (&freefn)(int, char)>, int); P(has_result<S>::value); P(has_result<int>::value); END;
    auto add = [](int a, double b) { return a + b; };
    SAME(std::invoke_result_t<decltype(add), int, int>, double); SAME(std::result_of_t<decltype(add) & (int, int)>, double); P(std::is_invocable_v<decltype(add), S, int>); P(std::is_invocable_r_v<int, decltype(add) &, int, int>); END;
    P(all<>()); std::printf(" "); P(all<std::true_type>()); std::printf(" "); P(all<std::false_type, std::true_type>()); std::printf(" "); P(all<std::true_type, std::is_same<int, int>>()); std::printf(" "); P(all<std::false_type>());
    P(std::negation_v<std::true_type>); P(std::negation_v<std::is_same<int, char>>); P(std::is_base_of_v<std::true_type, std::conjunction<std::true_type, std::is_same<int, int>>>); P(std::is_base_of_v<std::is_same<int, int>, std::disjunction<std::false_type, std::is_same<int, int>>>);
    P(std::conjunction_v<std::false_type, Never::Fail<int>>); P(std::disjunction_v<std::true_type, Never::Fail<int>>); END;
    std::printf("%d ", std::conjunction<std::integral_constant<int, 2>, std::integral_constant<int, 4>>::value); std::printf("%d\n", std::disjunction<std::integral_constant<int, 0>, std::integral_constant<int, 4>>::value);
    P(std::alignment_of_v<double>); P(std::alignment_of_v<char>); P(std::rank_v<int[1][2][3]>); P(std::extent_v<int[1][2][3], 2>); P(std::extent_v<int[], 0>); P(std::extent_v<int[][4], 1>); END;
    using St = std::aligned_storage_t<sizeof(double), alignof(double)>;
    using St2 = std::aligned_storage_t<3>;
    using Un = std::aligned_union_t<10, char, int, S>;
    alignas(16) static std::aligned_storage_t<20, 16> big;
    P(sizeof(St)); P(alignof(St)); P(sizeof(St2)); P(alignof(St2)); P(sizeof(Un)); P(alignof(Un)); P(std::aligned_union<1, char, double>::alignment_value); P(sizeof(big)); P((unsigned long)&big % 16); P(std::is_pod_v<St>); END;
    St st; new (&st) double(2.5); std::printf("%.1f\n", *reinterpret_cast<double *>(&st));
    P(std::bool_constant<true>{}()); P(std::integral_constant<int, 7>{} + 1); SAME(std::true_type::value_type, bool); SAME(std::true_type::type, std::integral_constant<bool, true>); P(std::is_convertible_v<int(&)(int), int (*)(int)>); END;
    return 0;
}
`,
    }),
    tut({
        id: "t_numeric_limits_all", stage: 11, status: "supported", title: "T107: numeric_limits of every arithmetic type",
        code: c`#include <cstdio>
#include <cstdint>
#include <limits>
template <typename T> static void flags(const char *n) {
    using L = std::numeric_limits<T>;
    std::printf("%s %d%d%d%d %d%d%d %d%d %d%d%d%d%d %d %d %d %d | %d %d %d %d\n", n, L::is_specialized, L::is_signed, L::is_integer, L::is_exact,
        L::has_infinity, L::has_quiet_NaN, L::has_signaling_NaN, (int)L::has_denorm, L::has_denorm_loss, L::is_iec559, L::is_bounded, L::is_modulo, L::traps, L::tinyness_before,
        (int)L::round_style, L::digits, L::digits10, L::max_digits10, L::radix, L::min_exponent, L::max_exponent, L::min_exponent10 + L::max_exponent10);
}
template <typename T> static void ints(const char *n) {
    using L = std::numeric_limits<T>;
    flags<T>(n);
    std::printf("  %lld %llu %lld %d\n", (long long)L::min(), (unsigned long long)L::max(), (long long)L::lowest(),
        (int)(L::epsilon() + L::round_error() + L::infinity() + L::quiet_NaN() + L::signaling_NaN() + L::denorm_min()));
}
template <typename T> static void floats(const char *n) {
    using L = std::numeric_limits<T>;
    flags<T>(n);
    std::printf("  %a %a %a %a %a %a\n", (double)L::min(), (double)L::max(), (double)L::lowest(), (double)L::epsilon(), (double)L::round_error(), (double)L::denorm_min() * 0x1p60); // scaled into the normal range
    T inf = L::infinity(), nan = L::quiet_NaN(), sn = L::signaling_NaN();
    std::printf("  %f %f %d %d %d\n", (double)inf, (double)-inf, nan != nan, sn != sn, inf > L::max());
}
struct Money { long c; Money() : c(5) {} };
struct Fixed { int raw; };
namespace std { template <> class numeric_limits<Fixed> { public: static constexpr bool is_specialized = true; static constexpr Fixed max() { return Fixed{99}; } }; }
constexpr double huge = std::numeric_limits<double>::infinity();
constexpr float hugef = -std::numeric_limits<float>::infinity();
constexpr double nothing = std::numeric_limits<double>::quiet_NaN();
constexpr long double hugel = std::numeric_limits<long double>::infinity();
constexpr int64_t biggest = std::numeric_limits<int64_t>::max();
static_assert(huge > 1e300 && hugef < 0 && nothing != nothing && hugel > 1e300L, "constants");
static_assert(std::numeric_limits<int>::min() + 1 == -std::numeric_limits<int>::max(), "ints");
int table[std::numeric_limits<unsigned char>::max() + 1];
const bool &bound = std::numeric_limits<int>::is_signed;
#define I(T) ints<T>(#T)
int main() {
    I(bool); I(char); I(signed char); I(unsigned char); I(wchar_t); I(char16_t); I(char32_t); I(short); I(unsigned short); I(int); I(unsigned); I(long); I(unsigned long); I(long long); I(unsigned long long);
    I(const int); I(volatile unsigned); I(const volatile short);
    floats<float>("float"); floats<double>("double"); floats<const double>("const double");
    std::printf("%d %d %ld\n", std::numeric_limits<Money>::is_specialized, std::numeric_limits<Money>::digits, std::numeric_limits<Money>::max().c);
    std::printf("%d %d %d\n", std::numeric_limits<Fixed>::max().raw, std::numeric_limits<const Fixed>::max().raw, std::numeric_limits<int *>::is_specialized);
    std::printf("%d %d %d %d\n", (int)std::round_toward_zero, (int)std::round_to_nearest, (int)std::denorm_present, (int)std::denorm_indeterminate);
    std::printf("%d %lld %d\n", (int)(sizeof(table) / sizeof(table[0])), (long long)biggest, bound);
    std::printf("%d %d\n", std::numeric_limits<long double>::is_iec559, std::numeric_limits<long double>::is_specialized);
    return 0;
}
`,
    }),
    tut({
        id: "t_class_sizes", stage: 11, status: "supported", title: "T108: Sizes of classes with bases, empty members and padding",
        code: c`#include <cstdio>
#include <cstddef>
struct Empty {};
struct EmptyBase : Empty { int a; };
struct EmptyChain : EmptyBase { char c; };
struct SameFirst : Empty { Empty e; int z; };
struct TwoEmpty { Empty a; Empty b; };
struct Deep : Empty {}; struct Deeper : Deep { short s; };
struct Vempty : Empty { virtual void f() {} int a; };
struct Pad { int a; char b; };
struct PadMore : Pad { char c; };
class Hid { int a; char b; };
class HidMore : Hid { char c; };
struct NonPod { NonPod() {} int a; char b; };
struct NonPodMore : NonPod { char c; };
struct NonPodMore2 : NonPodMore { char d; short e; };
struct HoldsNonPod { NonPod n; char c; };
struct VPad { virtual ~VPad() {} char b; };
struct VPadMore : VPad { char c; int d; };
struct Mem { Empty e; int a; };
#define S(T) std::printf("%s %d %d\n", #T, (int)sizeof(T), (int)alignof(T))
int main() {
    S(Empty); S(EmptyBase); S(EmptyChain); S(SameFirst); S(TwoEmpty); S(Deep); S(Deeper); S(Vempty); S(Pad); S(PadMore); S(HidMore); S(NonPodMore); S(NonPodMore2); S(HoldsNonPod); S(VPad); S(VPadMore); S(Mem);
    NonPodMore m; m.a = 1; m.b = 2; m.c = 3; NonPod n; n.a = 7; n.b = 8;
    static_cast<NonPod &>(m) = n; std::printf("%d %d %d\n", m.a, m.b, m.c);
    EmptyBase e; e.a = 5; Empty &r = e; r = Empty(); std::printf("%d\n", e.a);
    return 0;
}
`,
    }),
    tut({
        id: "t_member_templates_named", stage: 11, status: "supported", title: "T109: Conversion functions and templates named through a class",
        code: c`#include <cstdio>
template <typename T, T v> struct IC { static constexpr T value = v; constexpr operator T() const { return value; } constexpr T operator()() const { return value; } };
struct Never { template <typename T> struct Fail { static constexpr int n = sizeof(T); }; template <typename T> using Ptr = T *; };
namespace deep { struct Outer { struct In { template <typename T, int N> struct Arr { T v[N]; }; }; }; }
template <typename T> struct Size { static constexpr int n = sizeof(T); };
int main() {
    int a = IC<int, 7>{} + 1;
    int b = (int)(IC<int, 7>{} + 1);
    int c = IC<int, 7>()() + 1, d = 1 + IC<int, 7>{};
    std::printf("%d %d %d %d\n", a, b, c, d);
    std::printf("%d\n", Never::Fail<int>::n);
    std::printf("%d\n", Size<Never::Fail<int>>::n);
    Never::Fail<char> f; (void)f; Never::Ptr<int> p = &a; deep::Outer::In::Arr<short, 3> arr = {{1, 2, 3}};
    std::printf("%d %d %d\n", *p, arr.v[2], Size<deep::Outer::In::Arr<short, 3>>::n);
    return 0;
}
`,
    }),
    tut({
        id: "t_const_arrays_member_pointers", stage: 11, status: "supported", title: "T110: Const arrays, conditional results and member pointers",
        code: c`#include <cstdio>
#include <type_traits>
struct S { int d; int f(int) { return 1; } int g() const { return 2; } };
template <typename T> struct RE { static constexpr int n = 0; using type = T; };
template <typename T, unsigned long N> struct RE<T[N]> { static constexpr int n = N; using type = T; };
template <typename T> struct IC { static constexpr int n = 0; };
template <typename T> struct IC<const T> { static constexpr int n = 1 + (int)sizeof(T); };
template <typename T> T dv();
template <typename A, typename B, typename = void> struct Tern { static constexpr int n = 0; };
template <typename A, typename B> struct Tern<A, B, std::void_t<decltype(false ? dv<A>() : dv<B>())>> { static constexpr int n = 1; };
template <typename V, typename F, typename... A> struct Call { static constexpr int n = 0; };
template <typename F, typename... A> struct Call<std::void_t<decltype(dv<F>()(dv<A>()...))>, F, A...> { static constexpr int n = 1; };
template <typename V, typename O, typename M, typename... A> struct Mem { static constexpr int n = 0; };
template <typename O, typename M, typename... A> struct Mem<std::void_t<decltype((dv<O>().*dv<M>())(dv<A>()...))>, O, M, A...> { static constexpr int n = 1; };
int two(int, char) { return 5; }
#define P(...) std::printf("%d ", (int)(__VA_ARGS__))
int main() {
    P(RE<int[2][3]>::n); P(sizeof(RE<int[2][3]>::type)); P(std::is_same_v<RE<int[2][3]>::type, int[3]>); P(std::is_same_v<int[3], int[3]>); P(std::is_same_v<int[3], int[4]>); std::printf("\n");
    P(IC<const int[4]>::n); P(IC<int[4]>::n); P(IC<const int[2][3]>::n); P(std::is_same_v<std::remove_const_t<const int[4]>, int[4]>); P(std::is_same_v<std::add_const_t<int[4]>, const int[4]>); std::printf("\n");
    P(Tern<S, int>::n); P(Tern<int *, int>::n); P(Tern<int, double>::n); P(Tern<S, S>::n); P(Tern<int *, char *>::n); P(Tern<void, int>::n); P(Tern<void, void>::n); std::printf("\n");
    P(Call<void, int, int>::n); P(Call<void, int (*)(int, char), int>::n); P(Call<void, int (&)(int, char), int, char>::n); P(Call<void, int (&&)(int, char), int, char>::n); P(Call<void, int (&&)(int, char), int>::n); P(Call<void, int (*)(int *), int>::n); P(Call<void, int (*)(int, ...), int, S *>::n); P(Call<void, S, int>::n); std::printf("\n");
    P(Mem<void, S &, int (S::*)(int), int>::n); P(Mem<void, const S &, int (S::*)(int), int>::n); P(Mem<void, const S &, int (S::*)() const>::n); P(Mem<void, S &, int (S::*)(int)>::n); P(Mem<void, S &, int (S::*)(int), S *>::n); std::printf("\n");
    P(std::is_same_v<decltype((dv<S &>().*dv<int S::*>())), int &>); P(std::is_same_v<decltype((dv<S &&>().*dv<int S::*>())), int &&>); P(std::is_same_v<decltype((dv<S>().*dv<int S::*>())), int &&>); P(std::is_same_v<decltype((dv<const S &>().*dv<int S::*>())), const int &>); std::printf("\n");
    int (&&r)(int, char) = two; int (&l)(int, char) = two; P(r(1, 'a')); P(l(1, 'a')); P(std::is_same_v<decltype(two), int(int, char)>); P(std::is_same_v<decltype(&two), int (*)(int, char)>); std::printf("\n");
    return 0;
}
`,
    }),
    tut({
        id: "t_const_member_functions", stage: 11, status: "supported", title: "T111: Function types with const, and perfect forwarding of functions",
        code: c`#include <cstdio>
#include <type_traits>
template <typename F, typename... A> constexpr auto inv(F &&f, A &&...args) -> decltype(static_cast<F &&>(f)(static_cast<A &&>(args)...)) { return static_cast<F &&>(f)(static_cast<A &&>(args)...); }
template <typename F> constexpr int kind(F &&) { return std::is_lvalue_reference_v<F> * 2 + std::is_function_v<std::remove_reference_t<F>>; }
int two(int, char c) { return 5 + c; }
int one(int a) { return a; }
enum E1 { A1 }; enum E2 { A2 };
struct S { int g() const { return 3; } int f(const int) { return 4; } const int k = 6; int arr[2] = {7, 8}; };
#define P(...) std::printf("%d ", (int)(__VA_ARGS__))
int main() {
    using Fn = int(int, char);
    P(std::is_same_v<decltype(std::declval<Fn>()), Fn &>); P(std::is_same_v<decltype(std::declval<Fn>()), Fn &&>); P(kind(two)); P(kind(&two)); std::printf("\n");
    P(inv(two, 1, 'a')); P(inv(&two, 1, 'a')); P(inv(one, 4)); std::printf("\n");
    P(std::is_same_v<decltype(inv(std::declval<int (&)(int, char)>(), 1, 'a')), int>); std::printf("\n");
    P(std::is_same_v<decltype(inv(std::declval<Fn>(), 1, 'a')), int>); std::printf("\n");
    P(std::is_invocable_v<Fn, int, char>); P(std::is_invocable_v<int(int), int>); P(std::is_invocable_v<int(), int>); P(std::is_invocable_v<int()>); std::printf("\n");
    P(std::is_same_v<E1, E2>); P(std::is_same_v<const E1, E1>); P(std::is_same_v<void(const int), void(int)>); P(std::is_same_v<int (S::*)() const, int (S::*)()>); P(std::is_same_v<decltype(&S::g), int (S::*)() const>); P(std::is_same_v<decltype(&S::f), int (S::*)(int)>); std::printf("\n");
    const S cs; const S *ps = &cs; int (S::*mg)() const = &S::g; const int S::*mk = &S::k; int (S::*ma)[2] = &S::arr;
    P((cs.*mg)()); P((ps->*mg)()); P(cs.*mk); P((cs.*ma)[1]); P((S().*mg)()); P(S().*mk); std::printf("\n");
    return 0;
}
`,
    }),
    tut({
        id: "t_trailing_return_packs", stage: 11, status: "supported", title: "T112: Trailing return types that use parameter packs",
        code: c`#include <cstdio>
template <typename F> int a1(F &&f) { return f(1, 'a'); }
template <typename F> int a2(F &&f) { return static_cast<F &&>(f)(1, 'a'); }
template <typename F> auto a3(F &&f) -> decltype(f(1, 'a')) { return f(1, 'a'); }
template <typename F> auto a4(F &&f) -> decltype(static_cast<F &&>(f)(1, 'a')) { return 9; }
template <typename F, typename... A> auto a5(F &&f, A &&...args) -> decltype(f(args...)) { return f(args...); }
template <typename F, typename... A> auto a6(F &&f, A &&...args) -> decltype(f(static_cast<A &&>(args)...)) { return f(static_cast<A &&>(args)...); }
int two(int, char c) { return 5 + c; }
int main() {
    std::printf("%d\n", a1(two));
    std::printf("%d\n", a2(two));
    std::printf("%d\n", a3(two));
    std::printf("%d\n", a4(two));
    std::printf("%d\n", a5(two, 1, 'a'));
    std::printf("%d\n", a6(two, 1, 'a'));
    return 0;
}
`,
    }),
    tut({
        id: "t_function_pointer_refs", stage: 11, status: "supported", title: "T113: Calls through references to function pointers",
        code: c`#include <cstdio>
int two(int, char c) { return 5 + c; }
typedef int (*Fp)(int, char);
int viaL(Fp &f) { return f(1, 'a'); }
int viaC(const Fp &f) { return f(1, 'a'); }
int viaR(Fp &&f) { return f(1, 'a'); }
int main() {
    Fp fp = two;
    std::printf("%d\n", viaL(fp)); std::fflush(stdout);
    std::printf("%d\n", viaC(fp)); std::fflush(stdout);
    std::printf("%d\n", viaC(two)); std::fflush(stdout);
    std::printf("%d\n", viaC(&two)); std::fflush(stdout);
    std::printf("%d\n", viaR(two)); std::fflush(stdout);
    std::printf("%d\n", viaR(&two)); std::fflush(stdout);
    Fp &&r = &two; std::printf("%d\n", r(1, 'a')); std::fflush(stdout);
    return 0;
}
`,
    }),
    tut({
        id: "t_const_member_function_patterns", stage: 11, status: "supported", title: "T114: Partial specialisations for const member functions",
        code: c`#include <cstdio>
struct S { int g() const { return 3; } int h() { return 4; } };
typedef int (S::*MC)() const;
typedef int (S::*MN)();
template <typename A, typename B> struct same { static const int v = 0; };
template <typename A> struct same<A, A> { static const int v = 1; };
template <typename T> struct isc { static const int v = 0; };
template <typename C, typename R> struct isc<R (C::*)() const> { static const int v = 1; };
template <typename C, typename R> struct isc<R (C::*)()> { static const int v = 2; };
int main() {
    std::printf("%d\n", (int)__is_same(MC, MN));
    std::printf("%d\n", (int)__is_same(int (S::*)() const, int (S::*)()));
    std::printf("%d\n", same<MC, MN>::v);
    std::printf("%d\n", same<int (S::*)() const, int (S::*)()>::v);
    std::printf("%d\n", same<decltype(&S::g), decltype(&S::h)>::v);
    std::printf("%d %d\n", isc<MC>::v, isc<MN>::v);
    std::printf("%d %d\n", isc<decltype(&S::g)>::v, isc<decltype(&S::h)>::v);
    return 0;
}
`,
    }),
    tut({
        id: "t_empty_base_values", stage: 11, status: "supported", title: "T115: Values and constants of classes with empty bases",
        code: c`#include <cstdio>
#include <type_traits>
struct Empty {};
struct Tag {};
struct WithBase : Empty { int x; };
struct TwoLevel : WithBase { char c; };
struct Padded { int a; char b; };
struct FromPadded : Padded { char c; };
constexpr int assigned() {
    WithBase a{}; WithBase b{};
    a.x = 5;
    b = a;
    TwoLevel t{}; TwoLevel u{};
    t.x = 7; t.c = 'q';
    u = t;
    Padded p{1, 2}; Padded q{};
    q = p;
    return b.x * 10000 + u.x * 1000 + u.c + q.a + q.b;
}
constexpr int copied() {
    TwoLevel t{};
    t.x = 3; t.c = 4;
    TwoLevel u = t;
    return u.x * 10 + u.c;
}
static_assert(assigned() == 57000 + 'q' + 3, "assignment");
static_assert(copied() == 34, "copy");
int main() {
    WithBase w{Empty(), 5};
    WithBase v{{}, 6};
    TwoLevel t{{{}, 8}, 'z'};
    FromPadded f{{1, 2}, 3};
    std::printf("%d %d %d %c\n", w.x, v.x, t.x, t.c);
    std::printf("%d %d %d\n", f.a, f.b, f.c);
    std::printf("%d %d\n", assigned(), copied());
    FromPadded g{{9, 8}, 7};
    static_cast<Padded &>(g) = Padded{4, 5};
    std::printf("%d %d %d\n", g.a, g.b, g.c);
    return 0;
}
`,
    }),
    tut({
        id: "t_unique_ptr_all", stage: 11, status: "supported", title: "T116: unique_ptr with deleters, arrays, conversions and comparisons",
        code: c`#include <cstdio>
#include <memory>
#include <utility>
struct Log {
    int id;
    explicit Log(int i) : id(i) { std::printf("+%d ", id); }
    Log(const Log &o) : id(o.id + 100) { std::printf("c%d ", id); }
    virtual ~Log() { std::printf("-%d ", id); }
    virtual const char *name() const { return "log"; }
};
struct Sub : Log {
    explicit Sub(int i) : Log(i) {}
    ~Sub() override { std::printf("sub "); }
    const char *name() const override { return "sub"; }
};
struct Counting {
    int calls;
    Counting() : calls(0) {}
    void operator()(Log *p) { ++calls; std::printf("del%d ", calls); delete p; }
};
struct Big { char room[12]; void operator()(int *p) const { delete p; } };
struct NullFd {
    int fd;
    NullFd(int f = -1) : fd(f) {}
    NullFd(std::nullptr_t) : fd(-1) {}
    explicit operator bool() const { return fd != -1; }
    friend bool operator==(NullFd a, NullFd b) { return a.fd == b.fd; }
    friend bool operator!=(NullFd a, NullFd b) { return a.fd != b.fd; }
};
struct CloseFd { using pointer = NullFd; void operator()(NullFd f) const { std::printf("close%d ", f.fd); } };
void release_int(int *p) { std::printf("fn%d ", *p); delete p; }

class Widget {
    struct Impl;
    std::unique_ptr<Impl> impl;
public:
    explicit Widget(int v);
    ~Widget();
    Widget(Widget &&) noexcept;
    Widget &operator=(Widget &&) noexcept;
    int value() const;
};

std::unique_ptr<Log> make(bool sub) {
    if (sub) return std::make_unique<Sub>(7);
    return std::unique_ptr<Log>(new Log(8));
}
void sink(std::unique_ptr<Log> p) { std::printf("sink:%s ", p->name()); }

int main() {
    {
        std::unique_ptr<Log> a(new Log(1)), b = make(true), c;
        std::printf("%s %s %d\n", a->name(), b->name(), (bool)c);
        c = std::move(a);
        std::printf("%d %d %d\n", a == nullptr, c != nullptr, (*c).id);
        a = std::move(b);
        swap(a, c);
        std::printf("%d %d\n", a->id, c->id);
        c = nullptr;
        a.reset(new Sub(2));
        Log *raw = a.release();
        std::printf("%d ", raw->id);
        delete raw;
        a.reset();
        sink(make(false));
        sink(std::make_unique<Sub>(3));
        std::printf("\n");
    }
    {
        Counting shared;
        std::unique_ptr<Log, Counting> own(new Log(10));
        std::unique_ptr<Log, Counting &> ref(new Log(11), shared);
        own.reset(new Log(12));
        ref.reset();
        ref.reset(new Log(13));
        std::unique_ptr<Log, Counting &> other(std::move(ref));
        std::printf("%d %d %d\n", own.get_deleter().calls, shared.calls, &other.get_deleter() == &shared);
        const auto &cown = own;
        std::printf("%d %d\n", cown.get_deleter().calls, cown->id);
    }
    std::printf("\n");
    {
        std::unique_ptr<int, void (*)(int *)> f(new int(5), release_int);
        std::unique_ptr<int, void (*)(int *)> g(nullptr, &release_int);
        auto lam = [](int *p) { std::printf("lam%d ", *p); delete p; };
        std::unique_ptr<int, decltype(lam)> h(new int(6), lam);
        g = std::move(f);
        std::unique_ptr<void, CloseFd> fd(NullFd(4));
        fd.reset(NullFd(5));
        std::printf("%d %d %d\n", *g, *h, fd.get().fd);
    }
    std::printf("\n");
    {
        std::unique_ptr<int[]> v(new int[4]{1, 2, 3, 4});
        auto z = std::make_unique<int[]>(3);
        auto logs = std::make_unique<std::unique_ptr<Log>[]>(2);
        logs[0] = std::make_unique<Log>(20);
        logs[1] = std::make_unique<Sub>(21);
        v[2] += 10;
        std::printf("%d %d %d %s\n", v[2], z[0] + z[1] + z[2], v != nullptr, logs[1]->name());
        std::unique_ptr<const int[]> cv(std::move(v));
        std::printf("%d %d\n", cv[2], v.get() == nullptr);
        v.reset(new int[2]{8, 9});
        v.reset(nullptr);
        z = nullptr;
        std::printf("%d %d\n", !v, !z);
    }
    std::printf("\n");
    {
        Widget w(42), x(1);
        x = std::move(w);
        Widget y(std::move(x));
        std::printf("%d\n", y.value());
    }
    std::printf("%d %d %d %d\n", (int)sizeof(std::unique_ptr<int>), (int)sizeof(std::unique_ptr<int, Counting>),
                (int)sizeof(std::unique_ptr<int, void (*)(int *)>), (int)sizeof(std::unique_ptr<int, Big>));
    int arr[2] = {1, 2};
    struct Keep { void operator()(int *) const {} };
    std::unique_ptr<int, Keep> lo(&arr[0]), hi(&arr[1]);
    std::printf("%d %d %d %d %d %d\n", lo < hi, lo > hi, lo <= hi, lo >= hi, lo == hi, lo != hi);
    std::printf("%d %d %d\n", lo > nullptr, nullptr < hi, nullptr >= lo);
    std::printf("%d\n", std::hash<std::unique_ptr<int, Keep>>()(lo) == std::hash<int *>()(&arr[0]));
    return 0;
}
struct Widget::Impl { int v; ~Impl() { std::printf("~impl%d ", v); } };
Widget::Widget(int v) : impl(new Impl{v}) {}
Widget::~Widget() = default;
Widget::Widget(Widget &&) noexcept = default;
Widget &Widget::operator=(Widget &&) noexcept = default;
int Widget::value() const { return impl->v; }
`,
    }),
    tut({
        id: "t_shared_ptr_all", stage: 11, status: "supported", title: "T117: shared_ptr, weak_ptr and enable_shared_from_this",
        code: c`#include <cstdio>
#include <memory>
#include <utility>
struct Base {
    int b;
    explicit Base(int v) : b(v) { std::printf("+B%d ", b); }
    virtual ~Base() { std::printf("-B%d ", b); }
    virtual int kind() const { return 1; }
};
struct Derived : Base {
    int d;
    Derived(int v, int w) : Base(v), d(w) {}
    ~Derived() override { std::printf("-D%d ", d); }
    int kind() const override { return 2; }
};
struct Plain { int x, y; ~Plain() { std::printf("-P%d ", x); } };
static bool watching = false;
struct Del {
    int tag;
    explicit Del(int t) : tag(t) {}
    Del(const Del &o) : tag(o.tag) {}
    ~Del() { if (watching) std::printf("~del "); }
    template <typename T> void operator()(T *p) const { std::printf("del%d ", tag); delete p; }
};
struct Node {
    int v;
    std::shared_ptr<Node> next;
    std::weak_ptr<Node> prev;
    explicit Node(int n) : v(n) {}
    ~Node() { std::printf("-N%d ", v); }
};
struct Self : std::enable_shared_from_this<Self> {
    int v;
    explicit Self(int n) : v(n) {}
    std::shared_ptr<Self> me() { return shared_from_this(); }
    std::shared_ptr<const Self> me() const { return shared_from_this(); }
};
struct MoreSelf : Self { MoreSelf() : Self(77) {} };

int main() {
    {
        std::shared_ptr<Base> a = std::make_shared<Derived>(1, 2);
        std::shared_ptr<Base> b(new Derived(3, 4)), c = a, e;
        std::printf("%ld %ld %ld %d %d\n", a.use_count(), b.use_count(), e.use_count(), c->kind(), a == c);
        a = b;
        std::printf("%ld %ld %d\n", a.use_count(), c.use_count(), a.unique());
        c.reset();
        std::printf("| ");
        std::shared_ptr<Derived> d = std::static_pointer_cast<Derived>(b);
        std::printf("%d %ld\n", d->d, d.use_count());
        std::shared_ptr<const Base> k = b;
        std::shared_ptr<Base> m = std::const_pointer_cast<Base>(k);
        std::shared_ptr<int> part(d, &d->d);
        a.reset(); b.reset(); d.reset(); k.reset(); m = nullptr;
        std::printf("%d %ld\n", *part, part.use_count());
        swap(a, b);
        e = std::move(c);
    }
    std::printf("\n");
    {
        std::shared_ptr<int> p(new int(5), Del(1));
        std::shared_ptr<int> q(new int(6), Del(2), std::allocator<int>());
        std::shared_ptr<int> n(nullptr, [](int *x) { std::printf("null%d ", x == nullptr); });
        std::printf("%d %d %ld\n", *p, *q, n.use_count());
        p = q;
        std::printf("%d %ld\n", *p, q.use_count());
        p.reset(new int(8));
        p.reset(new int(9), Del(3));
        std::weak_ptr<int> w;
        {
            std::shared_ptr<int> t(new int(1), Del(9));
            std::printf("[ ");
            watching = true;
            w = t;
            t.reset();
            watching = false;
            std::printf("] ");
        }
        std::printf("%d\n", w.expired());
    }
    std::printf("\n");
    {
        std::unique_ptr<Base> u(new Derived(5, 6));
        std::shared_ptr<Base> s(std::move(u));
        std::printf("%d %d %ld\n", u == nullptr, s->kind(), s.use_count());
        s = std::make_unique<Derived>(7, 8);
        std::unique_ptr<int, Del> ud(new int(3), Del(4));
        std::shared_ptr<int> sd = std::move(ud);
        std::printf("%d\n", *sd);
        std::unique_ptr<Base> none;
        std::shared_ptr<Base> sn(std::move(none));
        std::printf("%ld\n", sn.use_count());
    }
    std::printf("\n");
    {
        auto head = std::make_shared<Node>(1);
        head->next = std::make_shared<Node>(2);
        head->next->prev = head;
        head->next->next = std::make_shared<Node>(3);
        head->next->next->prev = head->next;
        std::printf("%ld %ld %d\n", head.use_count(), head->next.use_count(), head->next->next->prev.lock()->prev.lock()->v);
        std::weak_ptr<Node> w = head->next, w2(w), w3;
        w3 = std::move(w2);
        std::printf("%ld %d %d\n", w3.use_count(), w2.expired(), w3.lock()->v);
        head = head->next;
        std::printf("| %ld %d\n", w3.use_count(), head->prev.expired());
        head.reset();
        std::printf("| %d %d\n", w3.expired(), w3.lock() == nullptr);
        w3.reset();
    }
    {
        auto s = std::make_shared<Self>(4);
        auto t = s->me();
        std::shared_ptr<const Self> cs = s;
        auto u = cs->me();
        std::printf("%ld %d %d\n", s.use_count(), t->v, u == s);
        std::weak_ptr<Self> ws = s->weak_from_this();
        Self copy = *s;
        std::printf("%d %d\n", ws.expired(), copy.weak_from_this().expired());
        std::shared_ptr<MoreSelf> ms(new MoreSelf);
        std::printf("%d %ld\n", ms->me()->v, ms.use_count());
        std::unique_ptr<Self> us(new Self(12));
        std::shared_ptr<Self> su = std::move(us);
        std::printf("%d %ld\n", su->me()->v, su.use_count());
    }
    {
        std::shared_ptr<int[]> arr(new int[3]{1, 2, 3});
        std::shared_ptr<Plain[]> ps(new Plain[2]{{1, 2}, {3, 4}});
        std::shared_ptr<int[3]> fixed(new int[3]{4, 5, 6});
        std::shared_ptr<int[]> open = fixed;
        std::printf("%d %d %d %d\n", arr[1], ps[1].y, fixed[2], open[0]);
        std::shared_ptr<int[]> fromu = std::make_unique<int[]>(2);
        std::printf("%d\n", fromu[1]);
    }
    std::printf("\n");
    {
        std::shared_ptr<void> v = std::make_shared<Plain>(Plain{5, 6});
        std::printf("%d ", std::static_pointer_cast<Plain>(v)->y);
        std::shared_ptr<int> a = std::make_shared<int>(1), b = a, c = std::make_shared<int>(2);
        std::printf("%d %d %d\n", a.owner_before(b), b.owner_before(a), a.owner_before(c) != c.owner_before(a));
        std::weak_ptr<int> w = a;
        std::owner_less<std::shared_ptr<int>> less;
        std::owner_less<> any;
        std::printf("%d %d %d\n", less(a, b), less(a, w), any(w, a));
        std::shared_ptr dg(w);
        std::weak_ptr wg(a);
        std::printf("%ld %ld\n", dg.use_count(), wg.use_count());
        std::printf("%d %d %d\n", a != c, a > nullptr, nullptr == a);
        std::printf("%d\n", std::hash<std::shared_ptr<int>>()(a) == std::hash<int *>()(a.get()));
        std::printf("%d %d\n", (int)sizeof(a), (int)sizeof(w));
    }
    std::printf("\n");
    return 0;
}
`,
    }),
    tut({
        id: "t_allocators_raw_memory", stage: 11, status: "supported", title: "T118: Allocators, their traits, raw memory and std::hash",
        code: c`#include <cstdio>
#include <cstdint>
#include <memory>
#include <type_traits>
static int live = 0;
struct Track {
    int v;
    Track() : v(-1) { ++live; }
    Track(int n) : v(n) { ++live; }
    Track(const Track &o) : v(o.v) { ++live; std::printf("c%d ", v); }
    Track(Track &&o) : v(o.v) { o.v = 0; ++live; std::printf("m%d ", v); }
    ~Track() { --live; std::printf("~%d ", v); }
};
struct Tricky { int v; Tricky *operator&() { return nullptr; } };

template <typename T>
struct Arena {
    using value_type = T;
    int id;
    explicit Arena(int i) : id(i) {}
    template <typename U> Arena(const Arena<U> &o) : id(o.id) {}
    T *allocate(std::size_t n) { std::printf("a%d:%d ", id, (int)n); return static_cast<T *>(::operator new(n * sizeof(T))); }
    void deallocate(T *p, std::size_t n) { std::printf("d%d:%d ", id, (int)n); ::operator delete(p); }
    template <typename U> bool operator==(const Arena<U> &o) const { return id == o.id; }
    template <typename U> bool operator!=(const Arena<U> &o) const { return id != o.id; }
};
struct Fancy {
    using value_type = int;
    using size_type = unsigned char;
    using propagate_on_container_swap = std::true_type;
    int *allocate(size_type n) { return new int[n]; }
    void deallocate(int *p, size_type) { delete[] p; }
    template <typename... A> void construct(int *p, A... a) { *p = (0 + ... + a) * 2; std::printf("make "); }
    void destroy(int *) { std::printf("drop "); }
    size_type max_size() const { return 100; }
    Fancy select_on_container_copy_construction() const { std::printf("select "); return *this; }
    template <typename U> struct rebind { using other = std::allocator<U>; };
};
template <typename T, typename X> struct Smart {
    T *p;
    static Smart pointer_to(T &r) { return Smart{&r}; }
};
struct alignas(64) Wide { int v; };
struct UsesA { using allocator_type = std::allocator<int>; };

int main() {
    {
        std::allocator<Track> a, b;
        Track *p = a.allocate(3);
        a.construct(p, 5);
        std::allocator_traits<std::allocator<Track>>::construct(a, p + 1);
        std::uninitialized_copy(p, p + 1, p + 2);
        std::printf("%d %d %d %d %d\n", p[0].v, p[1].v, p[2].v, live, a == b);
        a.destroy(p);
        std::destroy(p + 1, p + 3);
        a.deallocate(p, 3);
        std::printf("%d\n", live);
        std::allocator<char> c(a);
        std::printf("%d %lu %lu\n", (int)std::is_same_v<std::allocator<Track>::rebind<int>::other, std::allocator<int>>,
                    (unsigned long)c.max_size(), (unsigned long)std::allocator<int>().max_size());
        std::allocator<Wide> wa;
        Wide *w = wa.allocate(2);
        std::printf("%d\n", (int)(reinterpret_cast<std::uintptr_t>(w) % 64));
        wa.deallocate(w, 2);
    }
    {
        using AT = std::allocator_traits<Arena<Track>>;
        using FT = std::allocator_traits<Fancy>;
        Arena<Track> ar(3);
        Track *p = AT::allocate(ar, 2);
        AT::construct(ar, p, 1);
        AT::destroy(ar, p);
        AT::deallocate(ar, p, 2);
        std::printf("\n%d %d %d %d\n", (int)std::is_same_v<AT::pointer, Track *>, (int)std::is_same_v<AT::rebind_alloc<int>, Arena<int>>,
                    (int)AT::is_always_equal::value, (int)AT::propagate_on_container_swap::value);
        Fancy f;
        int *q = FT::allocate(f, 2);
        FT::construct(f, q, 1, 2, 3);
        int got = *q;
        FT::destroy(f, q);
        FT::deallocate(f, q, 2);
        Fancy g = FT::select_on_container_copy_construction(f);
        std::printf("%d %d %d %d %d\n", got, (int)FT::max_size(g), (int)sizeof(FT::size_type), (int)FT::is_always_equal::value,
                    (int)FT::propagate_on_container_swap::value);
        std::printf("%d %d\n", (int)std::is_same_v<FT::rebind_alloc<char>, std::allocator<char>>, (int)std::is_same_v<FT::const_pointer, const int *>);
        auto s = std::allocate_shared<Track>(Arena<int>(4), 6);
        std::printf("%d ", s->v);
        std::shared_ptr<Track> t(new Track(7), std::default_delete<Track>(), Arena<char>(5));
        s = t;
        std::printf("| ");
    }
    std::printf("\n");
    {
        alignas(Track) unsigned char room[4 * sizeof(Track)];
        Track *p = reinterpret_cast<Track *>(room);
        Track src[2] = {1, 2};
        Track *e = std::uninitialized_copy_n(src, 2, p);
        e = std::uninitialized_move(src, src + 1, e);
        auto pr = std::uninitialized_move_n(src + 1, 1, e);
        std::printf("%d %d %d %d\n", (int)(pr.first - src), (int)(pr.second - p), p[2].v, p[3].v);
        std::destroy_n(p, 3);
        std::destroy_at(p + 3);
        std::uninitialized_fill(p, p + 2, Track(9));
        std::uninitialized_fill_n(p + 2, 1, Track(8));
        std::uninitialized_default_construct(p + 3, p + 4);
        std::printf("%d %d\n", p[2].v, p[3].v);
        std::destroy_n(p, 4);
        int raw[4] = {1, 1, 1, 1};
        std::uninitialized_value_construct_n(raw, 2);
        std::uninitialized_value_construct(raw + 3, raw + 4);
        std::uninitialized_default_construct_n(raw + 2, 1);
        std::printf("\n%d %d %d %d\n", raw[0], raw[1], raw[2], raw[3]);
    }
    std::printf("\n%d\n", live);
    {
        Tricky t{3};
        std::printf("%d %d\n", std::addressof(t)->v, &t == nullptr);
        static int global;
        constexpr int *cp = std::addressof(global);
        std::printf("%d\n", cp == &global);
        using P1 = std::pointer_traits<int *>;
        using P2 = std::pointer_traits<Smart<int, char>>;
        int n = 5;
        std::printf("%d %d %d %d\n", *P1::pointer_to(n), *P2::pointer_to(n).p, (int)std::is_same_v<P1::rebind<char>, char *>,
                    (int)std::is_same_v<P2::rebind<long>, Smart<long, char>>);
        std::printf("%d %d\n", (int)std::is_same_v<P2::element_type, int>, (int)std::is_same_v<P2::difference_type, std::ptrdiff_t>);
        alignas(16) char buf[64];
        void *at = buf + 1;
        std::size_t space = 63;
        void *r = std::align(16, 32, at, space);
        std::printf("%d %d %d\n", (int)(static_cast<char *>(r) - buf), (int)space, at == r);
        std::printf("%d\n", std::align(32, 100, at, space) == nullptr);
        std::printf("%d %d\n", (int)std::uses_allocator_v<UsesA, std::allocator<int>>, (int)std::uses_allocator<int, std::allocator<int>>::value);
        std::allocator_arg_t tag = std::allocator_arg;
        (void)tag;
    }
    {
        std::hash<int> hi; std::hash<bool> hb; std::hash<long long> hl; std::hash<double> hd; std::hash<float> hf;
        enum class E { A = 4 };
        std::printf("%lu %lu %lu %lu %lu %lu\n", (unsigned long)hi(-7), (unsigned long)hb(true), (unsigned long)hl(1234567890123LL),
                    (unsigned long)hd(2.5), (unsigned long)hf(1.5f), (unsigned long)hd(-0.0));
        std::printf("%lu %lu %lu\n", (unsigned long)std::hash<E>()(E::A), (unsigned long)std::hash<char>()('x'), (unsigned long)std::hash<int *>()(nullptr));
        std::printf("%lu\n", (unsigned long)std::hash<std::nullptr_t>()(nullptr));
        std::printf("%d\n", (int)std::is_default_constructible_v<std::hash<Tricky>>);
    }
    return 0;
}
`,
    }),
    tut({
        id: "t_template_default_merge", stage: 11, status: "supported", title: "T119: Default template arguments given on an earlier declaration",
        code: c`#include <cstdio>
template <typename T> struct del { static const int v = sizeof(T); };
template <typename T, typename D = del<T>, int N = D::v + 1> class uptr;
template <typename A, typename B, int M> class uptr { public: static int size() { return M * 10 + B::v; } };
template <typename T> class uptr<T[], del<T[]>, 3> { public: static int size() { return -1; } };
template <typename T> struct del<T[]> { static const int v = 2; };
uptr<char> make();
template <typename T = int, int K = 4> int fn(int x);
template <typename U, int L> int fn(int x) { return x + L * (int)sizeof(U); }
template <typename T, typename U = T> int gn(T t);
template <typename X, typename Y> int gn(X x) { return x + (int)sizeof(Y); }
template <typename T, typename U = int> struct two;
template <typename T = char, typename U> struct two;
template <typename T, typename U> struct two { static const int v = sizeof(T) * 10 + sizeof(U); };
int main() {
    std::printf("%d %d %d\n", uptr<char>::size(), uptr<double>::size(), uptr<int[]>::size());
    std::printf("%d %d\n", fn(1), fn<double>(1));
    std::printf("%d\n", gn(2.0));
    std::printf("%d %d %d\n", two<>::v, two<double>::v, two<short, short>::v);
    return 0;
}
`,
    }),
    tut({
        id: "t_if_constexpr_namespace", stage: 11, status: "supported", title: "T120: if constexpr on a trait from another namespace",
        code: c`#include <cstdio>
#include <type_traits>
struct Has { using value_type = int; int max_size() const { return 7; } };
struct Not { using value_type = int; };
namespace help {
template <typename A, typename = void>
struct has_max : std::false_type {};
template <typename A>
struct has_max<A, std::void_t<decltype(std::declval<const A &>().max_size())>> : std::true_type {};
}
namespace lib {
template <typename A>
struct traits {
    static int max_size(const A &a) {
        if constexpr (help::has_max<A>::value) return a.max_size();
        else return 1;
    }
};
template <typename A>
struct other {
    static int size(const A &a) {
        if constexpr (help::has_max<A>::value) return a.max_size();
        else return 1;
    }
};
}
int main() {
    Has h; Not n;
    std::printf("%d %d\n", lib::other<Has>::size(h), lib::other<Not>::size(n));
    std::printf("%d %d\n", lib::traits<Has>::max_size(h), lib::traits<Not>::max_size(n));
    return 0;
}
`,
    }),
    tut({
        id: "t_if_constexpr_names", stage: 11, status: "supported", title: "T121: if constexpr on every spelling of a constant",
        code: c`#include <cstdio>
namespace help {
template <typename A> struct own { static constexpr bool value = sizeof(A) > 1; };
struct plain { static constexpr bool value = true; };
constexpr bool flag = true;
}
template <typename A> struct near { static constexpr bool value = sizeof(A) > 1; };
int main() {
    if constexpr (help::flag) std::printf("1\n");
    if constexpr (help::plain::value) std::printf("2\n");
    if constexpr (near<int>::value) std::printf("3\n");
    if constexpr (::near<int>::value) std::printf("4\n");
    if constexpr (!help::own<int>::value) std::printf("no\n");
    if constexpr ((help::own<int>::value)) std::printf("5\n");
    if constexpr (help::own<int>::value) std::printf("6\n");
    return 0;
}
`,
    }),
    tut({
        id: "t_owner_and_observer", stage: 11, status: "supported", title: "T122: Two class templates that are friends and convert to each other",
        code: c`#include <cstdio>
template <typename T> class weak;
template <typename T> class strong {
    template <typename U> friend class weak;
    int *p_;
public:
    strong() : p_(nullptr) {}
    explicit strong(int *p) : p_(p) {}
    template <typename U> explicit strong(const weak<U> &o) : p_(o.p_) { if (o.gone()) std::printf("gone "); }
    int *get() const { return p_; }
};
template <typename T> class weak {
    template <typename U> friend class strong;
    int *p_;
public:
    weak() : p_(nullptr) {}
    template <typename U> weak(const strong<U> &o) : p_(o.p_) {}
    bool gone() const { return p_ == nullptr; }
    strong<T> lock() const { return gone() ? strong<T>() : strong<T>(*this); }
};
template <typename T> class from_this {
public:
    weak<T> owner_;
    strong<T> self() { return strong<T>(owner_); }
    strong<const T> self() const { return strong<const T>(owner_); }
};
struct Self : from_this<Self> { int v = 5; strong<Self> me() { return self(); } };
struct Node { strong<Node> next; weak<Node> prev; int v = 1; };
int main() {
    int x = 7;
    strong<int> s(&x);
    weak<int> w = s;
    std::printf("%d %d\n", *w.lock().get(), w.gone());
    Self me; me.owner_ = strong<Self>(&x);
    std::printf("%d\n", *me.me().get());
    Node n; n.prev = strong<Node>(&x);
    std::printf("%d\n", *n.prev.lock().get());
    return 0;
}
`,
    }),
    tut({
        id: "t_own_class_name", stage: 11, status: "supported", title: "T123: The class name inside a class template with guides and constructor templates",
        code: c`#include <cstdio>
#include <utility>
/* The class's own name inside it means the class, not deduction. */
template <typename T> class other { public: T v; };
template <typename T> class own {
    T v_;
public:
    struct tag {};
    explicit own(T v) : v_(v) {}
    own(const own &o) : v_(o.v_) {}
    own(tag, T a, int b) : v_(a + b) {}
    own(const other<T> &o) : v_(o.v) {}
    template <typename U> own(const own<U> &o) : v_((T)o.get()) {}
    template <typename U> own &operator=(const own<U> &o) { own(o).swap(*this); return *this; }
    own &operator=(const own &o) { own(o).swap(*this); return *this; }
    void swap(own &o) { T t = v_; v_ = o.v_; o.v_ = t; }
    T get() const { return v_; }
    void say(...) { std::printf("any "); }
    template <typename U> void say(U *p) { std::printf("ptr%d ", (int)*p); }
};
template <typename T> own(other<T>) -> own<T>;
struct plain { struct tag {}; int v; plain(tag, int a) : v(a) {} };
template <typename T> own<T> build(T a, int b) {
    own<T> made(typename own<T>::tag(), a, b);
    made.say(&a);
    made.say(a);
    return made;
}
int main() {
    own<int> a(1), b(2);
    own<double> d(3.5);
    a = b;
    std::printf("%d\n", a.get());
    a = d;
    std::printf("%d\n", a.get());
    std::printf("%d\n", build(4, 5).get());
    int n = 6;
    plain q(plain::tag(), n);
    own r(other<int>{7});
    std::printf("%d %d\n", q.v, r.get());
    return 0;
}
`,
    }),
    tut({
        id: "t_overload_new_values", stage: 11, status: "supported", title: "T124: Overloads that take a converted value by reference",
        code: c`#include <cstdio>
/* Which overload takes a value that must be converted first. */
struct from { int v; from(int a) : v(a) {} };
struct pair2 { int a, b; };
struct num { operator int() const { return 9; } };
void a(const long &x) { std::printf("const& %ld\n", x); }
void a(long &&x) { x++; std::printf("&& %ld\n", x); }
void b(const from &x) { std::printf("const& %d\n", x.v); }
void b(from &&x) { std::printf("&& %d\n", x.v); }
void c(const pair2 &x) { std::printf("const& %d\n", x.a); }
void c(pair2 &&x) { std::printf("&& %d\n", x.b); }
void d(double &&x) { std::printf("%.1f\n", x); }
void e(int x) { std::printf("int %d\n", x); }
void e(from x) { std::printf("from %d\n", x.v); }
void f(const void *&&p) { std::printf("%d\n", p != nullptr); }
template <typename T> struct cell {
    T v;
    cell(T a) : v(a) {}
    cell &operator=(const cell &o) { v = o.v; std::printf("copy\n"); return *this; }
    cell &operator=(cell &&o) { v = o.v; std::printf("move\n"); return *this; }
    cell(const cell &) = default;
};
int main() {
    int i = 1; long l = 2; from g(3); num n; const int ci = 7;
    a(i); a(l); a(5L); a('c'); a(ci);
    b(i); b(g); b({4}); b(from(5));
    pair2 p{1, 2};
    c({3, 4}); c(p); c(pair2{5, 6});
    d(i); d(1.5f); d(n);
    e(i); e(g); e(n);
    f(&i);
    cell<int> z(1);
    z = 5; z = {6}; z = z;
    std::printf("%d %d\n", z.v, i);
    return 0;
}
`,
    }),
    tut({
        id: "t_base_names_derived", stage: 11, status: "supported", title: "T125: A base class template that returns types made from the derived class",
        code: c`#include <cstdio>
template <typename T> struct strong { int v; strong(int a) : v(a) {} strong(const strong &o) : v(o.v) {} };
template <typename T> struct from_this {
    strong<T> self() { return strong<T>(1); }
    strong<const T> self() const { return strong<const T>(2); }
};
struct A : from_this<A> { strong<A> me() { return self(); } };
struct B : from_this<B> { strong<B> me() { return this->self(); } };
struct C { strong<C> self() { return strong<C>(3); } strong<const C> self() const { return strong<const C>(4); }
           strong<C> me() { return self(); } strong<const C> me() const { return self(); } };
int main() {
    A a; B b; C c; const C k{};
    std::printf("%d %d %d %d\n", a.me().v, b.me().v, c.me().v, k.me().v);
    return 0;
}
`,
    }),
    tut({
        id: "t_address_operator", stage: 11, status: "supported", title: "T126: Overloaded address operator",
        code: c`#include <cstdio>
/* Overloaded unary &, next to the binary one and the built-in one. */
struct handle { int raw; int *operator&() { return &raw; } int operator&(int m) const { return raw & m; } };
struct plain { int v; int operator&(plain o) const { return v & o.v; } };
struct outer { int v; };
const char *operator&(const outer &) { return "free"; }
enum color { red = 5 };
template <typename T> struct tmpl { T v; T *operator&() { return nullptr; } };
int main() {
    handle h{6};
    *&h = 7;
    std::printf("%d %d\n", h.raw, h & 3);
    plain a{12}, b{10};
    plain *p = &a;
    std::printf("%d %d\n", p->v, a & b);
    outer o{1};
    std::printf("%s\n", &o);
    color c = red, *cp = &c;
    std::printf("%d\n", *cp);
    tmpl<int> t{3};
    std::printf("%d %d\n", &t == nullptr, __builtin_addressof(t)->v);
    return 0;
}
`,
    }),
    tut({
        id: "t_string_all_edits", stage: 11, status: "supported", title: "T127: Every way to construct, grow, append to, insert in, erase from and replace in a string",
        code: c`#include <cstdio>
#include <string>
#include <initializer_list>
#include <utility>

static void show(const char *what, const std::string &s) {
    std::printf("%s: [%s] size=%d cap=%d end=%d\n", what, s.c_str(), (int)s.size(), (int)s.capacity(), s.c_str()[s.size()]);
}

struct Named {
    const char *text;
    operator std::string_view() const { return text; }
};

static void constructors() {
    std::string a, b("plain"), c("cut here", 3), d(4, 'x'), e(b), f(b, 2), g(b, 1, 3), h{'l', 'i', 's', 't'};
    std::string i(h.begin(), h.end()), j(std::string("moved into place, long enough"));
    std::string k(std::string_view("view")), l(std::string_view("a view part"), 2, 4), m(Named{"named"});
    const char *raw = "raw range";
    std::string n(raw + 4, raw + 9), o(b.rbegin(), b.rend()), p("with\0zero", 9);
    show("a", a); show("b", b); show("c", c); show("d", d); show("e", e); show("f", f); show("g", g); show("h", h);
    show("i", i); show("j", j); show("k", k); show("l", l); show("m", m); show("n", n); show("o", o); show("p", p);
    std::string q = std::move(j);
    show("q", q);
    std::printf("moved from: %d %d\n", (int)j.size(), (int)j.capacity());
}

static void assignment() {
    std::string s, t = "the quick brown fox jumps";
    s = t; show("copy", s);
    s = "short"; show("literal", s);
    s = 'c'; show("char", s);
    s = {'a', 'b'}; show("list", s);
    s = std::string("temporary value that is long"); show("move", s);
    s = std::string_view("view"); show("view", s);
    s = Named{"named"}; show("named", s);
    s = s; show("self", s);
    s.assign(t); show("assign", s);
    s.assign(t, 4, 5); show("part", s);
    s.assign(t, 16); show("tail", s);
    s.assign("abcdef", 4); show("n", s);
    s.assign("abc"); show("c str", s);
    s.assign(3, 'z'); show("fill", s);
    s.assign(t.begin() + 4, t.begin() + 9); show("range", s);
    s.assign({'q', 'r'}); show("init", s);
    s.assign(std::string_view("abcdef"), 1, 3); show("view part", s);
    s.assign(std::string("xyz")); show("rvalue", s);
    s = "0123456789"; s.assign(s, 3, 4); show("own part", s);
    s = "0123456789"; s.assign(s.c_str() + 6); show("own tail", s);
    s = "0123456789"; s.assign(s.begin() + 1, s.begin() + 4); show("own range", s);
}

static void growth() {
    std::string s;
    int last = -1;
    for (int i = 0; i < 400; ++i) {
        s.push_back((char)('a' + i % 26));
        if ((int)s.capacity() != last) { last = (int)s.capacity(); std::printf("%d:%d ", i, last); }
    }
    std::printf("\n");
    s.shrink_to_fit(); show("shrunk", s.substr(0, 3));
    std::printf("%d\n", (int)s.capacity());
    s.resize(20); s.shrink_to_fit(); show("20", s);
    s.resize(5); s.shrink_to_fit(); show("5", s);
    s.reserve(30); show("reserve", s);
    s.reserve(4); show("reserve less", s);
    s.reserve(); show("reserve none", s);
    for (int n = 8; n < 30; ++n) std::printf("%d ", (int)std::string(n, 'a').capacity());
    std::printf("\n");
    for (int n = 8; n < 60; n += 3) { std::string r; r.reserve(n); std::printf("%d ", (int)r.capacity()); }
    std::printf("\n");
    s.resize(12, '-'); show("wider", s);
    s.resize(14); std::printf("%d %d\n", (int)s.size(), s[13]);
    s.clear(); show("clear", s);
    std::printf("%lu %d\n", (unsigned long)s.max_size(), s.empty());
}

static void appending() {
    std::string s = "ab", t = "TAIL";
    s += t; s += "cd"; s += 'e'; s += {'f', 'g'}; s += std::string_view("hi"); show("+=", s);
    s.append(t).append(t, 1, 2).append(t, 3).append("xyz", 2).append("!").append(2, '?'); show("append", s);
    s.append(t.begin(), t.end()).append({'1', '2'}).append(std::string_view("345")).append(std::string_view("abcdef"), 2, 2);
    s.append(t.rbegin(), t.rend()); show("more", s);
    s = "loop"; s += s; s += s; s.append(s, 1, 6); s.append(s.c_str() + 2, 3); show("own", s);
    s.append(s.begin(), s.end()); show("own range", s);
    s.append(0, 'x').append("", 0); show("nothing", s);
}

static void inserting() {
    std::string s = "0123456789", t = "TEXT";
    s.insert(0, t); show("front", s);
    s.insert(2, t, 1, 2); show("part", s);
    s.insert(3, t, 2); show("rest", s);
    s.insert(s.size(), "end", 2); show("end", s);
    s.insert(1, "c"); s.insert(0, 3, '*'); show("fill", s);
    auto it = s.insert(s.begin() + 2, 'I'); std::printf("%d %c\n", (int)(it - s.begin()), *it);
    it = s.insert(s.cbegin() + 1, 2, 'N'); std::printf("%d %c\n", (int)(it - s.begin()), *it);
    it = s.insert(s.end(), t.begin(), t.end()); std::printf("%d %c\n", (int)(it - s.begin()), *it);
    it = s.insert(s.begin(), {'(', ')'}); std::printf("%d %c\n", (int)(it - s.begin()), *it);
    s.insert(1, std::string_view("V")); s.insert(1, std::string_view("abcdef"), 4, 1); show("all", s);
    s = "abcdef"; s.insert(2, s); show("own", s);
    s = "abcdef"; s.insert(2, s.c_str() + 1, 4); show("own part", s);
    s = "abcdef"; s.insert(4, s, 0, 3); show("own copy", s);
}

static void erasing() {
    std::string s = "0123456789abcdef";
    s.erase(12); show("tail", s);
    s.erase(2, 3); show("middle", s);
    s.erase(0, 1); show("first", s);
    auto it = s.erase(s.begin() + 1); std::printf("%c\n", *it);
    it = s.erase(s.begin() + 1, s.begin() + 3); std::printf("%c\n", *it);
    show("left", s);
    s.erase(0); show("zero", s);
    s = "abc"; s.pop_back(); show("pop", s);
    s.erase(); show("all", s);
}

static void replacing() {
    const std::string base = "one two three four";
    std::string s, t = "REPLACEMENT";
    s = base; s.replace(4, 3, t); show("1", s);
    s = base; s.replace(4, 3, t, 2, 4); show("2", s);
    s = base; s.replace(4, 3, t, 8); show("3", s);
    s = base; s.replace(4, 3, "xyz!", 2); show("4", s);
    s = base; s.replace(4, 100, "xyz!"); show("5", s);
    s = base; s.replace(0, 0, 3, '-'); show("6", s);
    s = base; s.replace(s.begin(), s.begin() + 3, t); show("7", s);
    s = base; s.replace(s.begin(), s.begin() + 3, "abcd", 3); show("8", s);
    s = base; s.replace(s.begin(), s.begin() + 3, "abcd"); show("9", s);
    s = base; s.replace(s.begin(), s.begin() + 3, 5, '+'); show("10", s);
    s = base; s.replace(s.begin(), s.begin() + 3, t.begin(), t.begin() + 2); show("11", s);
    s = base; s.replace(s.begin(), s.begin() + 3, {'l', 'i'}); show("12", s);
    s = base; s.replace(4, 3, std::string_view("view")); show("13", s);
    s = base; s.replace(4, 3, std::string_view("a view"), 2, 3); show("14", s);
    s = base; s.replace(s.begin(), s.begin() + 1, std::string_view("V")); show("15", s);
    s = "abcdefgh"; s.replace(1, 2, s); show("own", s);
    s = "abcdefgh"; s.replace(1, 4, s.c_str() + 2, 2); show("own less", s);
    s = "abcdefgh"; s.reserve(40); s.replace(1, 2, s.c_str() + 2, 5); show("own more", s);
}

int main() {
    constructors(); assignment(); growth(); appending(); inserting(); erasing(); replacing();
    return 0;
}
`,
    }),
    tut({
        id: "t_string_all_searches", stage: 11, status: "supported", title: "T128: String searches, comparisons, custom traits, allocators, swap, hash and deduction",
        code: c`#include <cstdio>
#include <functional>
#include <iterator>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
using namespace std::string_literals;

static int sign(int n) { return n < 0 ? -1 : n > 0; }
static int at(std::string::size_type n) { return n == std::string::npos ? -1 : (int)n; }

static void searching() {
    const std::string s = "she sells sea shells by the sea shore";
    std::printf("%d %d %d %d %d %d\n", at(s.find("sea")), at(s.find("sea", 11)), at(s.find("sea", 30)), at(s.find('l')), at(s.find(std::string("sh"), 1)), at(s.find("shy", 0, 2)));
    std::printf("%d %d %d %d %d %d\n", at(s.rfind("sea")), at(s.rfind("sea", 20)), at(s.rfind("sea", 5)), at(s.rfind('l')), at(s.rfind('s', 0)), at(s.rfind("shy", 100, 2)));
    std::printf("%d %d %d %d\n", at(s.find("")), at(s.find("", 37)), at(s.find("", 38)), at(s.rfind("")));
    std::printf("%d %d %d %d\n", at(s.find_first_of("lb")), at(s.find_first_of("lb", 9)), at(s.find_first_of('y')), at(s.find_first_of("xyz", 0, 1)));
    std::printf("%d %d %d %d\n", at(s.find_last_of("lb")), at(s.find_last_of("lb", 9)), at(s.find_last_of('y')), at(s.find_last_of(std::string_view("qt"))));
    std::printf("%d %d %d %d\n", at(s.find_first_not_of("shel ")), at(s.find_first_not_of('s')), at(s.find_first_not_of("s", 8)), at(s.find_first_not_of(s)));
    std::printf("%d %d %d %d\n", at(s.find_last_not_of("shore")), at(s.find_last_not_of('e')), at(s.find_last_not_of("s", 0)), at(s.find_last_not_of(s)));
    std::printf("%d %d %d\n", at(std::string().find('a')), at(std::string().rfind("")), at(std::string().find_last_of("a")));
    std::printf("[%s] [%s] [%s] [%s]\n", s.substr(4, 5).c_str(), s.substr(32).c_str(), s.substr(37).c_str(), s.substr(30, 100).c_str());
    char part[8] = {};
    std::printf("%d ", (int)s.copy(part, 5, 4));
    std::printf("%s\n", part);
}

static void comparing() {
    std::string a = "apple", b = "apply", c = "app";
    std::printf("%d%d%d%d%d%d ", a == b, a != b, a < b, a > b, a <= b, a >= b);
    std::printf("%d%d%d%d%d%d ", a == "apple", a != "apple", a < "apple", a > "apple", a <= "apple", a >= "apple");
    std::printf("%d%d%d%d%d%d\n", "app" == a, "app" != a, "app" < a, "app" > a, "app" <= a, "app" >= a);
    std::string_view v = "apply";
    std::printf("%d%d%d%d%d\n", a == v, v == b, a < v, v > c, v != a);
    std::printf("%d %d %d %d\n", sign(a.compare(b)), sign(a.compare(c)), sign(c.compare(a)), sign(a.compare("apple")));
    std::printf("%d %d %d ", sign(a.compare(0, 3, c)), sign(a.compare(0, 3, b, 0, 3)), sign(a.compare(3, 2, "le")));
    std::printf("%d %d %d\n", sign(a.compare(3, 2, "lemon", 2)), sign(a.compare(v)), sign(a.compare(0, 4, v, 0, 4)));
    std::printf("%d %d\n", std::string("\xff") > "a", std::string("a\0b", 3) == std::string("a\0c", 3));
}

static void adding() {
    std::string a = "left", b = "right";
    std::string r[] = {a + b, a + "!", "!" + a, a + '+', '+' + a, std::string("t") + b, a + std::string("t"),
                       std::string("t") + std::string("u"), std::string("t") + "lit", "lit" + std::string("t"),
                       std::string("t") + 'c', 'c' + std::string("t"), a + " and " + b + ", " + std::to_string(3)};
    for (auto &s : r) std::printf("%s:%d ", s.c_str(), (int)s.capacity());
    std::printf("\n%s %d\n", ("zero\0inside"s).c_str(), (int)"zero\0inside"s.size());
}

static void iterating() {
    std::string s = "iterate";
    for (auto it = s.begin(); it != s.end(); ++it) *it = (char)(*it - 32);
    for (auto it = s.crbegin(); it != s.crend(); ++it) std::printf("%c", *it);
    std::string::const_iterator from = s.begin(), to = s.cend();
    std::printf(" %d %c %c %d %d\n", (int)(to - from), from[2], *(from + 3), from < to, s.begin() == from);
    std::string::iterator i = s.begin();
    i += 3; --i; std::printf("%c ", *i++); std::printf("%c ", *i--); std::printf("%c %c\n", *i, *(1 + i));
    std::printf("%d %c %c\n", (int)std::distance(s.begin(), s.end()), *std::next(s.begin(), 2), *std::prev(s.end()));
    std::printf("%c %c %c\n", s.front(), s.back(), s.at(1));
    s.front() = 'i'; s.back() = 'e'; s.data()[1] = 't'; s[2] = 'e';
    std::printf("%s\n", s.data());
    std::printf("%d %d\n", std::is_same_v<std::iterator_traits<std::string::iterator>::iterator_category, std::random_access_iterator_tag>,
                std::is_convertible_v<std::string::const_iterator, std::string::iterator>);
}

struct NoCase : std::char_traits<char> {
    static char up(char c) { return c >= 'a' && c <= 'z' ? (char)(c - 32) : c; }
    static bool eq(char a, char b) { return up(a) == up(b); }
    static bool lt(char a, char b) { return up(a) < up(b); }
    static int compare(const char *a, const char *b, std::size_t n) {
        for (; n > 0; --n, ++a, ++b) {
            if (lt(*a, *b)) return -1;
            if (lt(*b, *a)) return 1;
        }
        return 0;
    }
    static const char *find(const char *s, std::size_t n, const char &c) {
        for (; n > 0; --n, ++s) if (eq(*s, c)) return s;
        return nullptr;
    }
};

static int live = 0;
template <typename T>
struct Counting {
    using value_type = T;
    int id;
    explicit Counting(int i) : id(i) {}
    template <typename U>
    Counting(const Counting<U> &o) : id(o.id) {}
    T *allocate(std::size_t n) { live += (int)n; return static_cast<T *>(::operator new(n * sizeof(T))); }
    void deallocate(T *p, std::size_t n) { live -= (int)n; ::operator delete(p); }
    template <typename U> bool operator==(const Counting<U> &o) const { return id == o.id; }
    template <typename U> bool operator!=(const Counting<U> &o) const { return id != o.id; }
};

static void customising() {
    using Ci = std::basic_string<char, NoCase>;
    Ci a = "Mixed Case", b = "MIXED case";
    std::printf("%d %d %d %d\n", a == b, (int)a.find("cASE"), (int)a.find_first_of("e"), a < Ci("mixee"));
    using Cs = std::basic_string<char, std::char_traits<char>, Counting<char>>;
    {
        Cs s("a string that needs memory", Counting<char>(1)), t(Counting<char>(2));
        std::printf("%d %d\n", live, s.get_allocator().id);
        t = s; std::printf("%d %d\n", live, t.get_allocator().id);
        Cs u(std::move(s)); std::printf("%d %d\n", live, u.get_allocator().id);
        t = std::move(u); std::printf("%d %d %s\n", live, t.get_allocator().id, t.c_str());
        Cs v(std::move(t), Counting<char>(3)); std::printf("%d %d\n", live, v.get_allocator().id);
        v.shrink_to_fit(); v = "x"; v.shrink_to_fit(); std::printf("%d\n", live);
    }
    std::printf("%d\n", live);
}

int main() {
    searching(); comparing(); adding(); iterating(); customising();
    std::string x = "first", y = "second one, which is on the heap";
    x.swap(y); std::printf("%s|%s\n", x.c_str(), y.c_str());
    swap(x, y); std::printf("%s|%s\n", x.c_str(), y.c_str());
    std::printf("%u %u %u\n", (unsigned)std::hash<std::string>()("hash me"), (unsigned)std::hash<std::string_view>()("hash me"), (unsigned)std::hash<std::string>()(""));
    std::printf("%d %d %d\n", (int)sizeof(std::string), (int)sizeof(std::wstring), (int)sizeof(std::string_view));
    std::basic_string deduced("abc");
    std::basic_string again(y.begin(), y.end());
    std::basic_string viewed(std::string_view("v"));
    std::printf("%s %s %s\n", deduced.c_str(), again.c_str(), viewed.c_str());
    return 0;
}
`,
    }),
    tut({
        id: "t_string_wide_convert", stage: 11, status: "supported", title: "T129: Wide and Unicode strings, char_traits and number conversions",
        code: c`#include <cerrno>
#include <cfloat>
#include <climits>
#include <cstdio>
#include <functional>
#include <string>

template <typename C>
static void show(const std::basic_string<C> &s) {
    std::printf("%d/%d:", (int)s.size(), (int)s.capacity());
    for (C c : s) std::printf(" %x", (unsigned)c);
    std::printf("\n");
}

template <typename C>
static void wide(const C *text, const C *more) {
    std::basic_string<C> s = text;
    show(s);
    int last = -1;
    std::basic_string<C> grow;
    for (int i = 0; i < 100; ++i) {
        grow += text[0];
        if ((int)grow.capacity() != last) { last = (int)grow.capacity(); std::printf("%d:%d ", i, last); }
    }
    std::printf("%lu\n", (unsigned long)grow.max_size());
    s += more; s.insert(1, 2, text[1]); s.replace(0, 1, more); s.erase(2, 1);
    show(s);
    std::printf("%d %d %d\n", (int)s.find(more), (int)s.rfind(text[1]), s < std::basic_string<C>(more));
    show(s.substr(1, 2) + text);
    std::printf("%u\n", (unsigned)std::hash<std::basic_string<C>>()(s));
}

template <typename Traits>
static void traits() {
    using C = typename Traits::char_type;
    C a[8] = {};
    const C b[] = {C('a'), C('b'), C('c'), C(0)};
    std::printf("%d ", (int)Traits::length(b));
    Traits::copy(a, b, 4); Traits::move(a + 1, a, 3); Traits::assign(a[5], C('z')); Traits::assign(a + 6, 1, C('y'));
    for (int i = 0; i < 7; ++i) std::printf("%x ", (unsigned)a[i]);
    std::printf("%d %d ", Traits::compare(b, b, 3), Traits::compare(b, a, 2) > 0);
    std::printf("%d %d ", (int)(Traits::find(b, 3, C('c')) - b), Traits::find(b, 3, C('q')) == nullptr);
    std::printf("%d %d ", Traits::eq(b[0], a[0]), Traits::lt(C(-1), C(1)));
    std::printf("%d %d ", Traits::eq_int_type(Traits::eof(), Traits::to_int_type(C(-2))), Traits::not_eof(Traits::eof()) != Traits::eof());
    std::printf("%x %x\n", (unsigned)Traits::to_int_type(C(-3)), (unsigned)Traits::to_char_type(Traits::to_int_type(C('k'))));
}

int main() {
    wide(L"wide", L"MORE of it"); wide(u"utf16", u"more"); wide(U"utf32", U"more"); wide("plain", "more");
    traits<std::char_traits<char>>(); traits<std::char_traits<wchar_t>>();
    traits<std::char_traits<char16_t>>(); traits<std::char_traits<char32_t>>();

    std::printf("%s %s %s\n", std::to_string(INT_MIN).c_str(), std::to_string(UINT_MAX).c_str(), std::to_string(0).c_str());
    std::printf("%s %s %s\n", std::to_string(LLONG_MIN).c_str(), std::to_string(ULLONG_MAX).c_str(), std::to_string(LONG_MAX).c_str());
    std::printf("%s %s %s %s\n", std::to_string(-0.0).c_str(), std::to_string(1.0f / 3).c_str(), std::to_string(1e22).c_str(), std::to_string(2.0000005).c_str());
    std::printf("%s\n%d\n", std::to_string(DBL_MAX).c_str(), (int)std::to_string(-DBL_MAX).size());
    std::printf("%s %s %s\n", std::to_string('a').c_str(), std::to_string(true).c_str(), std::to_string(2.5L).c_str());
    for (const std::wstring &w : {std::to_wstring(-45), std::to_wstring(45ull), std::to_wstring(1.25)}) {
        for (wchar_t c : w) std::printf("%c", (char)c);
        std::printf("\n");
    }

    std::size_t used = 99;
    errno = 7;
    std::printf("%d ", std::stoi(" \t+12xyz", &used)); std::printf("%d ", (int)used);
    std::printf("%d ", std::stoi("0x1F", &used, 0)); std::printf("%d ", (int)used);
    std::printf("%d %d %d\n", std::stoi("-077", nullptr, 0), std::stoi("zz", nullptr, 36), errno);
    std::printf("%ld %lu %lld %llu\n", std::stol("-2147483648"), std::stoul("4294967295"), std::stoll("9223372036854775807"), std::stoull("18446744073709551615"));
    std::printf("%g ", (double)std::stof("1.5e3abc", &used)); std::printf("%d ", (int)used);
    std::printf("%g %g %g\n", std::stod("  -0x1p4"), std::stod("inf"), (double)std::stold("1e-3"));
    std::printf("%d %ld %g\n", std::stoi(L"321"), std::stol(L"-5 ", &used), std::stod(L"2.25z", &used));
    std::printf("%d\n", (int)used);

    std::streampos p = 10, q = p + std::streamoff(5);
    p += 2;
    std::printf("%d %d %d %d\n", (int)std::streamoff(p), (int)(q - p), p == q, p != q);
    return 0;
}
`,
    }),
    tut({
        id: "t_string_view_all", stage: 11, status: "supported", title: "T130: string_view members, constant evaluation and literals",
        code: c`#include <cstdio>
#include <functional>
#include <iterator>
#include <string>
#include <string_view>
#include <type_traits>
using namespace std::literals;

static int sign(int n) { return n < 0 ? -1 : n > 0; }
static int at(std::size_t n) { return n == std::string_view::npos ? -1 : (int)n; }

constexpr std::string_view text = "count the words in this text";
constexpr int words(std::string_view s) {
    int n = 0;
    bool in = false;
    for (char c : s) {
        if (c == ' ') in = false;
        else if (!in) { in = true; ++n; }
    }
    return n;
}
constexpr std::string_view file_name(std::string_view path) {
    std::size_t slash = path.rfind('/');
    return slash == std::string_view::npos ? path : path.substr(slash + 1);
}
static_assert(words(text) == 6);
static_assert(text.size() == 28 && text.length() == 28 && !text.empty());
static_assert(text.find("words") == 10 && text.find('w') == 10 && text.find("none") == std::string_view::npos);
static_assert(text.rfind("t") == 27 && text.find_first_of("xyz") == 26 && text.find_last_not_of("txe ") == 22);
static_assert(text.find_last_of("w") == 10 && text.find_first_not_of("count") == 5);
static_assert(file_name("/usr/lib/a.txt") == "a.txt");
static_assert("abc"sv < "abd"sv && "abc"sv != "ab"sv && "b"sv >= "a"sv && "abc"sv.compare("abc") == 0);
static_assert(text[1] == 'o' && text.at(2) == 'u' && text.front() == 'c' && text.back() == 't');
static_assert(*text.begin() == 'c' && *(text.end() - 1) == 't' && *text.rbegin() == 't');
static_assert(std::char_traits<char>::length("four") == 4 && std::char_traits<char>::compare("ab", "ac", 1) == 0);

struct Word {
    std::string text;
    operator std::string_view() const { return text; }
};

static void print(std::string_view s) { std::printf("[%.*s]", (int)s.size(), s.data()); }

int main() {
    std::string_view s = "view of a view", none, part("counted", 5);
    print(s); print(none); print(part); print(Word{"word"}); print(std::string("string"));
    std::printf(" %d %d\n", none.data() == nullptr, none.empty());
    std::string_view cut = s;
    cut.remove_prefix(5); print(cut);
    cut.remove_suffix(5); print(cut);
    cut.swap(part); print(cut); print(part);
    print(s.substr()); print(s.substr(5)); print(s.substr(5, 2)); print(s.substr(14)); std::printf("\n");
    char out[6] = {};
    std::printf("%d ", (int)s.copy(out, 4)); std::printf("%s ", out);
    std::printf("%d ", (int)s.copy(out, 5, 12)); std::printf("%s\n", out);

    std::printf("%d %d %d %d %d\n", at(s.find("view")), at(s.find("view", 1)), at(s.find("view", 11)), at(s.find("vix", 0, 2)), at(s.find("")));
    std::printf("%d %d %d %d %d\n", at(s.rfind("view")), at(s.rfind("view", 9)), at(s.rfind('v', 9)), at(s.rfind("fig", 20, 1)), at(s.rfind("")));
    std::printf("%d %d %d %d\n", at(s.find_first_of("fw")), at(s.find_first_of("fw", 4)), at(s.find_first_of('z')), at(s.find_first_of("zf", 0, 1)));
    std::printf("%d %d %d %d\n", at(s.find_last_of("fw")), at(s.find_last_of("fw", 9)), at(s.find_last_of('o')), at(s.find_last_of("")));
    std::printf("%d %d %d %d\n", at(s.find_first_not_of("view")), at(s.find_first_not_of(' ', 4)), at(s.find_first_not_of("v")), at(s.find_first_not_of("")));
    std::printf("%d %d %d %d\n", at(s.find_last_not_of("view")), at(s.find_last_not_of(' ', 9)), at(s.find_last_not_of("w")), at(none.find_last_not_of("")));
    std::printf("%d %d %d %d\n", at(none.find("")), at(none.find("a")), at(none.rfind("")), at(none.find('a')));

    std::printf("%d %d %d %d\n", sign(s.compare("view")), sign(s.compare(0, 4, "view")), sign(s.compare(0, 4, s, 10, 4)), sign(s.compare(0, 2, "vier", 2)));
    std::string owned = "view";
    std::printf("%d%d%d%d%d%d ", s == owned, owned != s, s > owned, owned < s, s <= "view", "view" >= s);
    std::printf("%d%d%d\n", Word{"view"} == part, s == s, "\xff"sv > "a"sv);

    for (auto it = s.crbegin(); it != s.crend(); ++it) std::printf("%c", *it);
    std::printf(" %d\n", (int)std::distance(s.begin(), s.end()));
    std::printf("%d %d\n", std::is_trivially_copyable_v<std::string_view>, (int)(s.max_size() > 1000));
    std::printf("%d %d %d %d\n", (int)L"wide"sv.size(), (int)u"sixteen"sv.size(), (int)U"thirty-two"sv.size(), (int)"in\0side"sv.size());
    std::printf("%d\n", std::hash<std::string_view>()("same") == std::hash<std::string>()("same"));
    std::basic_string_view deduced("deduced");
    std::wstring_view w = L"abc";
    print(deduced); std::printf(" %d %d\n", (int)w.find(L'c'), w < L"abd");
    std::string made(s.substr(0, 4)); made += part; made.append(s, 4, 3); std::printf("%s\n", made.c_str());
    return 0;
}
`,
    }),
    tut({
        id: "t_user_literals", stage: 11, status: "supported", title: "T131: User-defined literals of every form",
        code: c`#include <cstddef>
#include <cstdio>
#include <cstring>

struct Metres { long double n; };
constexpr Metres operator""_m(long double v) { return Metres{v}; }
constexpr Metres operator""_m(unsigned long long v) { return Metres{static_cast<long double>(v)}; }
constexpr Metres operator""_km(long double v) { return Metres{v * 1000}; }
constexpr Metres operator+(Metres a, Metres b) { return Metres{a.n + b.n}; }

constexpr unsigned long long operator""_b(const char *digits) {
    unsigned long long v = 0;
    for (; *digits; ++digits) if (*digits != '\'') v = v * 2 + (*digits - '0');
    return v;
}
template <char... C>
constexpr int operator""_count() { return sizeof...(C); }
template <char... C>
constexpr int operator"" _sum() { return (0 + ... + (C - '0')); }

struct Text { const char *s; std::size_t n; };
Text operator""_t(const char *s, std::size_t n) { return Text{s, n}; }
int operator""_t(char c) { return c + 1000; }
std::size_t operator""_t(const wchar_t *, std::size_t n) { return n + 100; }
std::size_t operator""_t(const char16_t *, std::size_t n) { return n + 200; }
std::size_t operator""_t(const char32_t *, std::size_t n) { return n + 300; }

namespace units {
inline namespace literals {
constexpr int operator""s(unsigned long long v) { return (int)v; }
constexpr int operator""min(unsigned long long v) { return (int)v * 60; }
constexpr double operator""if(long double v) { return (double)v / 2; }
constexpr int operator""_e(unsigned long long v) { return (int)v + 1; }
}
}
namespace other { constexpr int operator""_o(unsigned long long v) { return -(int)v; } }

struct Holder {
    int v;
    friend Holder operator""_holder(unsigned long long v) { return Holder{(int)v}; }
};
Holder operator""_holder(unsigned long long v);

#define DISTANCE 5_m
#define SHOW(x) std::printf("%s = %d\n", #x, (int)(x))

int main() {
    constexpr Metres d = 1.5_km + 20_m + 0.5_m;
    static_assert((int)d.n == 1520, "constant");
    std::printf("%.1f %.1f\n", (double)d.n, (double)(DISTANCE).n);
    static_assert(1011_b == 11, "raw");
    std::printf("%llu %llu\n", 1011_b, 1'0000_b);
    std::printf("%d %d %d\n", 12345_count, 0x1F_count, 1.5e3_count);
    std::printf("%d\n", 12345_sum);
    Text t = "hello"_t;
    std::printf("%s %d %d\n", t.s, (int)t.n, (int)"in\0side"_t.n);
    Text joined = "one " "two "_t "three";
    std::printf("%s %d\n", joined.s, (int)joined.n);
    Text raw = R"(a\n"b")"_t;
    std::printf("%s %d\n", raw.s, (int)raw.n);
    std::printf("%d %d %d %d\n", 'a'_t, (int)L"wide"_t, (int)u"sixteen"_t, (int)U"x"_t);
    {
        using namespace units;
        std::printf("%d %d %.2f %d\n", 30s, 2min, 3.0if, 7_e);
        SHOW(2min + 5s);
    }
    {
        using units::operator""min;
        using namespace units::literals;
        std::printf("%d %d\n", 3min, 0x10s);
    }
    using other::operator""_o;
    std::printf("%d %d\n", 5_o, operator""_o(6));
    std::printf("%d\n", (9_holder).v);
    Metres (*fn)(long double) = operator""_km;
    std::printf("%.0f\n", (double)fn(2).n);
    std::printf("%llu %lu %ld %u %.1f %.1f\n", 1ull, 2uL, 3l, 4U, 1.5f, (double)2.5L);
    std::printf("%.2f %.2f %d\n", 0x1.8p1f, (double)0x1.fp0, 0xAF);
    return 0;
}
`,
    }),
    tut({
        id: "t_nested_class_names", stage: 11, status: "supported", title: "T132: Names of the enclosing class used in a nested class",
        code: c`#include <cstdio>
template <typename C>
class Box {
    struct Big { unsigned a, b; C *p; };
    static constexpr unsigned room = (sizeof(Big) - 1) / sizeof(C);
    struct Small { unsigned char n; C data[room]; };
    union { Big big; Small small; };
public:
    enum { twice = room * 2 };
    struct Other { C more[twice + 1]; static int size() { return room; } };
    Box() { small.n = room; }
    int n() const { return small.n; }
};
struct Plain {
    static constexpr int k = 3;
    struct In { int a[k]; int get() { return k; } };
};
int main() {
    Box<char> a;
    Box<short> b;
    std::printf("%d %d %d %d\n", a.n(), b.n(), (int)sizeof(a), (int)sizeof(b));
    std::printf("%d %d\n", (int)sizeof(Box<short>::Other), Box<char>::Other::size());
    std::printf("%d %d\n", (int)sizeof(Plain::In), Plain::In().get());
    return 0;
}
`,
    }),
    tut({
        id: "t_constexpr_return_call", stage: 11, status: "supported", title: "T133: constexpr functions that return the result of another call",
        code: c`#include <cstdio>
struct B { int n; constexpr B(int v) : n(v) {} constexpr int get() const { return n; } };
constexpr int p(const B *v) { return v->n; }
constexpr int b1(B v) { return p(&v); }
constexpr int b2(B v) { return v.get(); }
constexpr int b3(B v) { const B &r = v; return r.get(); }
constexpr int b4(const B v) { return v.get(); }
constexpr int b5(int n) { B v(n); return v.get(); }
constexpr int b6(const B &v) { return v.get(); }
constexpr int b7(B v) { int r = v.get(); return r; }
static_assert(b1(B(1)) == 1, "b1");
static_assert(b2(B(1)) == 1, "b2");
static_assert(b3(B(1)) == 1, "b3");
static_assert(b4(B(1)) == 1, "b4");
static_assert(b5(1) == 1, "b5");
static_assert(b6(B(1)) == 1, "b6");
static_assert(b7(B(1)) == 1, "b7");
int main() { std::printf("ok\n"); return 0; }
`,
    }),
    tut({
        id: "t_template_default_use", stage: 11, status: "supported", title: "T134: Default arguments in templates that are only valid where used, and braces after +=",
        code: c`#include <cstdio>
#include <initializer_list>

struct NoDefault { int v; explicit NoDefault(int n) : v(n) {} };

template <typename T>
struct Holder {
    static constexpr int factor = 3;
    static int next() { static int n = 10; return n++; }
    T item;
    Holder(const T &t = T()) : item(t) {}
    int scaled(int n = factor * 2) const { return n; }
    int counted(int n = next()) const { return n; }
    template <typename U> int both(U u, T t = T(), int n = sizeof(U)) { return (int)u + n; }
    struct Inner { int get(int k = factor + 1) { return k + next(); } };
};
template <typename T>
int size_or(int n, const T &t = T()) { return n; }
template <typename T>
int pick(T v, int n = T::missing) { return n; }

struct Bag {
    int total = 0;
    Bag &operator+=(std::initializer_list<int> l) { for (int i : l) total += i; return *this; }
    Bag &operator-=(NoDefault n) { total -= n.v; return *this; }
};
struct Pair { int a, b; };
struct Move { int x = 0, y = 0; Move &operator+=(Pair p) { x += p.a; y += p.b; return *this; } };

int main() {
    Holder<NoDefault> h(NoDefault(4));
    std::printf("%d %d %d %d\n", h.item.v, h.scaled(), h.counted(), h.counted());
    Holder<int> i;
    std::printf("%d %d %d %d\n", i.item, i.scaled(1), i.both('a'), i.both(2.5, 1));
    std::printf("%d %d\n", Holder<int>::Inner().get(), Holder<int>::Inner().get(0));
    std::printf("%d %d\n", size_or(3, NoDefault(1)), pick(5, 6));
    Bag b;
    b += {1, 2, 3};
    (b += {10}) += {20, 30};
    int n = 5;
    n += {4};
    n *= {2};
    Move m;
    m += {3, 4};
    m += {1};
    std::printf("%d %d %d %d\n", b.total, n, m.x, m.y);
    return 0;
}
`,
    }),
    tut({
        id: "t_vector_all", stage: 11, status: "supported", title: "T135: Every vector constructor, member, comparison and guide, with the capacity after each change",
        code: c`#include <cstdio>
#include <iterator>
#include <string>
#include <type_traits>
#include <vector>

template <typename V>
static void show(const char *what, const V &v) {
    std::printf("%-10s %d/%d:", what, (int)v.size(), (int)v.capacity());
    for (const auto &x : v) std::printf(" %d", (int)x);
    std::printf("\n");
}

static void constructing() {
    std::vector<int> none, zeros(3), sevens(4, 7), list{1, 2, 3, 4, 5};
    const int raw[] = {9, 8, 7};
    const char text[] = "ab";
    std::vector<int> range(raw, raw + 3), back(list.rbegin(), list.rend()), copy(list);
    std::vector<int> moved(std::move(copy));
    show("none", none); show("zeros", zeros); show("sevens", sevens); show("list", list);
    show("range", range); show("back", back); show("moved", moved); show("copy", copy);
    std::vector<int> two{4, 7}, braces = {}, from_text(std::begin(text), std::end(text));
    show("two", two); show("braces", braces); show("text", from_text);
    std::vector deduced{1.5, 2.5};
    std::vector from_range(list.begin() + 1, list.end());
    static_assert(std::is_same<decltype(deduced), std::vector<double>>::value, "list");
    static_assert(std::is_same<decltype(from_range), std::vector<int>>::value, "range");
    show("deduced", deduced); show("fromrange", from_range);
    std::printf("%d %d\n", (int)sizeof(std::vector<char>), none.data() == nullptr);
}

static void growing() {
    std::vector<int> v;
    std::size_t last = 1000;
    for (int i = 0; i < 100; ++i) {
        if (v.capacity() != last) std::printf("%d ", (int)(last = v.capacity()));
        v.push_back(i);
    }
    std::printf("\n");
    v.resize(5); show("resize", v);
    v.shrink_to_fit(); show("shrink", v);
    v.resize(7); v.resize(9, -1); show("grow", v);
    v.reserve(6); v.reserve(33); show("reserve", v);
    v.clear(); show("clear", v);
    v.shrink_to_fit(); show("free", v);
    v.insert(v.end(), 3, 5); v.insert(v.begin(), {1, 2}); show("insert", v);
    std::printf("%d\n", v.max_size() > 1000000);
}

static void changing() {
    std::vector<int> v{0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
    std::vector<int>::iterator at = v.insert(v.begin() + 2, 20);
    std::printf("%d %d\n", (int)(at - v.begin()), *at);
    at = v.insert(v.cbegin() + 5, 2, 30); show("insert", v);
    std::printf("%d\n", (int)(at - v.begin()));
    at = v.insert(v.end(), v[1]); std::printf("%d\n", *at);
    const int more[] = {71, 72, 73, 74};
    at = v.insert(v.begin() + 1, more, more + 4); show("range", v);
    at = v.erase(v.begin()); std::printf("%d\n", *at);
    at = v.erase(v.begin() + 1, v.begin() + 4); show("erase", v);
    at = v.erase(v.end() - 1); std::printf("%d\n", at == v.end());
    v.erase(v.begin(), v.begin()); v.pop_back(); show("erased", v);
    v.insert(v.begin() + 1, v.back()); v.insert(v.begin() + 1, 3, v[2]); show("own", v);
    v.insert(v.begin(), 0, 5); v.insert(v.begin(), more, more); show("nothing", v);
    v.assign(3, 6); show("assign", v);
    v.assign({5, 4, 3, 2}); show("assign", v);
    v.assign(more, more + 2); show("assign", v);
    v = {1, 2, 3}; show("equals", v);
    std::printf("%d %d\n", v.emplace_back(4), *v.emplace(v.begin() + 1, 9)); show("emplace", v);
    std::vector<int> other(2, 1);
    v.swap(other); show("swap", v); swap(v, other); show("swap", v);
    other = v; show("copy", other);
    other = std::move(v); show("move", other); show("from", v);
    other.assign(40, 1); std::printf("%d\n", (int)other.capacity());
}

static void reading() {
    std::vector<int> v{3, 1, 4, 1, 5};
    const std::vector<int> &c = v;
    std::printf("%d %d %d %d %d %d\n", v[2], c[2], v.at(0), c.at(4), v.front(), c.back());
    v.front() = 30; v.back() = 50; v[1] = 10; v.at(2) = 40; *(v.data() + 3) = 20;
    for (auto it = v.crbegin(); it != v.crend(); ++it) std::printf("%d ", *it);
    for (std::vector<int>::const_iterator it = v.begin(); it != v.end(); it++) std::printf("%d ", *it);
    std::printf("%d %d\n", v.empty(), std::vector<int>().empty());
    auto i = v.begin(), j = i + 3;
    std::printf("%d %d %d %d %d %d\n", (int)(j - i), i < j, i >= j, i[1], *(2 + i), *--j);
    std::vector<std::string> words{"one", "two"};
    std::printf("%d %s\n", (int)words.begin()->size(), (words.end() - 1)->c_str());
    std::vector<int> a{1, 2, 3}, b{1, 2, 4}, shorter{1, 2};
    std::printf("%d %d %d %d %d %d %d\n", a == b, a != b, a < b, a > b, shorter < a, a <= a, shorter >= a);
    static_assert(std::is_same<std::vector<int>::value_type, int>::value &&
                  std::is_same<std::vector<int>::size_type, std::size_t>::value &&
                  std::is_same<std::vector<int>::pointer, int *>::value &&
                  std::is_same<decltype(v.cbegin()), std::vector<int>::const_iterator>::value, "types");
}

int main() {
    constructing();
    growing();
    changing();
    reading();
    return 0;
}
`,
    }),
    tut({
        id: "t_vector_operation_order", stage: 11, status: "supported", title: "T136: Copies, moves and destructors made by each vector operation",
        code: c`#include <cstdio>
#include <utility>
#include <vector>

/* Prints every copy, move and destruction, so that the order of the work is visible. */
struct Loud {
    int n;
    Loud() : n(0) { std::printf("+%d ", n); }
    Loud(int v) : n(v) { std::printf("+%d ", n); }
    Loud(int a, int b) : n(a * 10 + b) { std::printf("+%d ", n); }
    Loud(const Loud &o) : n(o.n) { std::printf("c%d ", n); }
    Loud(Loud &&o) noexcept : n(o.n) { std::printf("m%d ", n); o.n = -1; }
    Loud &operator=(const Loud &o) { n = o.n; std::printf("C%d ", n); return *this; }
    Loud &operator=(Loud &&o) noexcept { n = o.n; o.n = -2; std::printf("M%d ", n); return *this; }
    ~Loud() { std::printf("~%d ", n); }
};

static void line(const char *what, const std::vector<Loud> &v) {
    std::printf("| %s %d/%d:", what, (int)v.size(), (int)v.capacity());
    for (const Loud &x : v) std::printf(" %d", x.n);
    std::printf("\n");
}

int main() {
    {
        std::vector<Loud> v;
        v.push_back(Loud(1)); line("push", v);
        const Loud two(2);
        v.push_back(two); line("push copy", v);
        v.emplace_back(3); v.emplace_back(4, 5); line("emplace", v);
        v.push_back(v[0]); line("push own", v);
        v.insert(v.begin() + 1, two); line("insert", v);
        v.insert(v.begin() + 1, Loud(9)); line("insert moved", v);
        v.emplace(v.begin(), 8, 8); line("emplace front", v);
        v.insert(v.begin() + 2, v[4]); line("insert full", v);
        v.insert(v.begin() + 3, 2, v[3]); line("insert two", v);
        v.insert(v.end() - 1, 3, two); line("insert three", v);
        v.erase(v.begin() + 1); line("erase", v);
        v.erase(v.begin() + 2, v.begin() + 5); line("erase range", v);
        v.pop_back(); line("pop", v);
        v.resize(4); line("smaller", v);
        v.resize(6); line("larger", v);
        v.resize(7, two); line("larger copy", v);
        v.shrink_to_fit(); line("shrink", v);
        v.reserve(9); line("reserve", v);
        std::vector<Loud> w(v); line("copy", w);
        w.pop_back();
        w = v; line("copy assign", w);
        v.resize(2);
        w = v; line("smaller assign", w);
        w = std::move(v); line("move assign", w);
        v = {1, 2}; line("list", v);
        const Loud raw[] = {5, 6, 7};
        v.insert(v.begin() + 1, raw, raw + 3); line("insert range", v);
        v.reserve(12); v.insert(v.begin() + 1, raw, raw + 3); line("insert range room", v);
        v.insert(v.end() - 1, raw, raw + 3); line("insert near end", v);
        v.assign(raw, raw + 2); line("assign", v);
        v.assign(4, two); line("assign n", v);
        v.clear(); line("clear", v);
        std::vector<Loud> three(3); line("three", three);
    }
    std::printf("\n");
    return 0;
}
`,
    }),
    tut({
        id: "t_vector_allocators", stage: 11, status: "supported", title: "T137: Vectors with allocators, input iterators and class elements",
        code: c`#include <cstdio>
#include <iterator>
#include <memory>
#include <string>
#include <utility>
#include <vector>

static int live = 0;

template <typename T, bool Follow>
struct Counting {
    using value_type = T;
    using propagate_on_container_copy_assignment = std::integral_constant<bool, Follow>;
    using propagate_on_container_move_assignment = std::integral_constant<bool, Follow>;
    using propagate_on_container_swap = std::integral_constant<bool, Follow>;
    template <typename U> struct rebind { using other = Counting<U, Follow>; };
    int id;
    explicit Counting(int i) : id(i) {}
    template <typename U> Counting(const Counting<U, Follow> &o) : id(o.id) {}
    T *allocate(std::size_t n) { live += (int)n; return static_cast<T *>(::operator new(n * sizeof(T))); }
    void deallocate(T *p, std::size_t n) { live -= (int)n; ::operator delete(p); }
    template <typename U> bool operator==(const Counting<U, Follow> &o) const { return id == o.id; }
    template <typename U> bool operator!=(const Counting<U, Follow> &o) const { return id != o.id; }
};

template <bool Follow>
static void allocators() {
    using A = Counting<int, Follow>;
    using V = std::vector<int, A>;
    {
        V a({1, 2, 3}, A(1)), b(A(2)), c(a, A(3)), d(5, 9, A(1));
        b = a;
        std::printf("%d %d %d ", b.get_allocator().id, (int)b.size(), (int)b.capacity());
        b = std::move(a);
        std::printf("%d %d %d ", b.get_allocator().id, (int)b.size(), (int)a.size());
        V moved(std::move(c), A(4)), same(std::move(d), A(1));
        std::printf("%d %d %d %d ", (int)moved.size(), moved.get_allocator().id, (int)same.size(), (int)d.size());
        if (Follow) { moved.swap(same); std::printf("%d ", moved.get_allocator().id); }
        std::printf("%d\n", live);
    }
    std::printf("%d\n", live);
}

/* Reads numbers once, so that their count is not known before. */
struct Numbers {
    using iterator_category = std::input_iterator_tag;
    using value_type = int;
    using difference_type = std::ptrdiff_t;
    using pointer = const int *;
    using reference = int;
    int at;
    int operator*() const { return at * at; }
    Numbers &operator++() { ++at; return *this; }
    Numbers operator++(int) { Numbers old = *this; ++at; return old; }
    bool operator==(const Numbers &o) const { return at == o.at; }
    bool operator!=(const Numbers &o) const { return at != o.at; }
};

template <typename V>
static void show(const V &v) {
    std::printf("%d/%d:", (int)v.size(), (int)v.capacity());
    for (int x : v) std::printf(" %d", x);
    std::printf("\n");
}

struct Shape {
    virtual ~Shape() { std::printf("gone "); }
    virtual int area() const = 0;
};
struct Square : Shape {
    int side;
    Square(int s) : side(s) {}
    int area() const override { return side * side; }
};

struct alignas(16) Wide { double a, b; };
struct Tree { int value; std::vector<Tree> children; };
static int sum(const Tree &t) {
    int s = t.value;
    for (const Tree &c : t.children) s += sum(c);
    return s;
}

int main() {
    allocators<false>();
    allocators<true>();

    std::vector<int> v(Numbers{0}, Numbers{6});
    show(v);
    v.insert(v.begin() + 1, Numbers{7}, Numbers{10}); show(v);
    v.insert(v.begin() + 2, Numbers{10}, Numbers{12}); show(v);
    v.assign(Numbers{1}, Numbers{4}); show(v);

    std::vector<std::string> words;
    for (int i = 0; i < 6; ++i) words.push_back(std::string(i * 4, (char)('a' + i)));
    words.insert(words.begin() + 2, "inserted in the middle");
    words.erase(words.begin());
    words.emplace_back("end", 2);
    for (const std::string &w : words) std::printf("[%s]", w.c_str());
    std::printf("\n");

    std::vector<std::unique_ptr<Shape>> shapes;
    shapes.push_back(std::make_unique<Square>(2));
    shapes.emplace_back(new Square(3));
    shapes.insert(shapes.begin(), std::make_unique<Square>(4));
    for (const auto &s : shapes) std::printf("%d ", s->area());
    shapes.erase(shapes.begin() + 1);
    shapes.clear();
    std::printf("\n");

    std::vector<std::vector<int>> grid(3, std::vector<int>(4, 1));
    grid[1][2] = 7;
    grid.push_back({1, 2, 3});
    grid.resize(5);
    int total = 0;
    for (const auto &row : grid) for (int x : row) total += x;
    std::printf("%d %d %d\n", total, (int)grid[3].size(), grid == std::vector<std::vector<int>>(grid));

    std::vector<Wide> wide(3, Wide{1, 2});
    std::printf("%d %d\n", (int)(reinterpret_cast<std::size_t>(wide.data()) % 16), (int)wide[2].b);

    Tree t{1, {{2, {}}, {3, {{4, {}}, {5, {}}}}}};
    t.children.push_back(t);
    std::printf("%d %d\n", sum(t), (int)t.children.size());

    std::vector<std::pair<int, const char *>> pairs;
    pairs.emplace_back(1, "one");
    pairs.push_back({2, "two"});
    for (const auto &[n, name] : pairs) std::printf("%d=%s ", n, name);
    std::printf("\n");
    return 0;
}
`,
    }),
    tut({
        id: "t_vector_bool_all", stage: 11, status: "supported", title: "T138: Every vector<bool> member, with bit references and iterators",
        code: c`#include <cstdio>
#include <functional>
#include <type_traits>
#include <vector>

using Bits = std::vector<bool>;

static void show(const char *what, const Bits &v) {
    std::printf("%-8s %d/%d:", what, (int)v.size(), (int)v.capacity());
    for (bool b : v) std::printf("%d", b);
    std::printf("\n");
}

int main() {
    Bits none, zeros(5), ones(35, true), list{true, false, true, true};
    show("none", none); show("zeros", zeros); show("ones", ones); show("list", list);
    Bits copy(list), moved(std::move(copy)), range(list.begin() + 1, list.end());
    show("moved", moved); show("copy", copy); show("range", range);
    std::printf("%d\n", (int)sizeof(Bits));

    Bits v;
    std::size_t last = 1000;
    for (int i = 0; i < 300; ++i) {
        if (v.capacity() != last) std::printf("%d ", (int)(last = v.capacity()));
        v.push_back(i % 3 == 0);
    }
    int set = 0;
    for (std::size_t i = 0; i < v.size(); ++i) set += v[i];
    std::printf("%d\n", set);
    v.resize(10); show("resize", v);
    v.resize(14, true); show("resize", v);
    v.shrink_to_fit(); show("shrink", v);

    Bits::reference r = v[1];
    r = true;
    v[2] = v[0];
    v[3].flip();
    bool b = v[4];
    b = !b;
    std::printf("%d %d %d\n", b, (bool)~v[0], v.at(5) == v.front());
    Bits::swap(v[6], v[7]);
    v.back() = false;
    show("set", v);
    v.flip(); show("flip", v);

    Bits::iterator at = v.insert(v.begin() + 3, true);
    std::printf("%d\n", (int)(at - v.begin()));
    v.insert(v.begin() + 1, 4, false); show("insert", v);
    v.insert(v.end(), list.begin(), list.end()); show("insert", v);
    v.insert(v.begin() + 5, {true, false}); show("insert", v);
    v.insert(v.begin() + 7, 40, true); show("insert", v);
    at = v.erase(v.begin()); std::printf("%d\n", (int)*at);
    v.erase(v.begin() + 5, v.end() - 9); show("erase", v);
    v.pop_back(); v.emplace_back(true); *v.emplace(v.begin(), true) = false; show("emplace", v);
    v.assign(6, true); show("assign", v);
    v.assign({false, true}); show("assign", v);
    v = ones; show("copy", v);
    v = {true, true, false}; show("list", v);
    v.swap(list); show("swap", v);

    for (auto it = v.rbegin(); it != v.rend(); ++it) std::printf("%d", (int)*it);
    auto i = v.begin(), j = v.end();
    std::printf(" %d %d %d %d\n", (int)(j - i), i < j, (int)i[2], (int)*(i + 1));
    for (auto x : v) x = false;
    show("cleared", v);
    const Bits &c = ones;
    std::printf("%d %d %d %d\n", (int)c[3], (int)c.front(), (int)c.back(), (int)c.at(34));
    std::printf("%d %d %d %d\n", ones == Bits(35, true), ones != zeros, zeros < ones, Bits{true} > Bits{false, true});
    std::printf("%d %d\n", std::hash<Bits>()(ones) == std::hash<Bits>()(Bits(35, true)), (int)std::hash<Bits>()(Bits{true, false, true}));
    v.clear(); std::printf("%d %d\n", v.empty(), (int)v.capacity());
    static_assert(!std::is_same<Bits::reference, bool &>::value, "a bit has no address");
    static_assert(std::is_same<Bits::value_type, bool>::value, "value");
    return 0;
}
`,
    }),
    tut({
        id: "t_array_all", stage: 11, status: "supported", title: "T139: Every array member, empty arrays, tuple access and constant evaluation",
        code: c`#include <array>
#include <cstdio>
#include <string>
#include <type_traits>
#include <utility>

constexpr std::array<int, 4> squares{0, 1, 4, 9};
static_assert(squares[2] == 4 && squares.at(3) == 9 && squares.size() == 4 && !squares.empty(), "elements");
static_assert(squares.front() == 0 && squares.back() == 9 && *(squares.begin() + 1) == 1, "ends");
static_assert(std::get<3>(squares) == 9 && std::tuple_size<decltype(squares)>::value == 4, "tuple");
static_assert(std::is_same<std::tuple_element_t<1, std::array<char, 2>>, char>::value, "element");

constexpr int total() {
    std::array<int, 5> a{};
    int s = 0;
    for (int i = 0; i < 5; ++i) a[i] = i * i;
    for (int x : a) s += x;
    return s;
}
static_assert(total() == 30, "loop");

constexpr std::array<std::array<int, 2>, 2> table{{{{1, 2}}, {{3, 4}}}};
static_assert(table[1][0] == 3, "nested");

struct Point { int x, y; };

template <typename T, std::size_t N>
static void show(const std::array<T, N> &a) {
    for (const T &x : a) std::printf("%d ", (int)x);
    std::printf("(%d)\n", (int)a.size());
}

int main() {
    std::array<int, 5> a = {1, 2, 3}, b = a;
    show(a);
    a.fill(7); a[0] = 1; a.back() = 9; a.data()[1] = 5; show(a);
    a.swap(b); show(a); std::swap(a, b); show(a); swap(a, b);
    std::printf("%d %d %d %d %d %d\n", a == b, a != b, a < b, a > b, a <= a, a >= b);
    for (auto it = b.rbegin(); it != b.rend(); ++it) std::printf("%d ", *it);
    for (auto it = b.cbegin(); it != b.cend(); ++it) std::printf("%d ", *it);
    std::printf("\n");

    std::array deduced{1.5, 2.5, 3.5};
    static_assert(std::is_same<decltype(deduced), std::array<double, 3>>::value, "deduced");
    auto [x, y, z] = deduced;
    std::printf("%.1f %.1f %.1f\n", x, y, z);
    auto &[p, q] = *new std::array<int, 2>{3, 4};
    p = 30; std::printf("%d %d\n", p, q);

    std::array<std::string, 3> words{"one", "two"};
    words[2] = "three"; std::get<0>(words) += "!";
    std::string taken = std::get<1>(std::move(words));
    for (const std::string &w : words) std::printf("[%s]", w.c_str());
    std::printf("%s\n", taken.c_str());

    std::array<Point, 2> points{{{1, 2}, {3, 4}}};
    std::printf("%d %d\n", points[1].x, points[0].y);
    std::array<int, 0> empty;
    std::array<int, 0> other{};
    std::printf("%d %d %d %d\n", empty.empty(), (int)empty.size(), empty.begin() == empty.end(), empty == other);
    for (int n : empty) std::printf("%d", n);
    std::array<std::array<int, 3>, 2> grid{};
    grid[1][2] = 5;
    std::printf("%d %d %d\n", grid[1][2], (int)sizeof(grid), (int)grid.max_size());
    static_assert(std::is_trivially_copyable<std::array<int, 3>>::value && std::is_aggregate<std::array<int, 3>>::value, "plain");
    return 0;
}
`,
    }),
    tut({
        id: "t_span_all", stage: 11, status: "supported", std: "c++20", title: "T140: Every span member, conversion and guide",
        code: c`#include <array>
#include <cstdio>
#include <span>
#include <string>
#include <type_traits>
#include <vector>

static int sum(std::span<const int> s) {
    int t = 0;
    for (int x : s) t += x;
    return t;
}
static void twice(std::span<int> s) { for (int &x : s) x *= 2; }
static int three(std::span<const int, 3> s) { return s[0] * 100 + s[1] * 10 + s[2]; }
template <typename T, std::size_t N>
static void about(const char *what, std::span<T, N> s) {
    std::printf("%s %d %d %d %d\n", what, N == std::dynamic_extent ? -1 : (int)N, (int)s.size(), (int)s.size_bytes(), (int)sizeof(s));
}

constexpr int numbers[] = {1, 2, 3, 4, 5};
constexpr std::span<const int> all(numbers);
static_assert(all.size() == 5 && all[4] == 5 && all.subspan(1, 2).back() == 3 && all.first(2).size() == 2);
static_assert(std::span<const int, 5>(numbers).last<2>().front() == 4);

int main() {
    int raw[] = {1, 2, 3, 4};
    std::vector<int> v{5, 6, 7};
    const std::vector<int> cv{8, 9};
    std::array<int, 3> a{1, 2, 3};
    const std::array<int, 3> ca{4, 5, 6};
    std::printf("%d %d %d %d %d\n", sum(raw), sum(v), sum(cv), sum(a), sum(ca));
    std::printf("%d %d %d\n", sum({raw, 2}), sum({raw + 1, raw + 4}), sum(std::span(v).subspan(1)));
    twice(raw); twice(v); twice(a); twice({v.data(), 1});
    std::printf("%d %d %d %d\n", sum(raw), sum(v), sum(a), v[0]);
    std::printf("%d %d\n", three(a), three(std::span<int, 4>(raw).first<3>()));

    about("raw", std::span(raw)); about("vector", std::span(v)); about("array", std::span(ca));
    about("bytes", std::as_bytes(std::span(raw))); about("fixed", std::span(raw).subspan<1>());
    about("part", std::span(v).subspan<1, 2>()); about("none", std::span<int>());
    std::as_writable_bytes(std::span(raw))[0] = std::byte{9};
    std::printf("%d\n", raw[0]);

    std::span<int> s = raw;
    std::span<const int> c = s;
    s.front() = 100; s.back() = 400; s[1] = 200;
    for (auto it = c.rbegin(); it != c.rend(); ++it) std::printf("%d ", *it);
    std::printf("%d %d %d\n", (int)(c.end() - c.begin()), c.data() == raw, std::span<int, 0>().empty());
    s = s.last(2);
    std::printf("%d %d %d\n", (int)s.size(), s[0], (int)s.last(0).size());
    std::string text = "span of text";
    std::span<char> letters(text);
    letters[0] = 'S';
    std::printf("%s %d\n", text.c_str(), (int)letters.size());
    static_assert(std::is_same<decltype(std::span(ca)), std::span<const int, 3>>::value);
    static_assert(std::is_same<decltype(std::span(cv)), std::span<const int>>::value);
    static_assert(!std::is_convertible<std::span<const int>, std::span<int>>::value);
    static_assert(!std::is_convertible<std::vector<long>, std::span<int>>::value);
    static_assert(std::is_trivially_copyable<std::span<int>>::value);
    return 0;
}
`,
    }),
    tut({
        id: "t_string_literal_array_ref", stage: 11, status: "supported", title: "T141: String literals passed to references to arrays",
        code: c`#include <cstdio>
template <typename T, unsigned long N>
constexpr const T *first(T (&a)[N]) { return a; }
int main() {
    std::printf("%s\n", first("ab"));
    return 0;
}
`,
    }),
    tut({
        id: "t_list_ctor_deduction", stage: 11, status: "supported", title: "T142: Class arguments deduced from initializer_list constructors, and friend specialisations",
        code: c`#include <cstdio>
#include <initializer_list>
template <typename T, typename A = int>
struct List {
    int n;
    List() : n(0) {}
    List(std::initializer_list<T> l, const A &a = A()) : n((int)l.size()) {}
    List(unsigned long k, const T &v, const A &a = A()) : n(-(int)k) {}
};
template <typename T, typename A = int>
struct Later;
template <typename T>
struct Secret;
template <typename T>
class Box {
    int hidden = 5;
    friend struct Secret<Box>;
};
template <typename T>
struct Secret<Box<T>> { static int read(const Box<T> &b) { return b.hidden; } };

template <typename... A>
bool truth(A &&...a) { return bool(static_cast<A &&>(a)...); }

int main() {
    List a{1.5, 2.5, 3.5};
    List b = {1, 2};
    List c(3ul, 'x');
    List d{a};
    std::printf("%d %d %d %d\n", a.n, b.n, c.n, d.n);
    static_assert(__is_same(decltype(a), List<double>), "a");
    static_assert(__is_same(decltype(b), List<int>), "b");
    static_assert(__is_same(decltype(c), List<char>), "c");
    static_assert(__is_same(decltype(d), List<double>), "d");
    std::printf("%d\n", Secret<Box<int>>::read(Box<int>()));
    std::printf("%d %d\n", truth(3), truth());
    return 0;
}
`,
    }),
    tut({
        id: "t_tuple_bindings", stage: 11, status: "supported", title: "T143: Structured bindings through tuple_size, tuple_element and get, and objects with deduced class arguments",
        code: c`#include <cstdio>
#include <string>
#include <utility>
#include <type_traits>
template <typename T, unsigned long N>
struct Row { T v[N]; };
template <typename T, typename... U, typename = std::enable_if_t<(std::is_same<T, U>::value && ...)>>
Row(T, U...) -> Row<T, 1 + sizeof...(U)>;

/* A class whose parts come from get() members. */
class Named {
    std::string name_;
    int age_;
public:
    Named(const char *n, int a) : name_(n), age_(a) {}
    Named(const Named &o) : name_(o.name_), age_(o.age_) { std::printf("copy "); }
    template <std::size_t I> const auto &get() const & { if constexpr (I == 0) return name_; else return age_; }
    template <std::size_t I> auto &get() & { if constexpr (I == 0) return name_; else return age_; }
    template <std::size_t I> auto &&get() && { if constexpr (I == 0) return std::move(name_); else return std::move(age_); }
};
namespace std {
template <> struct tuple_size<Named> : integral_constant<size_t, 2> {};
template <> struct tuple_element<0, Named> { using type = std::string; };
template <> struct tuple_element<1, Named> { using type = int; };
}

/* A class whose parts come from a free get(), one of them a new value. */
namespace shapes {
struct Circle { double r; };
template <std::size_t I> double get(const Circle &c) { return I == 0 ? c.r : 3 * c.r * c.r; }
}
namespace std {
template <> struct tuple_size<shapes::Circle> { static constexpr size_t value = 2; };
template <size_t I> struct tuple_element<I, shapes::Circle> { using type = double; };
}

int main() {
    Row r{1.5, 2.5, 3.5};
    Row one{4};
    std::printf("%.1f %d %d\n", r.v[2], one.v[0], (int)sizeof(r));
    Named p("Ada", 36);
    auto &[name, age] = p;
    age++; name += "!";
    const auto &[n2, a2] = p;
    std::printf("%s %d\n", n2.c_str(), a2);
    auto [n3, a3] = p;
    n3 += "?"; a3 = 1;
    std::printf("%s %d %s %d\n", n3.c_str(), a3, name.c_str(), age);
    auto [radius, area] = shapes::Circle{2};
    std::printf("%.1f %.1f\n", radius, area);
    static_assert(std::is_same<decltype(n3), std::string>::value, "part");
    std::pair q{1, 2.5};
    auto &[f, s] = q;
    f = 7;
    std::printf("%d %.1f\n", q.first, s);
    std::printf("%d %.1f\n", std::pair(3, 4.5).first, std::pair{3, 4.5}.second);
    return 0;
}
`,
    }),
    tut({
        id: "t_assign_braced_list", stage: 11, status: "supported", title: "T144: Assignment from a braced list to a class with several overloads",
        code: c`#include <cstdio>
#include <initializer_list>
struct Item { int n; Item(int k) : n(k) {} };
struct Bag {
    int how;
    Bag() : how(0) {}
    Bag(int, int) : how(9) {}
    Bag(const Bag &) = default;
    Bag(Bag &&) = default;
    Bag(std::initializer_list<Item>) : how(8) {}
    Bag &operator=(const Bag &) { how = 1; return *this; }
    Bag &operator=(Bag &&) { how = 2; return *this; }
    Bag &operator=(std::initializer_list<Item>) { how = 3; return *this; }
};
int main() {
    Bag b;
    b = {1, 2}; std::printf("%d\n", b.how);
    b = {}; std::printf("%d\n", b.how);
    b = Bag(); std::printf("%d\n", b.how);
    return 0;
}
`,
    }),
    tut({
        id: "t_pack_guide", stage: 11, status: "supported", title: "T145: Deduction guides with a parameter pack",
        code: c`#include <cstdio>
#include <type_traits>
template <typename T, unsigned long N>
struct Row { T v[N]; };
template <typename T, typename... U>
Row(T, U...) -> Row<T, 1 + sizeof...(U)>;
int main() {
    Row r{1.5, 2.5, 3.5};
    std::printf("%d\n", (int)sizeof(r));
    return 0;
}
`,
    }),
    tut({
        id: "t_fold_default_arg", stage: 11, status: "supported", title: "T146: Fold expressions in default template arguments",
        code: c`#include <cstdio>
#include <type_traits>
template <typename T, typename... U, typename = std::enable_if_t<(std::is_same<T, U>::value && ...)>>
int count(T, U...) { return 1 + sizeof...(U); }
int count(...) { return -1; }
int main() {
    std::printf("%d %d %d\n", count(1, 2, 3), count(1), count(1, 2.5));
    return 0;
}
`,
    }),
    tut({
        id: "t_array_pointer_const", stage: 11, status: "supported", title: "T147: Conversions between pointers to arrays that add or drop const",
        code: c`#include <cstdio>
#include <type_traits>
template <typename From, typename To>
inline constexpr bool same_elements = std::is_convertible<From (*)[], To (*)[]>::value;
static_assert(same_elements<int, const int>, "adds const");
static_assert(same_elements<int, int>, "same");
static_assert(!same_elements<const int, int>, "drops const");
static_assert(!same_elements<long, int>, "other");
int main() { std::printf("ok\n"); return 0; }
`,
    }),
    tut({
        id: "t_constrained_ctors", stage: 11, status: "supported", title: "T148: Constructor templates that deduce array sizes or depend on static members",
        code: c`#include <cstdio>
#include <type_traits>
template <typename T>
struct itself { using type = T; };
template <typename T>
struct One {
    int n;
    template <unsigned long M>
    One(typename itself<T>::type (&a)[M]) : n(M) {}
};
template <typename T>
struct Two {
    int n;
    template <unsigned long M, std::enable_if_t<M != 0, int> = 0>
    Two(T (&a)[M]) : n(M) {}
};
template <typename T, unsigned long N>
struct Three {
    int n;
    static constexpr bool is_fixed = N != 0;
    template <unsigned long M, std::enable_if_t<!is_fixed || M == N, int> = 0>
    Three(T (&a)[M]) : n(M) {}
};
int main() {
    int raw[] = {1, 2, 3};
    One<int> v(raw);
    std::printf("%d\n", v.n);
    Two<int> w(raw);
    std::printf("%d\n", w.n);
    Three<int, 0> x(raw);
    Three<int, 3> y(raw);
    std::printf("%d %d\n", x.n, y.n);
    One<const int> c(raw);
    std::printf("%d\n", c.n);
    return 0;
}
`,
    }),
    tut({
        id: "t_fold_forms", stage: 11, status: "supported", title: "T149: Fold expressions beside casts and other parentheses",
        code: c`#include <cstdio>
#include <type_traits>
template <typename... U> struct Pack {};
template <typename T, typename... U>
constexpr bool body() { return (std::is_same<T, U>::value && ...); }
template <typename T, typename... U, bool B = (std::is_same<T, U>::value && ...)>
constexpr int plain(T, U...) { return B; }
template <typename T, typename... U, bool B = (sizeof(U) + ... + 0) == 8>
constexpr int sizes(T, U...) { return B; }
template <typename T, typename... U, std::enable_if_t<(std::is_same<T, U>::value && ...), int> = 0>
constexpr int nontype(T, U...) { return 1; }
int main() {
    std::printf("%d %d\n", body<int, int, int>(), body<int, long>());
    std::printf("%d %d\n", plain(1, 2, 3), plain(1, 2L));
    std::printf("%d %d\n", sizes(1, 2, 3), sizes(1, 2));
    std::printf("%d\n", nontype(1, 2, 3));
    return 0;
}
`,
    }),
    tut({
        id: "t_ref_qualified_templates", stage: 11, status: "supported", title: "T150: Member templates chosen by const and reference qualifiers",
        code: c`#include <cstdio>
#include <utility>
struct Named {
    int age_ = 1;
    template <int I> const auto &get() const & { std::printf("const & "); return age_; }
    template <int I> auto &get() & { std::printf("& "); return age_; }
    template <int I> auto &&get() && { std::printf("&& "); return std::move(age_); }
    template <int I> const int &two() const { std::printf("const "); return age_; }
    template <int I> int &two() { std::printf("plain "); return age_; }
};
template <typename T> void kind(T &&) { std::printf("%s\n", __is_same(T, int &) ? "int &" : __is_same(T, int) ? "int &&" : "const int &"); }
int main() {
    Named n;
    const Named c;
    kind(n.get<0>()); kind(c.get<0>()); kind(std::move(n).get<0>());
    kind(n.two<0>()); kind(c.two<0>());
    n.get<0>() = 5;
    n.two<0>() += 1;
    std::printf("%d\n", n.age_);
    return 0;
}
`,
    }),
    tut({
        id: "t_template_name_after_args", stage: 11, status: "supported", title: "T151: Function templates whose result type calls a function in its arguments",
        code: c`#include <cstdio>
template <typename T, unsigned long N>
struct View {
    T *p;
    static constexpr unsigned long part(unsigned long a, unsigned long b) { return b != 0 ? b : N - a; }
    View(T (&a)[N]) : p(a) {}
    View(T *q, unsigned long) : p(q) {}
    template <unsigned long A, unsigned long B = 0>
    View<T, part(A, B)> sub() const { return View<T, part(A, B)>(p + A, 0); }
    View<T, 0> sub(unsigned long a) const { return View<T, 0>(p + a, 0); }
};
template <typename T, unsigned long N>
int about(View<T, N> v) { return (int)N * 100 + *v.p; }
int main() {
    int raw[] = {1, 2, 3, 4};
    View<int, 4> v(raw);
    std::printf("%d\n", about(v.sub<1>()));
    std::printf("%d\n", about(View(raw).sub<1>()));
    return 0;
}
`,
    }),
    tut({
        id: "t_auto_reference_results", stage: 11, status: "supported", title: "T152: Functions declared with auto &, auto &&, auto * and decltype(auto)",
        code: c`#include <cstdio>
#include <type_traits>
#include <utility>
int global = 1;
const int fixed = 2;
int list[3] = {1, 2, 3};
auto &ref() { return global; }
const auto &cref() { return global; }
auto &fref() { return fixed; }
auto &&any() { return global; }
auto &&moved() { return std::move(global); }
auto *ptr() { return &global; }
const auto *cptr() { return &global; }
auto copy() { return fixed; }
auto &arr() { return list; }
decltype(auto) same() { return global; }
decltype(auto) wrapped() { return (global); }
decltype(auto) element() { return list[1]; }
decltype(auto) local() { int x = 9; return x; }
decltype(auto) call() { return ref(); }
template <typename T> auto &pass(T &t) { return t; }
template <typename T> decltype(auto) at(T &t, int i) { return t[i]; }
struct Box {
    int v = 4;
    int &r = v;
    auto &get() { return v; }
    const auto &get() const { return v; }
    static auto &shared() { static int n = 0; return ++n; }
    decltype(auto) name() const { return v; }
    decltype(auto) paren() const { return (v); }
};
template <typename A, typename B> constexpr bool is = std::is_same<A, B>::value;
int main() {
    static_assert(is<decltype(ref()), int &> && is<decltype(cref()), const int &> && is<decltype(fref()), const int &>, "1");
    static_assert(is<decltype(any()), int &> && is<decltype(moved()), int &&>, "2");
    static_assert(is<decltype(ptr()), int *> && is<decltype(cptr()), const int *> && is<decltype(copy()), int>, "3");
    static_assert(is<decltype(arr()), int (&)[3]>, "4");
    static_assert(is<decltype(same()), int> && is<decltype(wrapped()), int &> && is<decltype(element()), int &>, "5");
    static_assert(is<decltype(local()), int> && is<decltype(call()), int &>, "6");
    ref() = 5; any() += 1; arr()[2] = 30; pass(list[0]) = 10; at(list, 1) = 20;
    std::printf("%d %d %d %d %d\n", global, cref(), list[0], list[1], list[2]);
    Box b;
    const Box &c = b;
    b.get() = 7;
    std::printf("%d %d\n", c.get(), Box::shared() + Box::shared());
    static_assert(is<decltype(c.get()), const int &> && is<decltype(c.name()), int> && is<decltype(c.paren()), const int &>, "7");
    int x = 1; int &r = x; int &&m = 2; const int k = 3; int *q = &x;
    static_assert(is<decltype(x), int> && is<decltype((x)), int &> && is<decltype(r), int &> && is<decltype(m), int &&>, "8");
    static_assert(is<decltype((m)), int &> && is<decltype(k), const int> && is<decltype(*q), int &> && is<decltype(q), int *>, "9");
    static_assert(is<decltype(b.v), int> && is<decltype((b.v)), int &> && is<decltype(b.r), int &> && is<decltype((c.v)), const int &>, "10");
    static_assert(is<decltype((b).v), int> && is<decltype(std::move(b).v), int> && is<decltype((std::move(b).v)), int &&>, "11");
    static_assert(is<decltype("ab"), const char (&)[3]>, "12");
    decltype(auto) y = x; decltype(auto) z = (x); auto &&w = r;
    y = 8; z = 9;
    static_assert(is<decltype(y), int> && is<decltype(z), int &> && is<decltype(w), int &>, "13");
    auto f = [&]() -> auto & { return x; };
    f() = 11;
    std::printf("%d %d\n", x, y);
    return 0;
}
`,
    }),
    tut({
        id: "t_iterator_traits_steps", stage: 11, status: "supported", title: "T153: Iterator categories and traits, and steps through iterators of every category",
        code: c`#include <cstdio>
#include <iterator>
#include <type_traits>
#include <utility>
#include <vector>
template <typename A, typename B> constexpr bool is = std::is_same<A, B>::value;
template <typename It> using traits = std::iterator_traits<It>;

/* A singly linked list whose iterator only goes forward. */
struct Node { int v; Node *next; };
struct Forward {
    using iterator_category = std::forward_iterator_tag;
    using value_type = int;
    using difference_type = long;
    using pointer = int *;
    using reference = int &;
    Node *at = nullptr;
    int &operator*() const { return at->v; }
    int *operator->() const { return &at->v; }
    Forward &operator++() { at = at->next; return *this; }
    Forward operator++(int) { Forward old = *this; ++*this; return old; }
    bool operator==(const Forward &o) const { return at == o.at; }
    bool operator!=(const Forward &o) const { return at != o.at; }
};
/* Counts down through values made on the fly. */
struct Counter : std::iterator<std::input_iterator_tag, int, long, const int *, int> {
    int n;
    explicit constexpr Counter(int k) : n(k) {}
    constexpr int operator*() const { return n; }
    constexpr Counter &operator++() { --n; return *this; }
    constexpr Counter operator++(int) { Counter old = *this; --n; return old; }
    constexpr bool operator==(const Counter &o) const { return n == o.n; }
    constexpr bool operator!=(const Counter &o) const { return n != o.n; }
};
struct NotIterator { using value_type = int; };
template <typename T, typename = void> struct has_category : std::false_type {};
template <typename T> struct has_category<T, std::void_t<typename traits<T>::iterator_category>> : std::true_type {};

template <typename It> const char *kind(It, std::random_access_iterator_tag) { return "random"; }
template <typename It> const char *kind(It, std::bidirectional_iterator_tag) { return "both ways"; }
template <typename It> const char *kind(It, std::forward_iterator_tag) { return "forward"; }
template <typename It> const char *kind(It, std::input_iterator_tag) { return "input"; }
template <typename It> const char *kind(It it) { return kind(it, typename traits<It>::iterator_category()); }

constexpr int walk() {
    int a[] = {1, 2, 3, 4, 5};
    int *p = std::begin(a);
    std::advance(p, 3);
    int total = *p * 100;
    std::advance(p, -2);
    total += *p * 10 + (int)std::distance(p, std::end(a));
    return total + *std::next(p) + *std::prev(std::end(a), 2) + *std::prev(p) + *std::next(p, -1);
}
static_assert(walk() == 400 + 20 + 4 + 3 + 4 + 1 + 1, "walk");
static_assert(std::distance(Counter(9), Counter(4)) == 5, "counter");
static_assert(*std::next(Counter(9), 3) == 6, "counter next");

int main() {
    static_assert(is<traits<int *>::reference, int &> && is<traits<int *>::pointer, int *> && is<traits<int *>::value_type, int>, "pointer");
    static_assert(is<traits<const int *>::reference, const int &> && is<traits<const int *>::value_type, int>, "const pointer");
    static_assert(is<traits<const char *const *>::value_type, const char *>, "pointer to pointer");
    static_assert(is<traits<int *>::difference_type, std::ptrdiff_t>, "difference");
    static_assert(is<traits<int *>::iterator_category, std::random_access_iterator_tag>, "category");
    static_assert(is<traits<Counter>::reference, int> && is<traits<Counter>::pointer, const int *>, "iterator base");
    static_assert(!has_category<int>::value && !has_category<NotIterator>::value && has_category<Forward>::value, "sfinae");
    static_assert(std::is_base_of<std::input_iterator_tag, std::random_access_iterator_tag>::value, "tags");
    static_assert(!std::is_base_of<std::output_iterator_tag, std::random_access_iterator_tag>::value, "tags");
    static_assert(is<std::iterator<std::output_iterator_tag, void, void, void, void>::reference, void>, "output");
    static_assert(is<traits<std::back_insert_iterator<std::vector<int>>>::difference_type, void>, "inserter");
    int raw[4] = {};
    std::vector<int> v;
    std::printf("%s %s %s %s\n", kind(raw), kind(v.begin()), kind(Forward()), kind(Counter(1)));
    std::printf("%s %s\n", kind(v.rbegin()), kind(std::make_move_iterator(v.begin())));
    Node c{30, nullptr}, b{20, &c}, a{10, &b};
    Forward f{&a}, end;
    std::printf("%ld %d\n", (long)std::distance(f, end), *std::next(f, 2));
    std::advance(f, 1);
    std::printf("%d %d\n", *f, *std::next(f));
    unsigned char step = 1;
    std::advance(f, step);
    std::printf("%d %d\n", *f, (int)(std::next(f) == end));
    std::printf("%d\n", walk());
    return 0;
}
`,
    }),
    tut({
        id: "t_iterator_adaptors", stage: 11, status: "supported", title: "T154: Reverse, move and insert iterators with every member",
        code: c`#include <cstdio>
#include <iterator>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>
template <typename A, typename B> constexpr bool is = std::is_same<A, B>::value;
struct Pt { int x, y; Pt *operator&() = delete; };

/* A container that prints how it is changed. */
struct Log {
    using value_type = std::string;
    using iterator = int;
    void push_back(const std::string &s) { std::printf("back copy %s\n", s.c_str()); }
    void push_back(std::string &&s) { std::printf("back move %s\n", s.c_str()); }
    void push_front(const std::string &s) { std::printf("front copy %s\n", s.c_str()); }
    void push_front(std::string &&s) { std::printf("front move %s\n", s.c_str()); }
    int insert(int at, const std::string &s) { std::printf("insert copy %d %s\n", at, s.c_str()); return at; }
    int insert(int at, std::string &&s) { std::printf("insert move %d %s\n", at, s.c_str()); return at; }
};
/* The standard lets derived classes reach the protected members. */
template <typename C>
struct Counting : std::back_insert_iterator<C> {
    explicit Counting(C &c) : std::back_insert_iterator<C>(c) {}
    std::size_t size() const { return this->container->size(); }
};
struct Peek : std::reverse_iterator<int *> {
    explicit Peek(int *p) : std::reverse_iterator<int *>(p) {}
    int *raw() const { return current; }
};
template <typename In, typename Out>
Out copy_all(In from, In to, Out out) {
    for (; from != to; ++from) *out++ = *from;
    return out;
}
constexpr int backwards() {
    int a[] = {1, 2, 3, 4};
    int n = 0;
    for (auto it = std::rbegin(a); it != std::rend(a); ++it) n = n * 10 + *it;
    return n;
}
static_assert(backwards() == 4321, "constant");
constexpr int fixed[] = {5, 6, 7};
static_assert(*std::make_reverse_iterator(std::end(fixed)) == 7 && std::make_reverse_iterator(fixed + 3)[2] == 5, "constant");
static_assert(*std::make_move_iterator(fixed + 1) == 6, "constant");

int main() {
    int a[] = {1, 2, 3, 4, 5};
    using R = std::reverse_iterator<int *>;
    using CR = std::reverse_iterator<const int *>;
    static_assert(is<R::iterator_type, int *> && is<R::reference, int &> && is<R::pointer, int *>, "types");
    R r(a + 5), e(a);
    CR c = r;
    c = r + 1;
    std::printf("%d %d %d %d\n", *r, *c, r[4], (int)(e - r));
    std::printf("%d%d%d%d%d%d\n", r == e, r != e, r < e, r <= e, r > e, r >= e);
    std::printf("%d%d%d\n", c == r, c > r, r < c);
    r += 2; std::printf("%d ", *r); r -= 1; std::printf("%d ", *r);
    std::printf("%d %d %d ", *r++, *r--, *--r); std::printf("%d %d\n", *(2 + r), *(r + 3 - 1));
    std::printf("%d %d\n", *R(a + 1).base(), *Peek(a + 2).raw());
    static_assert(!std::is_convertible<int *, R>::value && std::is_convertible<R, CR>::value, "explicit");
    Pt pts[] = {{1, 2}, {3, 4}};
    std::printf("%d %d\n", std::rbegin(pts)->x, std::next(std::rbegin(pts))->y);
    auto twice = std::make_reverse_iterator(std::make_reverse_iterator(a + 1));
    std::printf("%d\n", *twice);

    std::vector<std::string> words{"one", "a much longer word", "three"};
    std::vector<std::string> taken(std::make_move_iterator(words.begin()), std::make_move_iterator(words.end()));
    std::printf("%s %s [%s]\n", taken[0].c_str(), taken[1].c_str(), words[1].c_str());
    auto m = std::make_move_iterator(taken.begin());
    static_assert(is<decltype(*m), std::string &&> && is<decltype(m[0]), std::string &&>, "moves");
    static_assert(is<decltype(m)::pointer, std::vector<std::string>::iterator>, "pointer");
    std::move_iterator<std::vector<std::string>::const_iterator> cm = m;
    static_assert(is<decltype(*cm), const std::string &&>, "const");
    std::printf("%d %d %d %s\n", (int)m->size(), (int)(cm == m), (int)((m + 2) - m), (1 + m)->c_str());
    std::vector<std::unique_ptr<int>> owners;
    owners.push_back(std::make_unique<int>(4));
    owners.push_back(std::make_unique<int>(5));
    std::vector<std::unique_ptr<int>> others;
    copy_all(std::make_move_iterator(owners.begin()), std::make_move_iterator(owners.end()), std::back_inserter(others));
    std::printf("%d %d %d\n", *others[0], *others[1], owners[0] == nullptr);

    Log log;
    std::string s = "text";
    auto back = std::back_inserter(log);
    *back = s; *back++ = std::move(s); back = "literal";
    auto front = std::front_inserter(log);
    *front++ = taken[0]; front = std::string("new");
    auto in = std::inserter(log, 7);
    *in = taken[2]; *in++ = std::string("temp"); ++in = "end";
    std::vector<int> v{1, 5};
    auto out = copy_all(a + 1, a + 4, std::inserter(v, v.begin() + 1));
    *out = 9;
    copy_all(std::rbegin(v), std::rend(v), std::back_inserter(v));
    for (int k : v) std::printf("%d ", k);
    Counting<std::vector<int>> count(v);
    *count = 1;
    std::printf("%d\n", (int)count.size());
    static_assert(is<std::insert_iterator<std::vector<int>>::container_type, std::vector<int>>, "container");
    static_assert(is<std::insert_iterator<std::vector<int>>::iterator_category, std::output_iterator_tag>, "output");
    return 0;
}
`,
    }),
    tut({
        id: "t_container_access", stage: 11, status: "supported", title: "T155: begin, end, size, empty and data for containers, arrays and lists",
        code: c`#include <array>
#include <cstdio>
#include <initializer_list>
#include <iterator>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>
template <typename A, typename B> constexpr bool is = std::is_same<A, B>::value;

template <typename C>
void show(const char *name, C &c) {
    std::printf("%s %d %d:", name, (int)std::size(c), (int)std::empty(c));
    for (auto it = std::begin(c); it != std::end(c); ++it) std::printf(" %d", (int)*it);
    std::printf(" |");
    for (auto it = std::crbegin(c); it != std::crend(c); ++it) std::printf(" %d", (int)*it);
    std::printf(" | %d\n", std::empty(c) ? -1 : (int)*std::data(c));
}
/* A class of the program found through its own begin and end. */
namespace mine {
struct Range { int lo, hi; };
const int digits[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
const int *begin(const Range &r) { return digits + r.lo; }
const int *end(const Range &r) { return digits + r.hi; }
}
template <typename C>
int total(const C &c) {
    using std::begin;
    using std::end;
    int n = 0;
    for (auto it = begin(c); it != end(c); ++it) n += *it;
    return n;
}
template <typename C, typename = void> struct has_begin : std::false_type {};
template <typename C> struct has_begin<C, std::void_t<decltype(std::begin(std::declval<C &>()))>> : std::true_type {};

constexpr std::array<int, 3> arr{{4, 5, 6}};
static_assert(*std::begin(arr) == 4 && *std::cbegin(arr) == 4 && *(std::cend(arr) - 1) == 6, "constant");
static_assert(*std::rbegin(arr) == 6 && *std::crbegin(arr) == 6 && std::size(arr) == 3 && !std::empty(arr), "constant");
static_assert(std::data(arr)[1] == 5 && std::crend(arr) - std::crbegin(arr) == 3, "constant");
constexpr int row[] = {7, 8};
static_assert(std::size(row) == 2 && *std::crbegin(row) == 8 && std::data(row) == row && std::cend(row) - std::cbegin(row) == 2, "constant");
constexpr std::string_view text = "abc";
static_assert(std::size(text) == 3 && *std::rbegin(text) == 'c' && std::data(text)[0] == 'a', "constant");
constexpr int sum(std::initializer_list<int> l) {
    int n = 0;
    for (auto it = std::rbegin(l); it != std::rend(l); ++it) n = n * 10 + *it;
    return std::empty(l) ? -1 : n + (int)std::size(l) + *std::data(l);
}
static_assert(sum({1, 2, 3}) == 321 + 3 + 1 && sum({}) == -1, "constant");

int main() {
    int raw[] = {1, 2, 3};
    std::vector<int> v{4, 5}, none;
    const std::vector<int> cv{6};
    std::array<int, 2> a{{7, 8}};
    std::string s = "AB";
    std::initializer_list<int> l = {9, 10, 11};
    show("array", raw); show("vector", v); show("empty", none); show("const vector", cv);
    show("std::array", a); show("string", s); show("list", l);
    static_assert(is<decltype(std::begin(v)), std::vector<int>::iterator> && is<decltype(std::begin(cv)), std::vector<int>::const_iterator>, "begin");
    static_assert(is<decltype(std::cbegin(v)), std::vector<int>::const_iterator> && is<decltype(std::cbegin(raw)), const int *>, "cbegin");
    static_assert(is<decltype(std::rbegin(raw)), std::reverse_iterator<int *>> && is<decltype(std::crbegin(raw)), std::reverse_iterator<const int *>>, "rbegin");
    static_assert(is<decltype(std::rbegin(l)), std::reverse_iterator<const int *>> && is<decltype(std::data(l)), const int *>, "list");
    static_assert(is<decltype(std::data(v)), int *> && is<decltype(std::data(cv)), const int *> && is<decltype(std::size(v)), std::size_t>, "data");
    static_assert(has_begin<int[2]>::value && has_begin<std::string>::value && !has_begin<int>::value && !has_begin<int *>::value, "sfinae");
    *std::begin(v) = 40; *std::rbegin(v) = 50; std::data(s)[0] = 'Z'; *(std::end(raw) - 1) = 30;
    std::printf("%d %d %s %d\n", v[0], v[1], s.c_str(), raw[2]);
    std::printf("%d %d %d\n", total(mine::Range{2, 5}), total(raw), total(cv));
    int grid[2][3] = {{1, 2, 3}, {4, 5, 6}};
    int n = 0;
    for (auto r = std::begin(grid); r != std::end(grid); ++r)
        for (auto c = std::rbegin(*r); c != std::rend(*r); ++c) n = n * 10 + *c;
    std::printf("%d %d %d\n", n, (int)std::size(grid), (int)std::size(grid[0]));
    return 0;
}
`,
    }),
    tut({
        id: "t_decltype_scope_arrows", stage: 11, status: "supported", title: "T156: Members named through decltype(x)::, and operator-> that leads to another object",
        code: c`#include <cstdio>
#include <type_traits>
#include <utility>
#include <vector>
struct Shape {
    using area_type = double;
    enum Kind { Round, Square };
    static constexpr int sides = 4;
    static int twice(int n) { return 2 * n; }
    static double twice(double n) { return 2 * n + 0.5; }
    template <typename T> static T thrice(T n) { return 3 * n; }
    template <typename T> struct Of { T value; static const int id = sizeof(T); };
    struct Part { using name = const char *; static int count() { return 7; } };
};
enum class Color { Red = 3, Green };
template <typename C>
typename decltype(std::declval<C &>().begin())::value_type first(C &c) { return *c.begin(); }
template <typename C>
auto sum(const C &c) {
    typename std::decay_t<decltype(c)>::value_type total{};
    for (const auto &v : c) total += v;
    return total;
}
template <typename T, typename = typename decltype(T())::area_type> int has_area(int) { return 1; }
template <typename T> int has_area(...) { return 0; }

/* Smart references that lead to one another through ->. */
struct Leaf { int v = 1; int get() const { return v; } };
struct One { Leaf *p; Leaf *operator->() const { std::printf("one "); return p; } };
struct Two { One o; One operator->() const { std::printf("two "); return o; } };
template <typename T> struct Three { T t; const T &operator->() const { std::printf("three "); return t; } };

int main() {
    Shape s;
    const Shape cs;
    decltype(s)::area_type a = 2.5;
    decltype(cs)::Of<short> small{3};
    typename decltype(s)::Part::name n = "part";
    std::printf("%.1f %d %s\n", a, small.value, n);
    std::printf("%d %d %.1f %d\n", decltype(s)::sides, decltype(s)::twice(4), decltype(s)::twice(1.0), decltype(s)::thrice(5));
    std::printf("%d %d %d %d\n", decltype(s)::Square, decltype(s)::Part::count(), decltype(cs)::Of<double>::id, (int)decltype(Color::Red)::Green);
    std::printf("%d\n", decltype(s)::sides * 2 + 1);
    int (*f)(int) = &decltype(s)::twice;
    std::printf("%d %.1f\n", f(6), decltype(s)::area_type(3));
    static_assert(std::is_same<decltype(s)::area_type, double>::value, "type");
    static_assert(decltype(s)::sides == 4, "value");
    std::vector<int> v{4, 5, 6};
    decltype(v)::iterator it = v.begin();
    for (decltype(v)::size_type i = 0; i < v.size(); ++i) it[i] += 1;
    std::printf("%d %d %d %d\n", first(v), sum(v), has_area<Shape>(0), has_area<Leaf>(0));
    Leaf leaf;
    Three<Two> t{{{&leaf}}};
    t->v = 9;
    std::printf("%d\n", t->get());
    return 0;
}
`,
    }),
    tut({
        id: "t_algo_search_all", stage: 11, status: "supported", title: "T157: Every searching, counting and comparing algorithm, and searches in sorted ranges",
        code: c`#include <algorithm>
#include <cstdio>
#include <iterator>
#include <string>
#include <utility>
#include <vector>
/* A list of numbers whose iterator only goes forward. */
struct Chain {
    struct Node { int v; Node *next; };
    struct iterator {
        using iterator_category = std::forward_iterator_tag;
        using value_type = int;
        using difference_type = std::ptrdiff_t;
        using pointer = int *;
        using reference = int &;
        Node *at = nullptr;
        int &operator*() const { return at->v; }
        iterator &operator++() { at = at->next; return *this; }
        iterator operator++(int) { iterator old = *this; at = at->next; return old; }
        bool operator==(iterator o) const { return at == o.at; }
        bool operator!=(iterator o) const { return at != o.at; }
    };
    Node nodes[16];
    int n = 0;
    Chain(std::initializer_list<int> l) {
        for (int v : l) { nodes[n].v = v; nodes[n].next = nullptr; if (n > 0) nodes[n - 1].next = &nodes[n]; ++n; }
    }
    Chain(const Chain &) = delete;
    iterator begin() { return {n > 0 ? &nodes[0] : nullptr}; }
    iterator end() { return {}; }
    int at(iterator it) { int k = 0; for (iterator i = begin(); i != it; ++i) ++k; return k; }
};
struct Person { std::string name; int age; };

int main() {
    std::vector<int> v{4, 8, 15, 16, 23, 42, 8, 15};
    Chain c{4, 8, 15, 16, 23, 42, 8, 15};
    auto b = v.begin(), e = v.end();
    auto even = [](int x) { return x % 2 == 0; };
    auto big = [](int x) { return x > 100; };
    std::printf("%d%d%d ", std::all_of(b, e, even), std::any_of(b, e, even), std::none_of(b, e, even));
    std::printf("%d%d%d ", std::all_of(b, b, big), std::any_of(b, b, even), std::none_of(b, b, even));
    std::printf("%d%d%d\n", std::all_of(c.begin(), c.end(), big), std::any_of(c.begin(), c.end(), big), std::none_of(c.begin(), c.end(), big));

    int total = 0;
    struct Sum { int n = 0; void operator()(int x) { n += x; } };
    Sum s = std::for_each(b, e, Sum());
    auto stop = std::for_each_n(b, 3, [&total](int &x) { total += x; x += 0; });
    std::printf("%d %d %d\n", s.n, total, *stop);

    std::printf("%d %d %d ", (int)(std::find(b, e, 15) - b), (int)(std::find(b, e, 99) - b), (int)(std::find_if(b, e, [](int x) { return x > 15; }) - b));
    std::printf("%d %d\n", (int)(std::find_if_not(b, e, even) - b), c.at(std::find(c.begin(), c.end(), 23)));
    int pat[] = {8, 15}, none[] = {15, 8}, some[] = {42, 16};
    std::printf("%d %d %d ", (int)(std::search(b, e, pat, pat + 2) - b), (int)(std::search(b, e, none, none + 2) - b), (int)(std::search(b, e, pat, pat) - b));
    std::printf("%d %d %d ", (int)(std::find_end(b, e, pat, pat + 2) - b), (int)(std::find_end(b, e, none, none + 2) - b), (int)(std::find_end(b, e, pat, pat) - b));
    std::printf("%d %d ", c.at(std::find_end(c.begin(), c.end(), pat, pat + 2)), c.at(std::search(c.begin(), c.end(), pat, pat + 2)));
    std::printf("%d %d\n", (int)(std::find_first_of(b, e, some, some + 2) - b), (int)(std::find_first_of(b, e, some, some + 2, [](int x, int y) { return x == y + 7; }) - b));
    auto near = [](int x, int y) { return x - y < 3 && y - x < 3; };
    std::printf("%d %d %d ", (int)(std::adjacent_find(b, e) - b), (int)(std::adjacent_find(b, e, near) - b), c.at(std::adjacent_find(c.begin(), c.end(), near)));
    std::vector<int> runs{1, 2, 2, 3, 3, 3, 2, 2, 2};
    std::printf("%d %d %d %d\n", (int)(std::search_n(runs.begin(), runs.end(), 3, 2) - runs.begin()), (int)(std::search_n(runs.begin(), runs.end(), 4, 2) - runs.begin()),
                (int)(std::search_n(runs.begin(), runs.end(), 0, 2) - runs.begin()), (int)(std::search_n(runs.begin(), runs.end(), 4, 1, [](int x, int y) { return x > y; }) - runs.begin()));
    std::printf("%d %d %d\n", (int)std::count(b, e, 8), (int)std::count_if(b, e, even), (int)std::count(c.begin(), c.end(), 15));

    std::vector<int> w{4, 8, 15, 17};
    auto m = std::mismatch(w.begin(), w.end(), b);
    auto m2 = std::mismatch(b, e, w.begin(), w.end());
    auto m3 = std::mismatch(w.begin(), w.end(), c.begin(), near);
    std::printf("%d %d %d %d ", *m.first, *m.second, *m2.first, m3.first == w.end());
    std::printf("%d %d %d %d ", std::equal(w.begin(), w.end(), b), std::equal(w.begin(), w.end(), b, near), std::equal(w.begin(), w.begin() + 3, b, b + 3), std::equal(b, e, w.begin(), w.end()));
    std::printf("%d %d\n", std::equal(b, e, c.begin(), c.end()), std::equal(c.begin(), c.end(), w.begin(), w.end(), near));
    int p1[] = {3, 1, 2, 3, 1}, p2[] = {1, 1, 2, 3, 3}, p3[] = {1, 1, 2, 2, 3};
    std::printf("%d %d %d ", std::is_permutation(p1, p1 + 5, p2), std::is_permutation(p1, p1 + 5, p3), std::is_permutation(p1, p1 + 5, p2, p2 + 4));
    std::printf("%d %d\n", std::is_permutation(p1, p1 + 5, p2, [](int x, int y) { return x % 2 == y % 2; }), std::is_permutation(p1, p1 + 5, p3, p3 + 5, [](int x, int y) { return x % 2 == y % 2; }));
    std::string s1 = "apple", s2 = "apricot", s3 = "app";
    std::printf("%d %d %d %d ", std::lexicographical_compare(s1.begin(), s1.end(), s2.begin(), s2.end()), std::lexicographical_compare(s2.begin(), s2.end(), s1.begin(), s1.end()),
                std::lexicographical_compare(s3.begin(), s3.end(), s1.begin(), s1.end()), std::lexicographical_compare(s1.begin(), s1.end(), s1.begin(), s1.end()));
    std::printf("%d\n", std::lexicographical_compare(s1.begin(), s1.end(), s2.begin(), s2.end(), [](char x, char y) { return x > y; }));

    std::vector<Person> people{{"Ann", 20}, {"Bo", 25}, {"Cy", 25}, {"Di", 31}, {"Ed", 40}};
    auto younger = [](const Person &p, int age) { return p.age < age; };
    auto older = [](int age, const Person &p) { return age < p.age; };
    auto lo = std::lower_bound(people.begin(), people.end(), 25, younger);
    auto hi = std::upper_bound(people.begin(), people.end(), 25, older);
    std::printf("%s %s ", lo->name.c_str(), hi->name.c_str());
    struct Both { bool operator()(const Person &p, int a) const { return p.age < a; } bool operator()(int a, const Person &p) const { return a < p.age; } };
    auto range = std::equal_range(people.begin(), people.end(), 25, Both());
    std::printf("%d %d %d ", (int)(range.second - range.first), std::binary_search(people.begin(), people.end(), 31, Both()), std::binary_search(people.begin(), people.end(), 32, Both()));
    Chain o{1, 3, 3, 5, 7, 7, 7, 9};
    auto r2 = std::equal_range(o.begin(), o.end(), 7);
    std::printf("%d %d %d %d %d\n", c.n, o.at(r2.first), o.at(r2.second), o.at(std::lower_bound(o.begin(), o.end(), 4)), o.at(std::upper_bound(o.begin(), o.end(), 9)));
    for (int k = 0; k < 11; ++k) std::printf("%d%d ", o.at(std::lower_bound(o.begin(), o.end(), k)), o.at(std::upper_bound(o.begin(), o.end(), k)));
    std::printf("\n%d %d %d\n", std::is_partitioned(b, e, big), std::is_partitioned(people.begin(), people.end(), [](const Person &p) { return p.age < 30; }), std::is_partitioned(b, e, even));
    std::printf("%s\n", std::partition_point(people.begin(), people.end(), [](const Person &p) { return p.age < 30; })->name.c_str());
    return 0;
}
`,
    }),
    tut({
        id: "t_algo_change_all", stage: 11, status: "supported", title: "T158: Every algorithm that copies, moves, replaces, removes, rotates or splits elements",
        code: c`#include <algorithm>
#include <cstdio>
#include <iterator>
#include <memory>
#include <string>
#include <utility>
#include <vector>
template <typename C>
void show(const char *name, const C &c) {
    std::printf("%s:", name);
    for (const auto &x : c) std::printf(" %d", (int)x);
    std::printf("\n");
}
void show(const char *name, const std::vector<std::string> &c) {
    std::printf("%s:", name);
    for (const auto &x : c) std::printf(" [%s]", x.c_str());
    std::printf("\n");
}
/* Reads numbers once, counting how many are taken. */
struct Source {
    using iterator_category = std::input_iterator_tag;
    using value_type = int;
    using difference_type = std::ptrdiff_t;
    using pointer = const int *;
    using reference = int;
    int *next;
    int operator*() const { return *next / 2; }
    Source &operator++() { ++*next; return *this; }
    Source operator++(int) { Source old = *this; ++*next; return old; }
    bool operator==(const Source &o) const { return (*next >= 14) == (o.next == nullptr); }
    bool operator!=(const Source &o) const { return !(*this == o); }
};
struct Swapped { int v; };
int swaps = 0;
void swap(Swapped &a, Swapped &b) { ++swaps; int t = a.v; a.v = b.v; b.v = t; }

int main() {
    std::vector<int> v{1, 2, 3, 4, 5, 6, 7, 8, 9}, out(9), few;
    auto odd = [](int x) { return x % 2 != 0; };
    auto r = std::copy(v.begin(), v.begin() + 4, out.begin());
    std::copy_backward(v.begin() + 4, v.begin() + 6, out.end());
    show("copy", out); std::printf("%d\n", (int)(r - out.begin()));
    std::copy_n(v.begin(), 3, out.begin() + 4);
    std::copy_if(v.begin(), v.end(), std::back_inserter(few), odd);
    show("copy_n", out); show("copy_if", few);
    std::copy(v.begin() + 2, v.end(), v.begin()); show("overlap left", v);
    std::copy_backward(v.begin(), v.end() - 2, v.end()); show("overlap right", v);
    std::vector<std::string> words{"alpha", "beta", "a rather long word here", "delta"}, kept(4);
    std::move(words.begin(), words.end(), kept.begin());
    show("moved", kept); std::printf("%d\n", (int)words[2].size());
    std::move_backward(kept.begin(), kept.begin() + 3, kept.end());
    std::printf("%s %s %s\n", kept[1].c_str(), kept[2].c_str(), kept[3].c_str());

    int count = 0;
    std::vector<int> taken;
    std::copy_n(Source{&count}, 3, std::back_inserter(taken));
    std::printf("count %d ", count); show("input", taken);
    count = 0; taken.clear();
    std::unique_copy(Source{&count}, Source{nullptr}, std::back_inserter(taken)); show("unique input", taken);

    std::vector<int> n{5, 5, 1, 2, 2, 2, 5, 3};
    std::vector<int> u;
    std::unique_copy(n.begin(), n.end(), std::back_inserter(u)); show("unique_copy", u);
    std::vector<int> direct(8);
    auto last = std::unique_copy(n.begin(), n.end(), direct.begin(), [](int x, int y) { return x % 2 == y % 2; });
    direct.erase(last, direct.end()); show("unique_copy odd", direct);
    n.erase(std::unique(n.begin(), n.end()), n.end()); show("unique", n);
    std::vector<int> x{3, 1, 4, 1, 5, 9, 2, 6, 5, 3, 5};
    auto cut = std::remove(x.begin(), x.end(), 5); std::printf("%d ", (int)(cut - x.begin())); x.erase(cut, x.end()); show("remove", x);
    x.erase(std::remove_if(x.begin(), x.end(), odd), x.end()); show("remove_if", x);
    std::vector<int> y;
    std::remove_copy(v.begin(), v.end(), std::back_inserter(y), 5); show("remove_copy", y); y.clear();
    std::remove_copy_if(v.begin(), v.end(), std::back_inserter(y), odd); show("remove_copy_if", y);
    std::replace(v.begin(), v.end(), 5, 50); std::replace_if(v.begin(), v.end(), odd, -1); show("replace", v); y.clear();
    std::replace_copy(v.begin(), v.end(), std::back_inserter(y), -1, 0); show("replace_copy", y); y.clear();
    std::replace_copy_if(v.begin(), v.end(), std::back_inserter(y), [](int k) { return k > 5; }, 7); show("replace_copy_if", y);
    std::vector<std::string> names{"b", "keep", "b"};
    std::replace(names.begin(), names.end(), std::string("b"), std::string("new")); show("names", names);

    std::vector<int> f(6);
    std::fill(f.begin(), f.end(), 3); auto fe = std::fill_n(f.begin(), 2, 8); std::printf("%d ", (int)(fe - f.begin())); show("fill", f);
    int next = 0;
    std::generate(f.begin(), f.end(), [&next] { return next += 2; }); auto ge = std::generate_n(f.begin(), 2, [&next] { return --next; });
    std::printf("%d ", (int)(ge - f.begin())); show("generate", f); std::fill_n(f.begin(), -1, 99);
    std::transform(f.begin(), f.end(), f.begin(), [](int k) { return k * k; }); show("transform", f);
    std::vector<int> g(6);
    std::transform(f.begin(), f.end(), v.begin(), g.begin(), [](int a, int b) { return a - b; }); show("transform two", g);
    std::string text = "Hello";
    std::transform(text.begin(), text.end(), text.begin(), [](char c) { return (char)(c >= 'a' && c <= 'z' ? c - 32 : c); });
    std::reverse(text.begin(), text.end()); std::printf("%s\n", text.c_str());

    std::vector<int> t{1, 2, 3, 4, 5, 6, 7};
    for (int k = 0; k <= 7; ++k) {
        std::vector<int> c = t;
        auto at = std::rotate(c.begin(), c.begin() + k, c.end());
        std::printf("%d ", (int)(at - c.begin())); show("rotate", c);
    }
    std::vector<int> rc;
    std::rotate_copy(t.begin(), t.begin() + 3, t.end(), std::back_inserter(rc)); show("rotate_copy", rc); rc.clear();
    std::reverse_copy(t.begin(), t.end(), std::back_inserter(rc)); show("reverse_copy", rc);
    auto sr = std::swap_ranges(t.begin(), t.begin() + 2, rc.begin() + 1); std::printf("%d ", (int)(sr - rc.begin())); show("swap_ranges", t);
    std::iter_swap(t.begin(), rc.begin() + 6); show("iter_swap", t);
    Swapped sw[4] = {{1}, {2}, {3}, {4}};
    std::reverse(sw, sw + 4); std::iter_swap(sw, sw + 3); std::printf("%d %d%d%d%d\n", swaps, sw[0].v, sw[1].v, sw[2].v, sw[3].v);
    std::vector<bool> bits{true, false, false, true, false};
    std::reverse(bits.begin(), bits.end()); show("bits", bits); std::rotate(bits.begin(), bits.begin() + 1, bits.end()); show("bits", bits);
    std::sort(bits.begin(), bits.end()); show("bits", bits); std::printf("%d\n", (int)std::count(bits.begin(), bits.end(), true));

    std::vector<int> p{1, 2, 3, 4, 5, 6, 7, 8, 9}, yes, no;
    auto mid = std::partition(p.begin(), p.end(), odd); std::printf("%d ", (int)(mid - p.begin())); show("partition", p);
    std::partition_copy(p.begin(), p.end(), std::back_inserter(yes), std::back_inserter(no), [](int k) { return k < 5; }); show("yes", yes); show("no", no);
    std::vector<int> q{1, 2, 3, 4, 5, 6, 7, 8, 9};
    auto sm = std::stable_partition(q.begin(), q.end(), [](int k) { return k % 3 == 0; }); std::printf("%d ", (int)(sm - q.begin())); show("stable_partition", q);
    std::vector<std::unique_ptr<int>> own;
    for (int k = 0; k < 6; ++k) own.push_back(std::make_unique<int>(k * 7 % 6));
    std::sort(own.begin(), own.end(), [](const std::unique_ptr<int> &a, const std::unique_ptr<int> &b) { return *a < *b; });
    std::stable_partition(own.begin(), own.end(), [](const std::unique_ptr<int> &a) { return *a % 2 == 1; });
    for (const auto &k : own) std::printf("%d ", *k);
    std::rotate(own.begin(), own.begin() + 2, own.end());
    for (const auto &k : own) std::printf("%d ", *k);
    std::printf("\n");
    return 0;
}
`,
    }),
    tut({
        id: "t_algo_sort_order", stage: 11, status: "supported", title: "T159: The exact order left by sort, partial_sort, nth_element and the heap functions",
        code: c`#include <algorithm>
#include <cstdio>
#include <functional>
#include <string>
#include <utility>
#include <vector>
/* Elements with equal keys can be told apart, so the exact order shows. */
struct Item { int key, id; };
bool operator<(const Item &a, const Item &b) { return a.key < b.key; }
unsigned mix(unsigned h, unsigned v) { return (h ^ v) * 16777619u; }
unsigned hash(const std::vector<Item> &v) { unsigned h = 2166136261u; for (const Item &i : v) h = mix(h, (unsigned)i.id); return h; }
unsigned hash(const std::vector<int> &v) { unsigned h = 2166136261u; for (int i : v) h = mix(h, (unsigned)i); return h; }
int make_key(int shape, int i, int n) {
    switch (shape) {
    case 0: return (i * 7919 + 13) % 101;
    case 1: return i;
    case 2: return n - i;
    case 3: return 5;
    case 4: return i % 4;
    case 5: return i < n / 2 ? i : n - i;
    case 6: return (int)((unsigned)i * 2654435761u >> 24);
    default: return i % 17 == 3 ? 0 : i;
    }
}
std::vector<Item> make(int shape, int n) {
    std::vector<Item> v;
    for (int i = 0; i < n; ++i) v.push_back({make_key(shape, i, n), i});
    return v;
}
bool ordered(const std::vector<Item> &v) { return std::is_sorted(v.begin(), v.end()); }

int main() {
    const int sizes[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 12, 23, 24, 25, 40, 127, 128, 129, 300, 1000};
    for (int shape = 0; shape < 8; ++shape) {
        unsigned all[9] = {0};
        int good = 0, runs = 0;
        for (int n : sizes) {
            std::vector<Item> a = make(shape, n), s = a;
            std::sort(s.begin(), s.end()); all[0] = mix(all[0], hash(s)); good += ordered(s);
            s = a; std::sort(s.begin(), s.end(), [](const Item &x, const Item &y) { return x.key > y.key; }); all[1] = mix(all[1], hash(s));
            s = a; std::stable_sort(s.begin(), s.end()); all[2] = mix(all[2], hash(s)); good += ordered(s);
            s = a; std::partial_sort(s.begin(), s.begin() + n / 3, s.end()); all[3] = mix(all[3], hash(s));
            s = a; std::nth_element(s.begin(), s.begin() + n / 2, s.end()); all[4] = mix(all[4], hash(s));
            s = a; std::make_heap(s.begin(), s.end()); all[5] = mix(all[5], hash(s)); good += std::is_heap(s.begin(), s.end());
            std::sort_heap(s.begin(), s.end()); all[5] = mix(all[5], hash(s)); good += ordered(s);
            s.assign(n / 4, Item{0, 0}); std::partial_sort_copy(a.begin(), a.end(), s.begin(), s.end()); all[6] = mix(all[6], hash(s));
            s = a; std::partition(s.begin(), s.end(), [](const Item &x) { return x.key % 3 == 0; }); all[7] = mix(all[7], hash(s));
            std::vector<int> k;
            for (const Item &i : a) k.push_back(i.key * 10 + i.id % 7);
            std::sort(k.begin(), k.end(), [](int x, int y) { return x % 10 < y % 10; }); all[8] = mix(all[8], hash(k));
            std::sort(k.begin(), k.end()); all[8] = mix(all[8], hash(k));
            std::nth_element(k.begin(), k.begin() + n / 3, k.end(), std::greater<int>()); all[8] = mix(all[8], n > 0 ? (unsigned)(n > n / 3 ? k[n / 3] : 0) : 0u);
            std::make_heap(k.begin(), k.end(), [](int x, int y) { return x / 10 < y / 10; }); all[8] = mix(all[8], hash(k));
            ++runs;
        }
        std::printf("%d: %d/%d", shape, good, runs * 4);
        for (unsigned h : all) std::printf(" %08x", h);
        std::printf("\n");
    }
    std::vector<int> h;
    for (int i = 0; i < 12; ++i) { h.push_back(i * 5 % 13); std::push_heap(h.begin(), h.end()); }
    for (int x : h) std::printf("%d ", x);
    std::printf("| %d %d | ", std::is_heap(h.begin(), h.end()), (int)(std::is_heap_until(h.begin(), h.end(), std::greater<>()) - h.begin()));
    while (!h.empty()) { std::pop_heap(h.begin(), h.end()); std::printf("%d ", h.back()); h.pop_back(); }
    std::printf("\n");
    std::vector<std::string> words{"pear", "fig", "apple", "kiwi", "plum", "date", "lime", "a much longer fruit name", "fig"};
    std::stable_sort(words.begin(), words.end(), [](const std::string &a, const std::string &b) { return a.size() < b.size(); });
    for (const auto &w : words) std::printf("%s ", w.c_str());
    std::sort(words.begin(), words.end()); std::printf("| ");
    for (const auto &w : words) std::printf("%s ", w.c_str());
    std::vector<std::pair<int, std::string>> pairs{{2, "b"}, {1, "z"}, {2, "a"}, {1, "c"}};
    std::sort(pairs.begin(), pairs.end()); std::printf("| ");
    for (const auto &p : pairs) std::printf("%d%s ", p.first, p.second.c_str());
    std::sort(pairs.rbegin(), pairs.rend());
    std::printf("%d%s\n", pairs[0].first, pairs[0].second.c_str());
    int raw[] = {9, 2, 7}; double reals[] = {2.5, -1.0, 0.25};
    std::sort(raw, raw + 3); std::sort(std::begin(reals), std::end(reals), std::greater<double>());
    std::printf("%d%d%d %.2f %.2f %.2f %d\n", raw[0], raw[1], raw[2], reals[0], reals[1], reals[2], (int)(std::is_sorted_until(reals, reals + 3) - reals));
    int buf[10] = {1, 4, 6, 9, 0, 2, 3, 6, 8, 11};
    std::inplace_merge(buf, buf + 4, buf + 10);
    for (int x : buf) std::printf("%d ", x);
    std::vector<Item> im{{1, 0}, {2, 1}, {2, 2}, {1, 3}, {2, 4}, {3, 5}};
    std::inplace_merge(im.begin(), im.begin() + 3, im.end());
    for (const Item &i : im) std::printf("%d.%d ", i.key, i.id);
    std::printf("\n");
    return 0;
}
`,
    }),
    tut({
        id: "t_algo_merge_permute", stage: 11, status: "supported", title: "T160: min and max in constants, set operations, permutations, sample and shuffle",
        code: c`#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <iterator>
#include <string>
#include <type_traits>
#include <vector>
template <typename C>
void show(const char *name, const C &c) {
    std::printf("%s:", name);
    for (const auto &x : c) std::printf(" %d", (int)x);
    std::printf("\n");
}
constexpr int table[] = {4, 9, 2, 9, 2, 7};
static_assert(std::min(3, 2) == 2 && std::max(3, 2) == 3 && std::min({5, 1, 4}) == 1 && std::max({5, 1, 4}) == 5, "constant");
static_assert(std::max(3, 2, [](int a, int b) { return a > b; }) == 2 && std::min({3, 8, 2}, [](int a, int b) { return a > b; }) == 8, "constant");
static_assert(std::minmax({4, 9, 2, 7}).first == 2 && std::minmax({4, 9, 2, 7}).second == 9 && std::clamp(12, 0, 10) == 10, "constant");
static_assert(std::clamp(-3, 0, 10) == 0 && std::clamp(3, 0, 10) == 3 && std::clamp(3, 10, 0, [](int a, int b) { return a > b; }) == 3, "constant");
static_assert(std::min_element(table, table + 6) == table + 2 && std::max_element(table, table + 6) == table + 1, "constant");
static_assert(std::minmax_element(table, table + 6).first == table + 2 && std::minmax_element(table, table + 6).second == table + 3, "constant");

/* Engines with different ranges, as shuffle and sample may be given. */
struct Lehmer {
    using result_type = std::uint32_t;
    result_type s = 1;
    static constexpr result_type min() { return 1; }
    static constexpr result_type max() { return 2147483646u; }
    result_type operator()() { s = (result_type)((std::uint64_t)s * 48271u % 2147483647u); return s; }
};
struct Bytes {
    using result_type = unsigned char;
    unsigned s = 7;
    static constexpr result_type min() { return 0; }
    static constexpr result_type max() { return 255; }
    result_type operator()() { s = s * 1103515245u + 12345u; return (result_type)(s >> 16); }
};
struct Words {
    using result_type = std::uint32_t;
    result_type s = 2463534242u;
    static constexpr result_type min() { return 0; }
    static constexpr result_type max() { return 0xffffffffu; }
    result_type operator()() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
};
struct Wide {
    using result_type = std::uint64_t;
    result_type s = 88172645463325252ull;
    static constexpr result_type min() { return 0; }
    static constexpr result_type max() { return ~result_type(0); }
    result_type operator()() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; }
};
struct Dice {
    using result_type = unsigned;
    unsigned s = 3;
    static constexpr unsigned min() { return 1; }
    static constexpr unsigned max() { return 6; }
    unsigned operator()() { s = s * 69069u + 1u; return (s >> 8) % 6u + 1u; }
};
struct Numbers {
    using iterator_category = std::input_iterator_tag;
    using value_type = int;
    using difference_type = std::ptrdiff_t;
    using pointer = const int *;
    using reference = int;
    int n;
    int operator*() const { return n; }
    Numbers &operator++() { ++n; return *this; }
    Numbers operator++(int) { Numbers old = *this; ++n; return old; }
    bool operator==(const Numbers &o) const { return n == o.n; }
    bool operator!=(const Numbers &o) const { return n != o.n; }
};
template <typename Engine>
void random_order(const char *name, Engine g) {
    std::vector<int> v;
    for (int i = 0; i < 20; ++i) v.push_back(i);
    std::shuffle(v.begin(), v.end(), g); show(name, v);
    std::shuffle(v.begin(), v.begin() + 5, g);
    std::vector<int> got;
    std::sample(v.begin(), v.end(), std::back_inserter(got), 6, g); show("sample", got);
    int raw[5];
    std::printf("%d ", (int)(std::sample(Numbers{0}, Numbers{40}, raw, 5, g) - raw)); show("sample input", raw);
    std::printf("%d\n", (int)(std::sample(Numbers{0}, Numbers{3}, raw, 5, g) - raw));
}

int main() {
    std::vector<int> a{1, 2, 2, 3, 5, 8, 8}, b{2, 3, 4, 8, 9}, out;
    auto to = [&out] { out.clear(); return std::back_inserter(out); };
    std::merge(a.begin(), a.end(), b.begin(), b.end(), to()); show("merge", out);
    std::set_union(a.begin(), a.end(), b.begin(), b.end(), to()); show("union", out);
    std::set_intersection(a.begin(), a.end(), b.begin(), b.end(), to()); show("intersection", out);
    std::set_difference(a.begin(), a.end(), b.begin(), b.end(), to()); show("difference", out);
    std::set_difference(b.begin(), b.end(), a.begin(), a.end(), to()); show("difference", out);
    std::set_symmetric_difference(a.begin(), a.end(), b.begin(), b.end(), to()); show("symmetric", out);
    int sub[] = {2, 2, 8}, more[] = {2, 2, 2};
    std::printf("%d %d %d %d\n", std::includes(a.begin(), a.end(), sub, sub + 3), std::includes(a.begin(), a.end(), more, more + 3), std::includes(a.begin(), a.end(), sub, sub), std::includes(sub, sub, a.begin(), a.end()));
    auto down = [](int x, int y) { return x > y; };
    std::vector<int> ra(a.rbegin(), a.rend()), rb(b.rbegin(), b.rend());
    std::merge(ra.begin(), ra.end(), rb.begin(), rb.end(), to(), down); show("merge down", out);
    std::set_union(ra.begin(), ra.end(), rb.begin(), rb.end(), to(), down); show("union down", out);
    std::set_symmetric_difference(ra.begin(), ra.end(), rb.begin(), rb.end(), to(), down); show("symmetric down", out);

    std::string p = "abca";
    std::sort(p.begin(), p.end());
    do std::printf("%s ", p.c_str()); while (std::next_permutation(p.begin(), p.end()));
    std::printf("%s\n", p.c_str());
    std::vector<int> q{1, 2, 3};
    std::printf("%d ", std::prev_permutation(q.begin(), q.end())); show("wrapped", q);
    std::prev_permutation(q.begin(), q.end()); show("previous", q);
    std::next_permutation(q.begin(), q.end(), down); show("next down", q);

    std::string x = "x", y = "y";
    y += "!"; const std::string &z = std::min(x, y);
    std::printf("%s %s %s %s\n", y.c_str(), z.c_str(), std::max({x, y, std::string("zz")}).c_str(), std::min({y, x}).c_str());
    auto mm = std::minmax(y, x);
    static_assert(std::is_same<decltype(mm), std::pair<const std::string &, const std::string &>>::value, "references");
    std::printf("%s %s %d\n", mm.first.c_str(), mm.second.c_str(), &mm.first == &x);
    std::vector<std::string> w{"one", "three", "five", "seven", "ten"};
    auto shorter = [](const std::string &s, const std::string &t) { return s.size() < t.size(); };
    auto ends = std::minmax_element(w.begin(), w.end(), shorter);
    std::printf("%s %s %s %s\n", ends.first->c_str(), ends.second->c_str(), std::max_element(w.begin(), w.end(), shorter)->c_str(), std::min_element(w.begin(), w.end(), shorter)->c_str());
    std::printf("%d\n", std::max_element(w.begin(), w.begin()) == w.begin());
    random_order("lehmer", Lehmer()); random_order("bytes", Bytes()); random_order("words", Words()); random_order("wide", Wide()); random_order("dice", Dice());
    return 0;
}
`,
    }),
    tut({
        id: "t_constexpr_lambdas", stage: 11, status: "supported", title: "T161: Lambdas in constant expressions",
        code: c`#include <cstdio>
constexpr int direct = [](int a, int b) { return a * 10 + b; }(3, 4);
static_assert(direct == 34, "called at once");
constexpr auto twice = [](int n) { return 2 * n; };
static_assert(twice(8) == 16, "named");
constexpr auto generic = [](auto a, auto b) { return a < b; };
static_assert(generic(1, 2.5) && !generic('b', 'a'), "generic");
template <typename F>
constexpr int apply(F f, int n) { return f(n) + 1; }
static_assert(apply([](int n) { return n * n; }, 5) == 26, "passed");
template <typename F>
constexpr int apply_ref(const F &f, int n) { return f(n) + f(n + 1); }
static_assert(apply_ref(twice, 3) == 14, "by reference");
constexpr auto add(int k) { return [k](int n) { return n + k; }; }
static_assert(add(4)(5) == 9, "captured");
constexpr auto add_four = add(4);
static_assert(add_four(1) == 5, "stored");
constexpr int counted(int n) {
    int calls = 0;
    auto step = [&calls](int k) { calls += k; return calls; };
    for (int i = 0; i < n; ++i) step(i);
    return step(100);
}
static_assert(counted(4) == 106, "changes a local");
constexpr int twisted(int n) {
    auto times = [n](int k) mutable { n *= k; return n; };
    return times(2) + times(3);
}
static_assert(twisted(5) == 40, "changes its own copy");
constexpr int (*pointer)(int) = [](int n) { return n - 1; };
static_assert(pointer(3) == 2, "pointer");
constexpr auto explicit_one = [](int n) constexpr -> long { return n; };
static_assert(sizeof(explicit_one(1)) == sizeof(long), "explicit");
struct Table {
    int v[4];
    constexpr int sum() const { auto at = [this](int i) { return v[i]; }; return at(0) + at(1) + at(2) + at(3); }
};
static_assert(Table{{1, 2, 3, 4}}.sum() == 10, "this");
int main() {
    int sized[twice(3)] = {1};
    int k = 7;
    auto run = [k](int n) { std::printf("%d ", n); return n + k; }; /* not constant, and that is fine */
    std::printf("%d %d %d\n", run(2), (int)(sizeof(sized) / sizeof(int)), counted(k));
    return 0;
}
`,
    }),
    tut({
        id: "t_lambda_pointers", stage: 11, status: "supported", title: "T162: Generic lambdas as function pointers, unary plus and lambda specifiers",
        code: c`#include <cstdio>
template <typename F> void show(F f) { std::printf("%d\n", (int)f(3)); }
int main() {
    int (*g)(int) = [](auto x) { return x + 1; };
    auto h = [](auto x) -> bool { return x > 2; };
    bool (*b)(double) = h;
    auto i = [](auto x) constexpr noexcept -> long { return x * 2; };
    static_assert(i(4) == 8 && h(3) && !h(1), "explicit result");
    std::printf("%d %d %d\n", g(1), b(1.5), b(2.5));
    show(h); show(i); show(+[](int x) { return x * 3; });
    auto counter = [n = 0]() mutable { return ++n; };
    counter();
    std::printf("%d\n", counter());
    return 0;
}
`,
    }),
    tut({
        id: "t_algo_no_memory", stage: 11, status: "supported", title: "T163: stable_sort, inplace_merge and stable_partition without spare memory",
        code: c`#include <algorithm>
#include <cstdio>
#include <new>
#include <vector>
static int refused = 0;
void *operator new(std::size_t, const std::nothrow_t &) noexcept { ++refused; return nullptr; }
void *operator new(std::size_t, std::align_val_t, const std::nothrow_t &) noexcept { ++refused; return nullptr; }
struct Item {
    int key, place;
    bool operator<(const Item &o) const { return key < o.key; }
};
static std::vector<Item> items(int n, int keys) {
    std::vector<Item> v;
    unsigned seed = 17u + (unsigned)n;
    for (int i = 0; i < n; ++i) {
        seed = seed * 1103515245u + 12345u;
        v.push_back(Item{(int)(seed >> 16) % keys, i});
    }
    return v;
}
static unsigned hash(const std::vector<Item> &v) {
    unsigned h = 0;
    for (const Item &i : v) h = h * 31u + (unsigned)(i.key * 1000 + i.place);
    return h;
}
int main() {
    const int sizes[] = {0, 1, 2, 3, 15, 16, 17, 40, 129, 1000};
    for (int n : sizes) {
        std::vector<Item> a = items(n, 9), b = items(n, 200), c = items(n, 9);
        std::stable_sort(a.begin(), a.end());
        std::stable_sort(b.begin(), b.end(), [](const Item &x, const Item &y) { return y < x; });
        auto split = std::stable_partition(c.begin(), c.end(), [](const Item &i) { return i.key % 2 == 0; });
        int even = (int)(split - c.begin());
        std::printf("%d: %u %u %u %d\n", n, hash(a), hash(b), hash(c), even);
        std::vector<Item> d = items(n, 30);
        std::stable_sort(d.begin(), d.begin() + n / 3);
        std::stable_sort(d.begin() + n / 3, d.end());
        std::inplace_merge(d.begin(), d.begin() + n / 3, d.end());
        std::printf("%u %d\n", hash(d), (int)std::is_sorted(d.begin(), d.end()));
    }
    std::vector<int> l = {1, 4, 6, 9, 2, 3, 7, 8};
    std::inplace_merge(l.begin(), std::next(l.begin(), 4), l.end());
    for (int x : l) std::printf("%d ", x);
    std::stable_partition(l.begin(), l.end(), [](int x) { return x % 3 == 0; });
    for (int x : l) std::printf("%d ", x);
    std::printf("%d\n", refused > 0);
    return 0;
}
`,
    }),
    tut({
        id: "t_numeric_all", stage: 11, status: "supported", title: "T164: Every <numeric> function, gcd and lcm in constants and with mixed types",
        code: c`#include <cstdint>
#include <cstdio>
#include <iterator>
#include <limits>
#include <numeric>
#include <string>
#include <type_traits>
#include <vector>
static_assert(std::gcd(12, 18) == 6 && std::gcd(-12, 18) == 6 && std::gcd(0, -7) == 7 && std::gcd(0, 0) == 0, "gcd");
static_assert(std::lcm(4, 6) == 12 && std::lcm(-4, 6) == 12 && std::lcm(0, 6) == 0, "lcm");
static_assert(std::is_same<decltype(std::gcd(1, 2L)), long>::value, "common type");
static_assert(std::is_same<decltype(std::gcd((short)1, (short)2)), short>::value, "short");
static_assert(std::is_same<decltype(std::lcm(1, 2u)), unsigned>::value, "unsigned");
static_assert(std::gcd(std::numeric_limits<std::int64_t>::min() + 1, std::int64_t(14)) == 7, "near the smallest");
static_assert(std::gcd(-6, 4u) == 2u && std::lcm(-6, 4u) == 12u, "mixed signs");
template <typename C> void show(const char *name, const C &c) {
    std::printf("%s:", name);
    for (const auto &x : c) std::printf(" %g", (double)x);
    std::printf("\n");
}
int main() {
    std::vector<int> v = {3, 1, 4, 1, 5, 9, 2, 6};
    std::vector<int> w(8), out;
    auto times = [](auto a, auto b) { return a * b; };
    auto square = [](int x) { return x * x; };
    auto minus = [](int a, int b) { return a - b; };
    std::iota(w.begin(), w.end(), -2);
    show("iota", w);
    char letters[6] = {};
    std::iota(letters, letters + 5, 'a');
    std::printf("%s\n", letters);
    std::printf("%d %g %d\n", std::accumulate(v.begin(), v.end(), 0), std::accumulate(v.begin(), v.end(), 0.5),
                std::accumulate(v.begin(), v.end(), 1, times));
    std::vector<double> halves = {0.5, 1.5, 2.5};
    std::printf("%d %g\n", std::accumulate(halves.begin(), halves.end(), 0), std::accumulate(halves.begin(), halves.end(), 0.0));
    std::vector<std::string> words = {"num", "er", "ic"};
    std::printf("%s\n", std::accumulate(words.begin(), words.end(), std::string("<")).c_str());
    std::printf("%s\n", std::accumulate(words.rbegin(), words.rend(), std::string(),
        [](const std::string &a, const std::string &b) { return a.empty() ? b : a + "-" + b; }).c_str());
    std::printf("%d %d\n", std::inner_product(v.begin(), v.end(), w.begin(), 0),
                std::inner_product(v.begin(), v.end(), w.begin(), 100, minus, [](int a, int b) { return a > b; }));
    std::printf("%d %d %d\n", std::reduce(v.begin(), v.end()), std::reduce(v.begin(), v.end(), 10),
                std::reduce(v.begin(), v.end(), 1, times));
    std::printf("%d %d %d\n", std::transform_reduce(v.begin(), v.end(), w.begin(), 0),
                std::transform_reduce(v.begin(), v.end(), 0, [](int a, int b) { return a + b; }, square),
                std::transform_reduce(v.begin(), v.end(), w.begin(), 1, times, [](int a, int b) { return a == b ? 2 : 1; }));
    out.clear(); std::partial_sum(v.begin(), v.end(), std::back_inserter(out)); show("partial_sum", out);
    out.clear(); std::partial_sum(v.begin(), v.end(), std::back_inserter(out), times); show("partial_product", out);
    std::vector<int> back = v;
    std::partial_sum(back.begin(), back.end(), back.begin());
    std::printf("%d\n", (int)(std::adjacent_difference(back.begin(), back.end(), back.begin()) - back.begin()));
    show("in place", back);
    out.clear(); std::adjacent_difference(v.begin(), v.end(), std::back_inserter(out), [](int a, int b) { return a * 10 + b; });
    show("adjacent", out);
    out.clear(); std::inclusive_scan(v.begin(), v.end(), std::back_inserter(out)); show("inclusive", out);
    out.clear(); std::inclusive_scan(v.begin(), v.end(), std::back_inserter(out), times); show("inclusive op", out);
    out.clear(); std::inclusive_scan(v.begin(), v.end(), std::back_inserter(out), times, 2); show("inclusive init", out);
    out.clear(); std::exclusive_scan(v.begin(), v.end(), std::back_inserter(out), 100); show("exclusive", out);
    out.clear(); std::exclusive_scan(v.begin(), v.end(), std::back_inserter(out), 1, times); show("exclusive op", out);
    std::vector<double> d;
    std::exclusive_scan(v.begin(), v.end(), std::back_inserter(d), 0.25); show("exclusive double", d);
    out.clear(); std::transform_inclusive_scan(v.begin(), v.end(), std::back_inserter(out), times, square); show("t inclusive", out);
    out.clear(); std::transform_inclusive_scan(v.begin(), v.end(), std::back_inserter(out), minus, square, 50); show("t inclusive init", out);
    out.clear(); std::transform_exclusive_scan(v.begin(), v.end(), std::back_inserter(out), 7, minus, square); show("t exclusive", out);
    back = v; std::exclusive_scan(back.begin(), back.end(), back.begin(), 0); show("exclusive in place", back);
    back = v; std::inclusive_scan(back.begin(), back.end(), back.begin()); show("inclusive in place", back);
    back = v; std::transform_exclusive_scan(back.begin(), back.end(), back.begin(), 0, minus, square); show("t in place", back);
    int *none = nullptr;
    std::printf("%d %d %d %d\n", std::accumulate(none, none, 4), std::reduce(none, none),
                (int)(std::partial_sum(none, none, none) == none), (int)(std::exclusive_scan(none, none, none, 1) == none));
    std::printf("%lld %u %d\n", std::gcd(1LL << 40, 6000000), std::lcm(65535u, 65537u), (int)std::gcd((signed char)-120, (signed char)96));
    return 0;
}
`,
    }),
    tut({
        id: "t_numeric_copies", stage: 11, status: "supported", title: "T165: Copies and moves made by the <numeric> functions, and input iterators",
        code: c`#include <cstdio>
#include <numeric>
#include <vector>
/* Prints what every function does to its values: c copies, m moves, = assignments. */
static bool loud = false;
struct Num {
    int n;
    Num(int k = 0) : n(k) {}
    Num(const Num &o) : n(o.n) { if (loud) std::printf("c%d ", n); }
    Num(Num &&o) : n(o.n) { o.n = -1; if (loud) std::printf("m%d ", n); }
    Num &operator=(const Num &o) { n = o.n; if (loud) std::printf("=c%d ", n); return *this; }
    Num &operator=(Num &&o) { n = o.n; o.n = -1; if (loud) std::printf("=m%d ", n); return *this; }
    Num &operator++() { ++n; if (loud) std::printf("+%d ", n); return *this; }
};
static Num operator+(const Num &a, const Num &b) { return Num(a.n + b.n); }
static Num operator-(const Num &a, const Num &b) { return Num(a.n - b.n); }
static Num operator*(const Num &a, const Num &b) { return Num(a.n * b.n); }
template <typename F> void trace(const char *name, F f) {
    std::vector<Num> in, out(3);
    in.reserve(3);
    in.emplace_back(2); in.emplace_back(3); in.emplace_back(4);
    std::printf("%s: ", name);
    loud = true;
    f(in, out);
    loud = false;
    std::printf("|");
    for (const Num &n : in) std::printf(" %d", n.n);
    std::printf(" |");
    for (const Num &n : out) std::printf(" %d", n.n);
    std::printf("\n");
}
using V = std::vector<Num>;
/* Reads each element once only, as from a stream. */
struct Reader {
    using iterator_category = std::input_iterator_tag;
    using value_type = int;
    using difference_type = int;
    using pointer = const int *;
    using reference = int;
    int *at;
    int operator*() const { return *at; }
    Reader &operator++() { ++*at; return *this; }
    Reader operator++(int) { Reader r = *this; ++*at; return r; }
    bool operator==(const Reader &o) const { return *at >= *o.at; }
    bool operator!=(const Reader &o) const { return *at < *o.at; }
};
int main() {
    trace("accumulate", [](V &i, V &) { std::accumulate(i.begin(), i.end(), Num(1)); });
    trace("accumulate op", [](V &i, V &) { std::accumulate(i.begin(), i.end(), Num(1), [](const Num &a, const Num &b) { return a * b; }); });
    trace("inner_product", [](V &i, V &o) { std::inner_product(i.begin(), i.end(), o.begin(), Num(1)); });
    trace("partial_sum", [](V &i, V &o) { std::partial_sum(i.begin(), i.end(), o.begin()); });
    trace("adjacent_difference", [](V &i, V &o) { std::adjacent_difference(i.begin(), i.end(), o.begin()); });
    trace("iota", [](V &, V &o) { std::iota(o.begin(), o.end(), Num(5)); });
    trace("reduce", [](V &i, V &) { std::reduce(i.begin(), i.end(), Num(1)); });
    trace("transform_reduce", [](V &i, V &o) { std::transform_reduce(i.begin(), i.end(), o.begin(), Num(1)); });
    trace("inclusive_scan", [](V &i, V &o) { std::inclusive_scan(i.begin(), i.end(), o.begin()); });
    trace("exclusive_scan", [](V &i, V &o) { std::exclusive_scan(i.begin(), i.end(), o.begin(), Num(1)); });
    trace("transform_inclusive_scan", [](V &i, V &o) {
        std::transform_inclusive_scan(i.begin(), i.end(), o.begin(), [](const Num &a, const Num &b) { return a + b; },
                                      [](const Num &a) { return a * a; });
    });
    trace("transform_exclusive_scan", [](V &i, V &o) {
        std::transform_exclusive_scan(i.begin(), i.end(), o.begin(), Num(1), [](const Num &a, const Num &b) { return a + b; },
                                      [](const Num &a) { return a * a; });
    });
    int from = 1, to = 6, sums[5];
    int *end = std::partial_sum(Reader{&from}, Reader{&to}, sums);
    std::printf("%d %d %d\n", (int)(end - sums), sums[0], sums[4]);
    from = 1;
    std::printf("%d\n", std::accumulate(Reader{&from}, Reader{&to}, 0));
    from = 1;
    std::printf("%d\n", std::reduce(Reader{&from}, Reader{&to}));
    return 0;
}
`,
    }),
    tut({
        id: "t_functional_objects", stage: 11, status: "supported", title: "T166: Operator objects, invoke, mem_fn, not_fn and reference wrappers",
        code: c`#include <algorithm>
#include <cstdio>
#include <functional>
#include <string>
#include <type_traits>
#include <vector>
static_assert(std::plus<int>()(2, 3) == 5 && std::minus<>()(7, 2.5) == 4.5 && std::multiplies<long>()(4, 5) == 20, "numbers");
static_assert(std::divides<>()(7, 2) == 3 && std::modulus<int>()(7, 4) == 3 && std::negate<>()(3) == -3, "numbers");
static_assert(std::equal_to<>()(1, 1.0) && std::not_equal_to<int>()(1, 2) && std::less<>()(1, 2L), "order");
static_assert(std::greater<int>()(2, 1) && std::less_equal<>()(2, 2) && !std::greater_equal<>()(1, 2), "order");
static_assert(std::logical_and<bool>()(true, true) && std::logical_or<>()(0, 4) && std::logical_not<>()(0), "logic");
static_assert(std::bit_and<int>()(6, 3) == 2 && std::bit_or<>()(6, 3) == 7 && std::bit_xor<>()(6, 3) == 5, "bits");
static_assert(std::bit_not<>()(0) == -1 && std::bit_not<int>()(5) == -6, "bits");
static_assert(std::is_same<decltype(std::plus<>()(1, 2.0)), double>::value, "result");
static_assert(std::is_same<std::less<int>::first_argument_type, int>::value, "types");
static_assert(std::is_same<std::less<int>::result_type, bool>::value && std::is_same<std::negate<char>::argument_type, char>::value, "types");
static_assert(std::is_same<std::plus<>::is_transparent, void>::value, "transparent");
static_assert(std::is_invocable<std::plus<>, int, int>::value && !std::is_invocable<std::plus<>, int, std::string>::value, "fits");
struct Point {
    int x, y;
    int sum(int k) const { return x + y + k; }
    int &first() & { return x; }
    void move(int d) { x += d; }
    virtual int kind() const { return 1; }
    Point(int a, int b) : x(a), y(b) {}
};
struct Point3 : Point {
    Point3() : Point(8, 9) {}
    int kind() const override { return 3; }
};
struct Even {
    using argument_type = int;
    bool operator()(int n) const { return n % 2 == 0; }
};
struct Kind {
    const char *operator()(int) & { return "&"; }
    const char *operator()(int) const & { return "const &"; }
    const char *operator()(int) && { return "&&"; }
};
struct Flag {
    bool operator()() & { std::printf("lvalue "); return true; }
    bool operator()() const & { std::printf("const "); return true; }
    bool operator()() && { std::printf("rvalue "); return true; }
};
static int add(int a, int b) { return a + b; }
template <typename T> void grow(T n) { ++n; }
int main() {
    Point p(3, 4);
    Point3 q;
    const Point c(1, 2);
    std::printf("%d %d %d %d\n", std::invoke(add, 1, 2), std::invoke(&add, 3, 4), std::invoke(&Point::sum, p, 10), std::invoke(&Point::sum, &p, 20));
    std::invoke(&Point::x, p) = 30;
    std::invoke(&Point::move, std::ref(p), 5);
    std::printf("%d %d %d %d\n", p.x, std::invoke(&Point::y, &c), std::invoke(&Point::kind, q), std::invoke(&Point::x, q));
    Kind k;
    std::printf("%s %s %s\n", std::invoke(k, 1), std::invoke(static_cast<const Kind &>(k), 1), std::invoke(Kind(), 1));
    auto sum = std::mem_fn(&Point::sum);
    auto y = std::mem_fn(&Point::y);
    auto kind = std::mem_fn(&Point::kind);
    y(p) = 44;
    std::printf("%d %d %d %d %d\n", sum(p, 1), sum(&q, 2), y(c), kind(q), kind(std::cref(static_cast<const Point &>(q))));
    std::vector<std::string> words = {"one", "", "three", ""};
    std::printf("%d\n", (int)std::count_if(words.begin(), words.end(), std::mem_fn(&std::string::empty)));
    std::vector<int> v = {5, 2, 8, 1, 4};
    std::sort(v.begin(), v.end(), std::greater<>());
    for (int n : v) std::printf("%d ", n);
    std::printf("%d %d\n", (int)std::count_if(v.begin(), v.end(), std::not_fn(Even())), (int)std::count_if(v.begin(), v.end(), std::not1(Even())));
    std::printf("%d\n", (int)std::not2(std::less<int>())(1, 2));
    auto no = std::not_fn(Flag());
    const auto &cno = no;
    std::printf("%d ", (int)no());
    std::printf("%d ", (int)cno());
    std::printf("%d\n", (int)std::move(no)());
    std::printf("%d %d\n", (int)std::not_fn(add)(0, 0), (int)std::not_fn(&Point::x)(c));
    int a = 1, b = 2;
    std::reference_wrapper<int> r = a;
    r.get() = 5;
    int &plain = r;
    r = b;
    ++r;
    std::printf("%d %d %d %d\n", a, b, plain, r + 0);
    grow(std::ref(a)); grow(std::ref(r)); grow(a);
    std::printf("%d %d\n", a, b);
    std::vector<std::reference_wrapper<int>> refs = {a, b, a};
    for (int &n : refs) n *= 2;
    std::printf("%d %d %d\n", a, b, std::ref(add)(5, 6));
    std::reference_wrapper guess(p);
    guess.get().x = 1;
    static_assert(std::is_same<decltype(guess), std::reference_wrapper<Point>>::value, "guide");
    static_assert(std::is_same<decltype(std::cref(a)), std::reference_wrapper<const int>>::value, "cref");
    static_assert(std::is_same<decltype(std::cref(r)), std::reference_wrapper<const int>>::value, "cref of ref");
    static_assert(std::is_same<std::reference_wrapper<Point>::type, Point>::value, "type");
    static_assert(!std::is_constructible<std::reference_wrapper<int>, int>::value, "no temporary");
    static_assert(!std::is_default_constructible<std::reference_wrapper<int>>::value, "no default");
    std::printf("%d %d %d\n", p.x, std::ref(sum)(p, 0), (int)std::is_trivially_copyable<std::reference_wrapper<int>>::value);
    std::printf("%d %d\n", (int)(std::hash<int>()(7) == 7), (int)(std::hash<double>()(0.0) == std::hash<double>()(-0.0)));
    return 0;
}
`,
    }),
    tut({
        id: "t_function_all", stage: 11, status: "supported", title: "T167: std::function: copies, moves, allocations, signatures and deduction guides",
        code: c`#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <new>
#include <string>
#include <type_traits>
#include <utility>
static int news = 0, alive = 0;
void *operator new(std::size_t n) { ++news; return std::malloc(n); }
void operator delete(void *p) noexcept { std::free(p); }
void operator delete(void *p, std::size_t) noexcept { std::free(p); }
/* Says what happens to it. */
struct Loud {
    int n;
    explicit Loud(int k) : n(k) { ++alive; }
    Loud(const Loud &o) : n(o.n) { ++alive; std::printf("copy "); }
    Loud(Loud &&o) : n(o.n) { ++alive; o.n = -1; std::printf("move "); }
    ~Loud() { --alive; }
    int operator()(int k) { return n += k; }
};
struct Base { virtual ~Base() {} virtual int id() const { return 1; } };
struct Derived : Base { int id() const override { return 2; } };
struct Counter { int n = 0; int next(int k) { return n += k; } };
static int twice(int n) { return 2 * n; }
static int over(int) { return 1; }
static int over(double) { return 2; }
static void nothing() { std::printf("nothing\n"); }
static int &pick(int &a, int &b) { return a > b ? a : b; }
static int which(const std::function<void(int)> &) { return 1; }
static int which(const std::function<void(const char *)> &) { return 2; }
using F = std::function<int(int)>;
static_assert(std::is_same<F::result_type, int>::value && std::is_same<F::argument_type, int>::value, "types");
static_assert(std::is_same<std::function<char(int, long)>::second_argument_type, long>::value, "types");
static_assert(!std::is_constructible<F, int>::value && !std::is_constructible<F, void (*)(int)>::value, "must be callable");
static_assert(std::is_constructible<std::function<void(int)>, int (*)(int)>::value, "result dropped");
static_assert(!std::is_constructible<F, int (*)(std::string)>::value, "wrong argument");
static_assert(sizeof(F) == 24, "size");
int main() {
    F empty, null = nullptr, from_null = static_cast<int (*)(int)>(nullptr), from_empty = std::function<int(long)>();
    std::printf("%d %d %d %d %d\n", (int)(bool)empty, (int)(null == nullptr), (int)(nullptr != from_null), (int)(bool)from_empty, (int)(empty != nullptr));
    int (Counter::*no_member)(int) = nullptr;
    std::printf("%d\n", (int)(bool)std::function<int(Counter &, int)>(no_member));
    {
        F f = Loud(10);
        std::printf("| made\n");
        F g = f;
        std::printf("| copied\n");
        F h = std::move(f);
        std::printf("| moved %d\n", (int)(bool)f);
        std::printf("%d %d %d\n", g(1), h(2), h(3));
        f = g;
        std::printf("| assigned %d\n", f(100));
        f = std::move(h);
        std::printf("| move assigned %d %d\n", f(0), (int)(bool)h);
        f.swap(g);
        std::swap(f, h);
        std::printf("| swapped %d %d %d\n", g(0), h(0), (int)(bool)f);
        g = nullptr;
        Loud l(7);
        g = l;
        std::printf("| from lvalue\n");
        g = std::ref(l);
        g(3);
        std::printf("| by reference %d\n", l.n);
        h = *&h;
        std::printf("| self %d\n", h(0));
        std::printf("%d\n", alive);
    }
    std::printf("%d\n", alive);
    int a = 1, b = 2, c = 3, before = news;
    F small = [&a, &b, &c](int k) { return a + b + c + k; };
    F again = small, pointer = twice;
    F shared = std::move(small);
    std::printf("%d %d %d %d %d\n", again(1), pointer(4), shared(2), (int)(bool)small, news - before);
    int big[10] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    before = news;
    F large = [big](int k) { return big[k]; };
    std::printf("%d %d\n", large(9), news - before);
    std::function<int(double)> converts = twice;
    std::function<void(int)> drops = twice;
    std::function<const Base *()> covariant = []() { static Derived d; return &d; };
    std::function<int &(int &, int &)> reference = pick;
    drops(1);
    reference(a, b) = 50;
    std::printf("%d %d %d\n", converts(2.9), covariant()->id(), b);
    std::function<void()> f0 = nothing;
    f0();
    std::function<int(std::unique_ptr<int>, std::string &&, const std::string &)> forwards =
        [](std::unique_ptr<int> p, std::string s, const std::string &t) { return *p + (int)s.size() * 10 + (int)t.size() * 100; };
    std::printf("%d\n", forwards(std::unique_ptr<int>(new int(5)), "abc", std::string("wxyz")));
    Counter counter;
    std::function<int(Counter &, int)> method = &Counter::next;
    std::function<int(Counter *, int)> by_pointer = &Counter::next;
    std::function<int(const Counter &)> field = &Counter::n;
    method(counter, 5); by_pointer(&counter, 6);
    std::printf("%d\n", field(counter));
    std::function<int(int)> chosen = static_cast<int (*)(int)>(over);
    std::function<int(double)> other = static_cast<int (*)(double)>(over);
    std::printf("%d %d %d %d\n", chosen(1), other(1), which([](int) {}), which([](const char *) {}));
    std::function g1 = twice;
    std::function g2 = [](int x, double y) { return x * y; };
    std::function g3 = [n = 0]() mutable { return ++n; };
    std::function g4 = std::plus<int>();
    static_assert(std::is_same<decltype(g1), F>::value && std::is_same<decltype(g2), std::function<double(int, double)>>::value, "guides");
    static_assert(std::is_same<decltype(g3), std::function<int()>>::value, "guides");
    static_assert(std::is_same<decltype(g4), std::function<int(const int &, const int &)>>::value, "guides");
    g3();
    std::printf("%d %g %d %d\n", g1(3), g2(3, 0.5), g3(), g4(1, 2));
    std::function<int(int)> fib = [&fib](int n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); };
    std::function<std::function<int(int)>(int)> adder = [](int n) { return [n](int k) { return n + k; }; };
    std::printf("%d %d\n", fib(15), adder(3)(4));
    std::string text = "captured text that is long";
    std::function<std::string()> get = [text] { return text; };
    std::function<std::string()> get2 = get;
    get = nullptr;
    std::printf("%s\n", get2().c_str());
    return 0;
}
`,
    }),
    tut({
        id: "t_functional_searchers", stage: 11, status: "supported", title: "T168: default_searcher, boyer_moore_searcher and boyer_moore_horspool_searcher",
        code: c`#include <algorithm>
#include <cctype>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>
struct SameLetter {
    bool operator()(char a, char b) const { return std::tolower((unsigned char)a) == std::tolower((unsigned char)b); }
};
struct LetterHash {
    std::size_t operator()(char c) const { return (std::size_t)std::tolower((unsigned char)c) % 5; }
};
template <typename S>
void find_all(const char *name, const std::string &text, const S &searcher) {
    std::printf("%s:", name);
    auto it = text.begin();
    for (;;) {
        auto hit = searcher(it, text.end());
        if (hit.first == text.end()) break;
        std::printf(" %d-%d", (int)(hit.first - text.begin()), (int)(hit.second - text.begin()));
        it = hit.first + 1;
    }
    std::printf(" %d\n", (int)(std::search(text.begin(), text.end(), searcher) - text.begin()));
}
int main() {
    const std::string text = "abracadabra ABRA cabra abababab";
    for (const char *p : {"abra", "a", "abab", "bra ", "xyz", "abababab", "ABRA", "abracadabra ABRA cabra abababab and more"}) {
        const std::string pattern = p;
        find_all("default", text, std::default_searcher(pattern.begin(), pattern.end()));
        find_all("boyer_moore", text, std::boyer_moore_searcher(pattern.begin(), pattern.end()));
        find_all("horspool", text, std::boyer_moore_horspool_searcher(pattern.begin(), pattern.end()));
        find_all("default same", text, std::default_searcher(pattern.begin(), pattern.end(), SameLetter()));
        find_all("boyer same", text, std::boyer_moore_searcher(pattern.begin(), pattern.end(), LetterHash(), SameLetter()));
        find_all("horspool same", text, std::boyer_moore_horspool_searcher(pattern.begin(), pattern.end(), LetterHash(), SameLetter()));
    }
    const std::string none;
    auto hit = std::boyer_moore_searcher(none.begin(), none.end())(text.begin(), text.end());
    auto hit2 = std::boyer_moore_horspool_searcher(none.begin(), none.end())(text.begin(), text.end());
    std::printf("%d %d %d %d\n", (int)(hit.first == text.begin()), (int)(hit.second == text.begin()),
                (int)(hit2.first == text.begin()), (int)(hit2.second == text.begin()));
    /* every short pattern over two letters, in a long text */
    std::vector<int> digits;
    unsigned seed = 5;
    for (int i = 0; i < 2000; ++i) { seed = seed * 1103515245u + 12345u; digits.push_back((seed >> 20) & 1 ? 1000 : -7); }
    long total = 0;
    int wrong = 0;
    for (int size = 1; size <= 9; ++size) {
        for (int bits = 0; bits < (1 << size); ++bits) {
            std::vector<int> pattern;
            for (int i = 0; i < size; ++i) pattern.push_back(bits >> i & 1 ? 1000 : -7);
            auto plain = std::search(digits.begin(), digits.end(), pattern.begin(), pattern.end());
            std::boyer_moore_searcher moore(pattern.begin(), pattern.end());
            auto copy = moore;
            auto a = copy(digits.begin(), digits.end());
            auto b = std::boyer_moore_horspool_searcher(pattern.begin(), pattern.end())(digits.begin(), digits.end());
            wrong += a.first != plain || b.first != plain;
            total += plain - digits.begin();
        }
    }
    std::printf("%ld %d\n", total, wrong);
    return 0;
}
`,
    }),
    tut({
        id: "t_class_to_function", stage: 11, status: "supported", title: "T169: Classes that convert to a function or an object, and function type arguments",
        code: c`#include <cstdio>
#include <string>
template <typename S> struct Sig;
template <typename R, typename... A> struct Sig<R(A...)> { static constexpr int count = sizeof...(A); };
struct Base { int n = 1; };
template <typename M, typename C> int shape(M C::*) { return sizeof(C); }
template <typename T> struct Hold {
    T *at;
    static T &lvalue(T &x) { return x; }
    static void lvalue(T &&) = delete;
    template <typename U, typename = decltype(lvalue(std::declval<U>()))> Hold(U &&x) : at(std::addressof(lvalue(std::forward<U>(x)))) {}
    operator T &() const { return *at; }
};
static int add(int a, int b) { return a + b; }
template <typename T> Hold<T> hold(T &x) { return Hold<T>(x); }
int main() {
    std::printf("%d %d %d\n", Sig<const Base *()>::count, Sig<int &(int &, int &)>::count, Sig<const char *(const Base &)>::count);
    std::printf("%d\n", Sig<unsigned long()>::count + Sig<Base()>::count + Sig<Base *(*(int))>::count);
    std::printf("%d\n", (int)(shape(&std::string::empty) == sizeof(std::string)));
    int a = 1;
    Hold<int> h = hold(a);
    ++h; h++; --h; +h;
    std::printf("%d %d\n", a, h--);
    std::printf("%d %d\n", a, (*hold(add).at)(3, 4));
    std::printf("%d\n", hold(add)(5, 6));
    return 0;
}
`,
    }),
    tut({
        id: "t_member_pointer_names", stage: 11, status: "supported", title: "T170: Member pointers of nested, templated and later defined classes",
        code: c`#include <cstdio>
#include <string>
#include <vector>
namespace shop {
struct Item {
    int price = 5;
    static int sold;
    static int table[3];
    static int twice(int x) { return 2 * x; }
    int with_tax(int t) const { return price + t; }
    struct Tag { int code = 9; int next() { return ++code; } };
};
int Item::sold = 7;
int Item::table[3] = { 1, 2, 3 };
template <typename T> struct Crate { T held; T get() const { return held; } struct Lid { T mark; }; };
}
struct Later;
int Later::*pending = nullptr;
struct Later { int a = 1, b = 2; };
template <typename T> int read(const T &t, int T::Tag::*m) { typename T::Tag tag; (void)t; return tag.*m; }
template <typename T> T held_of(const shop::Crate<T> &c, T shop::Crate<T>::*m) { return c.*m; }
template <typename R, typename C> R ask(const C &c, R (C::*f)() const) { return (c.*f)(); }
struct Ref {
    int &r;
    operator int &() const { return r; }
};
struct Name { std::string s; Name(std::string (*make)(std::string)) : s(make("x")) {} };
static std::string twice(std::string s) { return s + s; }
int main() {
    shop::Item item;
    int shop::Item::*price = &shop::Item::price;
    int (shop::Item::*tax)(int) const = &shop::Item::with_tax;
    std::printf("%d %d\n", item.*price, (item.*tax)(3));
    int *sold = &shop::Item::sold;
    int *second = &shop::Item::table[1];
    int (*fn)(int) = &shop::Item::twice;
    std::printf("%d %d %d\n", *sold, *second, fn(21));
    int shop::Item::Tag::*code = &shop::Item::Tag::code;
    int (shop::Item::Tag::*next)() = &shop::Item::Tag::next;
    shop::Item::Tag tag;
    std::printf("%d %d %d\n", tag.*code, (tag.*next)(), read(item, &shop::Item::Tag::code));
    shop::Crate<int> crate{ 4 };
    int shop::Crate<int>::*held = &shop::Crate<int>::held;
    int (shop::Crate<int>::*get)() const = &shop::Crate<int>::get;
    double shop::Crate<double>::Lid::*mark = &shop::Crate<double>::Lid::mark;
    shop::Crate<double>::Lid lid{ 2.5 };
    std::printf("%d %d %d %.1f\n", crate.*held, (crate.*get)(), held_of(crate, held), lid.*mark);
    pending = &Later::b;
    Later later;
    std::printf("%d\n", later.*pending);
    std::string s = "four";
    std::vector<int> v = { 1, 2, 3 };
    std::printf("%d %d %d\n", (int)ask(s, &std::string::size), (int)ask(v, &std::vector<int>::empty), (int)ask(v, &std::vector<int>::size));
    int n = 10;
    Ref r{ n };
    r += 5; r -= 1; r *= 2; r <<= 1;
    int before = r++;
    int after = ++r;
    std::printf("%d %d %d\n", before, after, n);
    std::printf("%s\n", Name(twice).s.c_str());
    return 0;
}
`,
    }),
    tut({
        id: "t_ref_qualified_operator_templates", stage: 11, status: "supported", title: "T171: Member templates with & and &&, and function template instances in ?:",
        code: c`#include <cstdio>
#include <utility>
struct Which {
    template <typename... A> const char *operator()(A &&...) & { return "&"; }
    template <typename... A> const char *operator()(A &&...) const & { return "const &"; }
    template <typename... A> const char *operator()(A &&...) && { return "&&"; }
    template <typename... A> const char *operator()(A &&...) const && { return "const &&"; }
    template <typename T> auto name(T) & -> decltype(T()) { std::printf("[&]"); return T(); }
    template <typename T> auto name(T) const & -> decltype(T()) { std::printf("[const &]"); return T(); }
    template <typename T> auto name(T) && -> decltype(T()) { std::printf("[&&]"); return T(); }
};
template <typename T> T *clone(const T *p) { return new T(*p); }
template <typename T> int size_of(int n) { return n * (int)sizeof(T); }
template <typename T, bool Small> constexpr int (*pick)(int) = Small ? nullptr : size_of<T>;
template <typename T, bool Small> constexpr int (*kcip)(int) = Small ? size_of<T> : nullptr;
int main() {
    Which w;
    const Which c;
    std::printf("%s %s %s %s\n", w(), c(), std::move(w)(), std::move(c)());
    std::printf("%s %s %s %s\n", w(1), c(1, 2), Which()(3), static_cast<const Which &&>(c)(4));
    w.name(1); c.name(1); Which().name(1);
    std::printf("\n");
    std::printf("%d %d\n", pick<char, true> == nullptr, pick<int, false>(3));
    std::printf("%d %d\n", kcip<char, false> == nullptr, kcip<short, true>(3));
    int n = 5;
    int *(*f)(const int *) = n > 4 ? clone<int> : nullptr;
    int *q = f(&n);
    std::printf("%d\n", *q);
    delete q;
    return 0;
}
`,
    }),
    tut({
        id: "t_lambda_array_capture", stage: 11, status: "supported", title: "T172: Arrays captured by value in lambdas that are copied and moved",
        code: c`#include <cstdio>
#include <new>
#include <utility>
template <typename F> F *keep(F f) { return new F(std::move(f)); }
template <typename F> F *keep_copy(const F &f) { return new F(f); }
template <typename F> int run(F f, int k) { return f(k); }
struct Row { int v[4]; int operator()(int k) const { return v[k]; } };
int main() {
    int big[10] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    auto f = [big](int k) { return big[k]; };
    std::printf("%d\n", f(9));
    auto g = f;
    std::printf("%d\n", g(8));
    auto h = std::move(g);
    std::printf("%d\n", h(7));
    std::printf("%d\n", run(f, 6));
    std::printf("%d\n", (*keep_copy(f))(5));
    std::printf("%d\n", (*keep(f))(4));
    std::printf("%d\n", (*keep([big](int k) { return big[k]; }))(9));
    Row r{ { 1, 2, 3, 4 } };
    std::printf("%d %d\n", (*keep(r))(3), (*keep_copy(r))(2));
    return 0;
}
`,
    }),
    tut({
        id: "t_trailing_result_quals", stage: 11, status: "supported", title: "T173: Qualifiers before a trailing return type, and array variable templates",
        code: c`#include <cstdio>
#include <string>
#include <utility>
struct Loud {
    int id;
    Loud(int i = 0) : id(i) {}
    Loud(const Loud &o) : id(o.id + 100) {}
    ~Loud() { std::printf("~%d ", id); }
};
struct Box {
    std::string s = "abc";
    auto get() & -> std::string & { std::printf("& "); return s; }
    auto get() const & -> const std::string & { std::printf("const& "); return s; }
    auto get() && -> std::string && { std::printf("&& "); return std::move(s); }
    auto size() const noexcept -> int;
    auto twice() && noexcept(true) -> int;
    auto twice() & noexcept(true) -> int;
};
auto Box::size() const noexcept -> int { return (int)s.size(); }
auto Box::twice() && noexcept(true) -> int { return 2; }
auto Box::twice() & noexcept(true) -> int { return 1; }
auto plain(int x) noexcept -> long { return x; }
template <typename T> auto half(T x) noexcept(sizeof(T) > 2) -> decltype(x / 2) { return x / 2; }
template <typename T> constexpr T table[3] = { T(1), T(2), T(3) };
template <typename T> T grid[2][2] = { { T(1), T(2) }, { T(3), T(4) } };
template <typename T> int (*const handler)(T) = nullptr;
template <typename T> const int (&row)[3] = table<int>;
int main() {
    Box b;
    const Box c;
    b.get(); c.get(); Box().get();
    std::printf("%d %d %d %ld %g\n", c.size(), Box().twice(), b.twice(), plain(4), half(5.0));
    std::printf("%g %d %d\n", table<double>[2], grid<int>[1][0], (int)(handler<int> == nullptr));
    std::printf("%d\n", row<char>[1]);
    {
        Loud two[2] = { 1, 2 };
        std::string names[2] = { "a long enough string to need memory", "b" };
        const char word[] = "word";
        int grid2[2][3] = { { 1, 2, 3 }, { 4, 5, 6 } };
        auto f = [two, names, word, grid2](int k) { return two[k].id + (int)names[k].size() + word[k] + grid2[k][2]; };
        std::printf("%d %d\n", f(0), f(1));
        auto g = [=]() mutable { grid2[1][1] = 50; return grid2[1][1] + (int)sizeof(word); };
        std::printf("%d %d\n", g(), grid2[1][1]);
        auto r = [&two] { return two[1].id; };
        std::printf("%d\n", r());
    }
    std::printf("\n");
    return 0;
}
`,
    }),
    tut({
        id: "t_wide_format_details", stage: 11, status: "supported", title: "T174: Width, precision and mixed text with %ls and %lc",
        code: c`#include <clocale>
#include <cstdio>
#include <cwchar>
int main() {
    std::setlocale(LC_CTYPE, "C.UTF-8");
    const wchar_t *mixed = L"a\u00e9\u20ac\U0001F600z";
    for (int prec = 0; prec <= 12; ++prec) {
        char out[64];
        int n = std::snprintf(out, sizeof out, "%.*ls|", prec, mixed);
        std::printf("%d %s\n", n, out);
    }
    std::printf("[%12ls][%-12ls][%3lc][%-3lc]\n", mixed, mixed, L'\u00e9', L'\u20ac');
    std::printf("[%ls][%5ls][%.0ls]\n", L"", L"", L"abc");
    char cut[6];
    int n = std::snprintf(cut, sizeof cut, "%ls", L"abcdefgh");
    std::printf("%d %s\n", n, cut);
    std::printf("%c%c%5c%-5c| %s %.2s %5.1s|\n", 'a', 'b', 'c', 'd', "plain", "plain", "plain");
    std::printf("%d %ls %d %s %lc %g\n", 1, L"two", 3, "four", L'5', 6.5);
    wchar_t w[32];
    char s[32];
    n = std::sscanf("caf\u00e9 \u20ac7 x", "%ls %lc%s", w, w + 10, s);
    std::printf("%d %ls %d %lc %s\n", n, w, (int)std::wcslen(w), w[10], s);
    n = std::sscanf("abc123", "%l[a-z]%ls", w, w + 10);
    std::printf("%d %ls %ls\n", n, w, w + 10);
    n = std::sscanf("abcdef", "%3ls%2s", w, s);
    std::printf("%d %ls %s\n", n, w, s);
    n = std::sscanf("abcdef", "%3lc", w);
    std::printf("%d %d %d %d\n", n, w[0], w[1], w[2]);
    return 0;
}
`,
    }),
    tut({
        id: "t_scanf_fields", stage: 11, status: "supported", title: "T175: sscanf: every kind of field, partial numbers and failures",
        code: c`#include <cstdio>
#include <cstring>
#include <string>
static void whole(const char *text, const char *format) {
    int v = -77, used = -1;
    int n = std::sscanf(text, format, &v, &used);
    std::printf("'%s' '%s' -> %d %d %d\n", text, format, n, v, used);
}
static void real(const char *text, const char *format) {
    double v = -77;
    int used = -1;
    int n = std::sscanf(text, format, &v, &used);
    std::printf("'%s' '%s' -> %d %g %d\n", text, format, n, v, used);
}
int main() {
    for (const char *t : { "42", " -17x", "+5", "-", "+", "", "   ", "x", "0", "007", "0x1F", "0x", "0xg", "08", "12 34", "--3" }) {
        whole(t, "%d%n");
        whole(t, "%i%n");
        whole(t, "%x%n");
        whole(t, "%o%n");
        whole(t, "%u%n");
    }
    for (const char *t : { "123456", "-12345", "0x1234" }) {
        whole(t, "%2d%n");
        whole(t, "%3i%n");
        whole(t, "%1x%n");
    }
    for (const char *t : { "1.5", "-.5e1", ".", "-.", "1.", "1e5x", "100ergs", "1e+", "1e", "1e-2-", "inf", "-INFINITY", "infi", "in",
                           "nan", "NAN(12)", "nan(", "0x1.8p1", "0x", "0x.8", "0x1p", "1..2", "3,4", "", "e5", "00012.50" }) {
        real(t, "%lf%n");
        real(t, "%4lf%n");
    }
    int a = -1, b = -1, c = -1;
    std::printf("%d", std::sscanf("10:20:30", "%d:%d:%d", &a, &b, &c));
    std::printf(" %d %d %d\n", a, b, c);
    std::printf("%d", std::sscanf("10:20-30", "%d:%d:%d", &a, &b, &c));
    std::printf("%d %d\n", std::sscanf("5", "%*d %d", &a), std::sscanf("5 6", "%*d %d", &a));
    std::printf("%d %d %d\n", a, std::sscanf("abc", "abc%d", &b), std::sscanf("ab", "abc%d", &b));
    std::printf("%d %d %d\n", std::sscanf("50%", "%d%%%n", &a, &b), a, b);
    std::printf("%d %d\n", std::sscanf("50 %7", "%d%%%d", &a, &b), b);
    char s[40] = "", t[40] = "", ch = '?';
    std::printf("%d %s|%s|%c\n", std::sscanf("key = value;", "%[a-z] = %[^;]%c", s, t, &ch), s, t, ch);
    std::printf("%d %s|%s\n", std::sscanf("]x-y^z", "%[]x-]%[^z]", s, t), s, t);
    std::printf("%d\n", std::sscanf("abc", "%[0-9]", s));
    std::memset(s, 0, sizeof s);
    std::printf("%d %s\n", std::sscanf("ab cdef", "%5c", s), s);
    std::printf("%d\n", std::sscanf("ab", "%5c", s));
    short sh = 0; signed char hh = 0; long l = 0; long long ll = 0; std::size_t z = 0; unsigned char uc = 0;
    int n = std::sscanf("-300 -5 123456789 -1234567890123 77 200", "%hd %hhd %ld %lld %zu %hhu", &sh, &hh, &l, &ll, &z, &uc);
    std::printf("%d %d %d %ld %lld %zu %d\n", n, sh, hh, l, ll, z, uc);
    float f = 0; long double ld = 0; void *p = nullptr;
    n = std::sscanf("2.25 -3.5 0x10", "%f %Lf %p", &f, &ld, &p);
    std::printf("%d %g %g %d\n", n, f, (double)ld, (int)(std::size_t)p);
    std::string big = std::string(600, '0') + "42 " + "0." + std::string(700, '0') + "1e701";
    double d = 0;
    n = std::sscanf(big.c_str(), "%d %lf", &a, &d);
    std::printf("%d %d %g\n", n, a, d);
    long long at = 0; short at2 = 0;
    std::sscanf("abc def", "%*s%lln%*s%hn", &at, &at2);
    std::printf("%lld %d\n", at, at2);
    return 0;
}
`,
    }),
    tut({
        id: "t_strftime_weeks", stage: 11, status: "supported", title: "T176: strftime: week numbers around New Year, every field, small buffers",
        code: c`#include <cstdio>
#include <cstring>
#include <ctime>
#include <initializer_list>
int main() {
    char text[256];
    // the days around New Year, where week numbers and their years differ
    for (int year = 1999; year <= 2032; ++year) {
        std::tm first{};
        first.tm_year = year - 1900;
        first.tm_mday = 1;
        std::time_t start = std::mktime(&first);
        for (int day = -4; day <= 4; ++day) {
            std::time_t t = start + day * 86400LL + day * 3700LL;
            std::strftime(text, sizeof text, "%F %G %g %V %u %w %U %W %j", std::gmtime(&t));
            std::printf("%s\n", text);
        }
    }
    std::time_t t = 1234567890;
    std::tm when = *std::gmtime(&t);
    for (const char *f : { "%c", "%x", "%X", "%r", "%R", "%T", "%D", "%h", "%C", "%n%t|", "%%", "%EY %Od %Ex", "%z %Z", "plain", "",
                           "%Y%m%dT%H%M%S", "%e", "%I %p" }) {
        std::size_t n = std::strftime(text, sizeof text, f, &when);
        std::printf("'%s' %d '%s'\n", f, (int)n, text);
    }
    for (int hour = 0; hour < 24; ++hour) {
        when.tm_hour = hour;
        std::strftime(text, sizeof text, "%I%p ", &when);
        std::printf("%s", text);
    }
    std::printf("\n");
    for (int room = 1; room <= 14; ++room) {
        int n = (int)std::strftime(text, room, "%Y-%B", &when);
        std::printf("%d ", n);
        if (n) std::printf("%s ", text);
    }
    std::printf("\n");
    return 0;
}
`,
    }),
    tut({
        id: "t_scanf_stream", stage: 11, status: "supported", title: "T177: scanf calls that share lines, mixed with getchar and fgets",
        stdin: "1\n2\n3 2\n10 20 30\n40 50 60\nabc7def rest of line\nword\n a b c.\n1.5 2.5\n 3.25",
        code: c`#include <cstdio>
#include <vector>
int main() {
    int a = 0, b = 0, rows = 0, cols = 0;
    // one call takes values from two lines, and two calls share a line
    std::printf("%d ", std::scanf("%d %d", &a, &b));
    std::printf("%d %d next=%d\n", a, b, std::getchar());
    std::printf("%d ", std::scanf("%d%d", &rows, &cols));
    std::vector<int> m(rows * cols);
    for (int &x : m) std::scanf("%d", &x);
    for (int r = 0; r < rows; ++r) {
        int sum = 0;
        for (int c = 0; c < cols; ++c) sum += m[r * cols + c];
        std::printf("row %d ", sum);
    }
    // the character that ends a field stays in the stream
    char name[16], rest[32];
    std::printf("\n%d ", std::scanf("%15[a-z]", name));
    std::printf("%d ", std::scanf(" %15[a-z]", name));
    std::printf("%s '%c' ", name, std::getchar());
    std::fgets(rest, sizeof rest, stdin);
    std::printf("[%s]\n", rest);
    // a failed conversion leaves its input alone
    std::printf("%d ", std::scanf("%d", &a));
    std::printf("%d %s\n", std::scanf("%15s", name), name);
    char c = 0;
    int spaces = 0;
    std::getchar();
    while (std::scanf("%c", &c) == 1 && c != '.') spaces += c == ' ';
    std::printf("%d spaces\n", spaces);
    double x = 0, sum = 0;
    int n = 0, last = 0;
    while ((last = std::scanf("%lf", &x)) == 1) { sum += x; ++n; }
    std::printf("%d %.3f %d %d\n", n, sum, last, std::feof(stdin) != 0);
    std::printf("%d %d\n", std::scanf("%d", &a), std::scanf(" "));
    return 0;
}
`,
    }),
    // ---------------------------------------------------------------- Stage 12
    tut({
        id: "t_names_hide_templates", stage: 12, status: "supported", title: "T178: Variables and members that share a template's name",
        code: c`#include <cmath>
#include <cstdio>
#include <utility>
template <typename T> T limit(T v) { return v; }
template <int N> int scale(int v) { return v * N; }
struct Range {
    int limit = 4;
    static const int scale = 3;
    int count(int n) const {
        int hits = 0;
        for (int i = 0; i < n; ++i) if (limit < i) ++hits;
        return hits + (scale < n);
    }
};
int main() {
    int n = 3;
    for (int round = 0; round < n; ++round) std::printf("%d ", round);
    int floor = 2;
    if (floor < 5 && 7 > floor) std::printf("%d\n", floor);
    {
        int limit = 9;
        std::printf("%d ", limit < 10);
    }
    std::printf("%d %d %d\n", limit<int>(8), scale<2>(5), Range().count(8));
    auto check = [scale = 6](int v) { return scale < v; };
    std::printf("%d %d %.1f\n", check(7), check(6), std::round(2.6));
    return 0;
}
`,
    }),
    tut({
        id: "t_copies_when_used", stage: 12, status: "supported", title: "T179: Copy functions that are generated only when they are used",
        code: c`#include <cstdio>
#include <memory>
#include <utility>
#include <vector>
struct Tree {
    int key = 0;
    std::vector<std::unique_ptr<Tree>> kids;
};
struct Forest {
    std::vector<std::unique_ptr<Tree>> trees{ 2 };
    Forest() = default;
    Forest(Forest &&) = default;
    Forest &operator=(Forest &&) = default;
};
template <typename T> struct Loud {
    T value{};
    Loud() = default;
    Loud(const Loud &o) : value(o.value) { std::printf("copy "); }
    Loud &operator=(const Loud &o) { value = o.value; std::printf("assign "); return *this; }
};
struct Pair { Loud<int> a; Loud<double> b[2]; };
struct Point { int x, y; };
struct Line { Point from, to; Line(Point a, Point b) : from(a), to(b) {} Line(const Line &) = default; };
constexpr int span_of(int n) {
    struct Box { int v; } a{ n }, b = a, c{ 0 };
    c = b;
    return c.v;
}
static_assert(span_of(6) == 6);
static int total(const Tree &t) {
    int sum = t.key;
    for (const auto &kid : t.kids) sum += total(*kid);
    return sum;
}
int main() {
    Tree root;
    root.key = 1;
    for (int i = 2; i < 5; ++i) {
        root.kids.push_back(std::make_unique<Tree>());
        root.kids.back()->key = i;
    }
    Tree moved = std::move(root);
    std::printf("%d %d\n", total(moved), (int)root.kids.size());
    root = std::move(moved);
    std::printf("%d %d\n", total(root), (int)moved.kids.size());
    Forest f, g = std::move(f);
    f = std::move(g);
    std::printf("%d %d\n", (int)f.trees.size(), (int)g.trees.size());
    Pair p, q = p;
    std::printf("| ");
    q = p;
    std::printf("| ");
    Pair r = std::move(q);
    std::printf("%d\n", r.a.value);
    Line l({ 1, 2 }, { 3, 4 }), m = l;
    std::printf("%d %d\n", m.from.y, m.to.x);
    return 0;
}
`,
    }),
    tut({
        id: "t_braced_argument_choice", stage: 12, status: "supported", title: "T180: Braced arguments that choose between constructors and functions",
        code: c`#include <cstdio>
#include <functional>
#include <utility>
#include <vector>
template <typename T, typename Before = std::less<T>> struct Heap {
    std::vector<T> items;
    Before before;
    explicit Heap(Before b = Before()) : before(b) {}
    Heap(std::vector<T> start, Before b = Before()) : items(std::move(start)), before(b) {}
};
struct Empty {};
struct Marked : Empty {};
struct Point { int x, y; };
struct Segment { Point a, b; };
struct Label { char text[6]; int size; };
struct Numbers { const int *first; int size; };
static const char *kind(Marked) { return "marked"; }
static const char *kind(Point) { return "point"; }
static const char *kind(Segment) { return "segment"; }
static const char *which(Label) { return "label"; }
static const char *which(Numbers) { return "numbers"; }
int main() {
    Heap<int> a({ 9, 4, 7 }), b({ 9, 4 }), c({ 9 }), d;
    std::printf("%d %d %d %d\n", (int)a.items.size(), (int)b.items.size(), (int)c.items.size(), (int)d.items.size());
    std::printf("%s %s\n", kind({ 1, 2, 3 }), kind({ 1, 2, 3, 4 }));
    int n = 5;
    std::printf("%s %s\n", which({ "ab", 2 }), which({ &n, 1 }));
    std::printf("%s\n", kind({ { 1, 2 }, { 3 } }));
    return 0;
}
`,
    }),
    tut({
        id: "t_list_basics", stage: 12, status: "supported", title: "T181: std::list: adding, removing and walking both ways",
        code: c`#include <algorithm>
#include <cstdio>
#include <iterator>
#include <list>
static void print(const std::list<int> &l) {
    std::printf("%d:", (int)l.size());
    for (int x : l) std::printf(" %d", x);
    std::printf("\n");
}
int main() {
    std::list<int> numbers{ 1, 2, 3 }, filled(3, 7), copy(numbers);
    numbers.push_back(4);
    numbers.push_front(0);
    numbers.insert(std::next(numbers.begin(), 2), 99);
    print(numbers);
    print(filled);
    std::printf("%d %d %d\n", numbers.front(), numbers.back(), numbers.empty());
    numbers.pop_front();
    numbers.pop_back();
    auto it = std::find(numbers.begin(), numbers.end(), 99);
    it = numbers.erase(it);
    std::printf("next is %d\n", *it);
    *it = 20;
    for (auto r = numbers.rbegin(); r != numbers.rend(); ++r) std::printf("%d ", *r);
    std::printf("\n");
    numbers.insert(numbers.end(), { 5, 1, 5, 5 });
    numbers.remove(1);
    numbers.unique();
    print(numbers);
    numbers.sort();
    numbers.reverse();
    print(numbers);
    numbers.swap(copy);
    print(numbers);
    std::printf("%d %d\n", copy == numbers, numbers < copy);
    numbers.clear();
    print(numbers);
    return 0;
}
`,
    }),
    tut({
        id: "t_forward_list_basics", stage: 12, status: "supported", title: "T182: std::forward_list and its insert_after, erase_after and before_begin",
        code: c`#include <cstdio>
#include <forward_list>
#include <iterator>
#include <string>
template <typename T> static void print(const T &l) {
    for (const auto &x : l) std::printf("%d ", (int)x);
    std::printf("\n");
}
int main() {
    std::forward_list<int> l{ 3, 1, 2 };
    l.push_front(9);
    print(l);
    l.insert_after(l.begin(), 8);
    l.insert_after(l.before_begin(), 7);
    print(l);
    l.erase_after(l.begin());
    print(l);
    l.sort();
    print(l);
    l.reverse();
    l.remove(3);
    l.remove_if([](int x) { return x == 1; });
    print(l);
    std::printf("%d %d %d\n", l.front(), (int)std::distance(l.begin(), l.end()), l.empty());
    std::forward_list<int> other{ 4, 6 };
    l.splice_after(l.before_begin(), other);
    print(l);
    std::printf("%d\n", other.empty());
    l.pop_front();
    auto before = l.before_begin();
    for (auto it = l.begin(); it != l.end(); ++it) before = it;
    l.insert_after(before, 100);
    print(l);
    std::forward_list<std::string> words(2, "echo");
    words.emplace_front(3, '-');
    for (const std::string &w : words) std::printf("%s ", w.c_str());
    std::printf("\n");
    return 0;
}
`,
    }),
    tut({
        id: "t_deque_basics", stage: 12, status: "supported", title: "T183: std::deque: both ends, indexing, insert and erase",
        code: c`#include <algorithm>
#include <cstdio>
#include <deque>
#include <string>
static void print(const std::deque<int> &d) {
    for (std::size_t i = 0; i < d.size(); ++i) std::printf("%d ", d[i]);
    std::printf("(%d)\n", (int)d.size());
}
int main() {
    std::deque<int> d{ 2, 3 };
    d.push_back(4);
    d.push_front(1);
    d.emplace_front(0);
    print(d);
    std::printf("%d %d %d\n", d.front(), d.back(), d.at(2));
    d.pop_front();
    d.pop_back();
    print(d);
    d.insert(d.begin() + 1, 10);
    d.insert(d.end(), 2, 20);
    print(d);
    d.erase(d.begin() + 1);
    d.erase(d.begin(), d.begin() + 2);
    print(d);
    for (int i = 0; i < 3000; ++i) { d.push_back(i); d.push_front(-i); }
    std::printf("%d %d %d %d\n", (int)d.size(), d[0], d[3000], d[6002]);
    std::sort(d.begin(), d.end());
    std::printf("%d %d %d\n", d[0], d[3000], d[d.size() - 1]);
    std::deque<int> few(d.begin() + 2998, d.begin() + 3003);
    print(few);
    std::reverse(few.begin(), few.end());
    print(few);
    few.resize(7, -1);
    print(few);
    few.assign(3, 6);
    print(few);
    std::deque<std::string> words{ "b", "c" };
    words.push_front("a text that is longer than the small buffer");
    for (auto it = words.crbegin(); it != words.crend(); ++it) std::printf("%s ", it->c_str());
    std::printf("\n%d\n", words < std::deque<std::string>{ "b" });
    return 0;
}
`,
    }),
    tut({
        id: "t_stack_basics", stage: 12, status: "supported", title: "T184: std::stack on a deque, a vector and a list",
        code: c`#include <cstdio>
#include <list>
#include <stack>
#include <string>
#include <vector>
template <typename S> static void drain(S s) {
    std::printf("%d:", (int)s.size());
    for (; !s.empty(); s.pop()) std::printf(" %s", s.top().c_str());
    std::printf("\n");
}
int main() {
    std::stack<std::string> plain;
    plain.push("red");
    plain.push("orange");
    plain.emplace(3, 'b');
    plain.top() += "!";
    drain(plain);
    std::stack<std::string, std::vector<std::string>> on_vector(std::vector<std::string>{ "x", "y" });
    std::stack<std::string, std::list<std::string>> on_list;
    on_vector.push("z");
    on_list.push("only");
    drain(on_vector);
    drain(on_list);
    std::stack<std::string> other;
    other.push("other");
    plain.swap(other);
    drain(plain);
    std::printf("%d %d\n", plain == other, plain.top() < other.top());
    return 0;
}
`,
    }),
    tut({
        id: "t_queue_basics", stage: 12, status: "supported", title: "T185: std::queue: push, front, back and pop",
        code: c`#include <cstdio>
#include <list>
#include <queue>
#include <string>
#include <utility>
int main() {
    std::queue<std::string> animals;
    animals.push("cat");
    animals.push("dog");
    animals.emplace("fox");
    std::printf("%s %s %d\n", animals.front().c_str(), animals.back().c_str(), (int)animals.size());
    animals.front() = "cow";
    animals.pop();
    animals.back() += "es";
    std::queue<std::string> copy = animals, moved = std::move(animals);
    std::printf("%d %d %d\n", copy == moved, (int)moved.size(), copy != moved);
    while (!copy.empty()) { std::printf("%s ", copy.front().c_str()); copy.pop(); }
    std::printf("\n");
    std::queue<int, std::list<int>> tickets;
    for (int i = 1; i <= 5; ++i) tickets.push(i);
    for (int i = 0; i < 7; ++i) { tickets.push(tickets.front()); tickets.pop(); }
    for (; !tickets.empty(); tickets.pop()) std::printf("%d ", tickets.front());
    std::printf("\n");
    return 0;
}
`,
    }),
    tut({
        id: "t_priority_queue_basics", stage: 12, status: "supported", title: "T186: std::priority_queue: largest first, smallest first and by a rule",
        code: c`#include <cstdio>
#include <functional>
#include <queue>
#include <string>
#include <vector>
struct ByLength {
    bool operator()(const std::string &a, const std::string &b) const {
        return a.size() != b.size() ? a.size() > b.size() : a > b;
    }
};
template <typename Q> static void drain(Q q) {
    for (; !q.empty(); q.pop()) std::printf("%d ", q.top());
    std::printf("\n");
}
int main() {
    std::priority_queue<int> large;
    for (int x : { 5, 20, 1, 20, 7 }) large.push(x);
    std::printf("%d %d\n", large.top(), (int)large.size());
    drain(large);
    std::vector<int> v{ 4, 8, 2, 6 };
    std::priority_queue<int, std::vector<int>, std::greater<int>> small(v.begin(), v.end());
    small.push(3);
    drain(small);
    std::priority_queue<int> from(std::less<int>(), v);
    drain(from);
    std::priority_queue<std::string, std::vector<std::string>, ByLength> words;
    for (const char *w : { "pineapple", "fig", "kiwi", "apple", "date" }) words.emplace(w);
    for (; !words.empty(); words.pop()) std::printf("%s ", words.top().c_str());
    std::printf("\n");
    return 0;
}
`,
    }),
    tut({
        id: "t_map_basics", stage: 12, status: "supported", title: "T187: std::map: insert, find, erase and ordered loops",
        code: c`#include <cstdio>
#include <functional>
#include <map>
#include <string>
#include <utility>
template <typename M> static void print(const M &m) {
    for (const auto &[k, v] : m) std::printf("%d=%s ", k, v.c_str());
    std::printf("(%d)\n", (int)m.size());
}
int main() {
    std::map<int, std::string> m{ { 3, "three" }, { 1, "one" } };
    m[2] = "two";
    m.insert({ 5, "five" });
    m.insert(std::make_pair(4, "four"));
    m.emplace(0, "zero");
    print(m);
    auto [at, added] = m.insert({ 5, "again" });
    std::printf("%d %s %d\n", at->first, at->second.c_str(), added);
    m.insert_or_assign(5, "FIVE");
    m.try_emplace(6, 3, '6');
    std::printf("%s %s %d %d\n", m.at(5).c_str(), m[6].c_str(), (int)m.count(9), m.find(9) == m.end());
    std::printf("%d %d %d\n", (int)m.erase(3), (int)m.erase(3), m.begin()->first);
    for (auto it = m.begin(); it != m.end();) {
        if (it->first % 2 == 0) it = m.erase(it);
        else ++it;
    }
    print(m);
    std::printf("%d %d\n", m.lower_bound(2)->first, m.upper_bound(5) == m.end());
    for (auto it = m.rbegin(); it != m.rend(); ++it) it->second += "+";
    print(m);
    std::map<int, std::string, std::greater<int>> down(m.begin(), m.end());
    down[100];
    print(down);
    std::map<int, std::string> copy = m;
    std::printf("%d ", copy == m);
    copy.erase(copy.begin(), copy.end());
    std::printf("%d %d\n", copy.empty(), copy < m);
    return 0;
}
`,
    }),
    tut({
        id: "t_multimap_basics", stage: 12, status: "supported", title: "T188: std::multimap: several values for one key",
        code: c`#include <cstdio>
#include <map>
#include <string>
int main() {
    std::multimap<std::string, int> scores;
    scores.insert({ "bola", 70 });
    scores.emplace("ada", 90);
    scores.insert({ "bola", 85 });
    scores.insert({ "ada", 60 });
    scores.emplace("chi", 50);
    scores.emplace("bola", 40);
    for (const auto &[name, score] : scores) std::printf("%s:%d ", name.c_str(), score);
    std::printf("\n%d %d\n", (int)scores.count("bola"), (int)scores.count("dan"));
    auto [first, last] = scores.equal_range("bola");
    int sum = 0;
    for (auto it = first; it != last; ++it) sum += it->second;
    std::printf("%d\n", sum);
    std::printf("%d %d\n", scores.find("bola")->second, scores.lower_bound("b")->second);
    scores.erase(scores.find("bola"));
    std::printf("%d\n", (int)scores.count("bola"));
    std::printf("%d %d\n", (int)scores.erase("ada"), (int)scores.size());
    for (auto it = scores.crbegin(); it != scores.crend(); ++it) std::printf("%s:%d ", it->first.c_str(), it->second);
    std::printf("\n");
    return 0;
}
`,
    }),
    tut({
        id: "t_set_basics", stage: 12, status: "supported", title: "T189: std::set and std::multiset",
        code: c`#include <algorithm>
#include <cstdio>
#include <functional>
#include <iterator>
#include <set>
#include <string>
#include <vector>
template <typename S> static void print(const S &s) {
    for (int x : s) std::printf("%d ", x);
    std::printf("(%d)\n", (int)s.size());
}
struct ByLast { bool operator()(int a, int b) const { return a % 10 < b % 10; } };
int main() {
    std::set<int> s{ 5, 1, 3, 1, 5 };
    print(s);
    auto r = s.insert(3), q = s.insert(4);
    std::printf("%d %d %d\n", r.second, q.second, *q.first);
    std::printf("%d %d %d\n", (int)s.count(4), (int)s.erase(1), s.find(1) == s.end());
    s.erase(s.begin());
    print(s);
    std::set<int> other{ 4, 9, 5 }, both, all;
    std::set_intersection(s.begin(), s.end(), other.begin(), other.end(), std::inserter(both, both.begin()));
    std::set_union(s.begin(), s.end(), other.begin(), other.end(), std::inserter(all, all.end()));
    print(both);
    print(all);
    std::printf("%d %d\n", *all.lower_bound(6), *all.upper_bound(4));
    std::set<int, ByLast> last{ 21, 11, 5, 14 };
    print(last);
    std::multiset<int, std::greater<int>> m{ 2, 7, 2, 9, 2 };
    m.insert(7);
    print(m);
    std::printf("%d %d\n", (int)m.count(2), (int)std::distance(m.lower_bound(7), m.upper_bound(7)));
    m.erase(m.find(2));
    std::printf("%d %d\n", (int)m.erase(7), (int)m.size());
    print(m);
    std::vector<std::string> words{ "to", "be", "or", "not", "to", "be" };
    std::set<std::string> distinct(words.begin(), words.end());
    for (const auto &w : distinct) std::printf("%s ", w.c_str());
    std::printf("\n");
    return 0;
}
`,
    }),
    tut({
        id: "t_unordered_map_basics", stage: 12, status: "supported", title: "T190: std::unordered_map with built-in and own keys",
        code: c`#include <algorithm>
#include <cstdio>
#include <functional>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>
struct Cell {
    int x, y;
    bool operator==(const Cell &o) const { return x == o.x && y == o.y; }
};
struct CellHash { std::size_t operator()(const Cell &c) const { return std::hash<int>()(c.x * 31 + c.y); } };
template <typename M> static void print(const M &m) {
    std::map<std::string, int> sorted(m.begin(), m.end());
    for (const auto &[k, v] : sorted) std::printf("%s=%d ", k.c_str(), v);
    std::printf("(%d)\n", (int)m.size());
}
int main() {
    std::unordered_map<std::string, int> ages{ { "ann", 30 }, { "bob", 25 } };
    ages["cy"] = 41;
    ages["ann"]++;
    ages.insert({ "bob", 99 });
    ages.emplace("dee", 19);
    print(ages);
    std::printf("%d %d %d\n", ages.at("ann"), (int)ages.count("eve"), ages.find("eve") == ages.end());
    if (auto it = ages.find("cy"); it != ages.end()) it->second = 42;
    std::printf("%d %d\n", (int)ages.erase("bob"), (int)ages.erase("bob"));
    print(ages);
    for (auto it = ages.begin(); it != ages.end();) it = it->second < 20 ? ages.erase(it) : std::next(it);
    print(ages);
    std::unordered_map<int, int> squares;
    for (int i = 0; i < 1000; ++i) squares[i] = i * i;
    long long sum = 0;
    for (const auto &entry : squares) sum += entry.second;
    std::printf("%d %lld %d\n", (int)squares.size(), sum, squares.load_factor() <= squares.max_load_factor());
    std::unordered_map<Cell, char, CellHash> board;
    board[{ 1, 2 }] = 'x';
    board[{ 2, 1 }] = 'o';
    std::printf("%c%c %d\n", board[{ 1, 2 }], board[{ 2, 1 }], (int)board.count({ 0, 0 }));
    std::unordered_map<std::string, int> copy = ages;
    std::printf("%d ", copy == ages);
    copy.clear();
    std::printf("%d %d\n", copy.empty(), copy != ages);
    return 0;
}
`,
    }),
    tut({
        id: "t_unordered_set_basics", stage: 12, status: "supported", title: "T191: std::unordered_set",
        code: c`#include <algorithm>
#include <cstdio>
#include <set>
#include <string>
#include <unordered_set>
#include <vector>
template <typename S> static void print(const S &s) {
    std::vector<typename S::value_type> v(s.begin(), s.end());
    std::sort(v.begin(), v.end());
    for (const auto &x : v) std::printf("%s ", x.c_str());
    std::printf("(%d)\n", (int)s.size());
}
int main() {
    std::unordered_set<std::string> langs{ "c", "java", "go", "c" };
    std::printf("%d %d\n", langs.insert("rust").second, langs.insert("go").second);
    langs.emplace(3, 'c');
    print(langs);
    std::printf("%d %d %d\n", (int)langs.count("java"), (int)langs.erase("java"), (int)langs.count("java"));
    langs.reserve(100);
    print(langs);
    const char *text[] = { "a", "b", "a", "c", "b", "d" };
    std::unordered_set<std::string> seen;
    for (const char *w : text) if (!seen.insert(w).second) std::printf("%s again, ", w);
    std::printf("%d kinds\n", (int)seen.size());
    auto found = seen.find("d");
    std::printf("%s\n", found == seen.end() ? "?" : found->c_str());
    seen.erase(found);
    print(seen);
    std::unordered_set<int> numbers;
    for (int i = 0; i < 500; ++i) numbers.insert(i * i % 101);
    std::set<int> check(numbers.begin(), numbers.end());
    std::printf("%d %d %d\n", (int)numbers.size(), *check.begin(), *check.rbegin());
    return 0;
}
`,
    }),
    tut({
        id: "t_unordered_multi_basics", stage: 12, status: "supported", title: "T192: std::unordered_multimap and std::unordered_multiset",
        code: c`#include <algorithm>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
int main() {
    std::unordered_multimap<std::string, int> phones{ { "ann", 111 }, { "bob", 222 }, { "ann", 333 } };
    phones.insert({ "ann", 100 });
    phones.emplace("cy", 444);
    std::vector<int> found;
    auto range = phones.equal_range("ann");
    for (auto it = range.first; it != range.second; ++it) found.push_back(it->second);
    std::sort(found.begin(), found.end());
    for (int x : found) std::printf("%d ", x);
    std::printf("| %d %d\n", (int)phones.count("ann"), (int)phones.size());
    std::printf("%d %d\n", (int)phones.erase("ann"), (int)phones.size());
    std::unordered_multiset<int> dice{ 6, 1, 6, 3, 6, 1 };
    dice.insert(3);
    for (int face = 1; face <= 6; ++face) std::printf("%d", (int)dice.count(face));
    dice.erase(dice.find(6));
    std::printf(" %d", (int)dice.count(6));
    std::printf(" %d %d\n", (int)dice.erase(1), (int)dice.size());
    int same = 0, last = 0;
    std::unordered_multiset<int> many;
    for (int i = 0; i < 300; ++i) many.insert(i % 50);
    for (int x : many) { same += x == last; last = x; }
    std::printf("%d %d\n", (int)many.size(), same >= 250);
    return 0;
}
`,
    }),
    tut({
        id: "t_bitset_basics", stage: 12, status: "supported", title: "T193: std::bitset",
        code: c`#include <bitset>
#include <cstdio>
#include <string>
int main() {
    std::bitset<8> a(0b10110010), b(std::string("00001111")), none;
    std::printf("%s %s %s\n", a.to_string().c_str(), b.to_string().c_str(), none.to_string().c_str());
    std::printf("%s %s ", (a & b).to_string().c_str(), (a | b).to_string().c_str());
    std::printf("%s %s\n", (a ^ b).to_string().c_str(), (~a).to_string().c_str());
    std::printf("%s %s\n", (a << 2).to_string().c_str(), (a >> 3).to_string().c_str());
    std::printf("%d %d %d %d %d\n", (int)a.count(), (int)a.size(), a.any(), none.none(), (~none).all());
    a.set(0).reset(1).flip(7);
    a[2] = true;
    std::printf("%s %d %d %lu\n", a.to_string().c_str(), (int)a[0], a.test(1), a.to_ulong());
    std::bitset<100> big;
    for (int i = 0; i < 100; i += 7) big.set(i);
    big <<= 30;
    std::printf("%d %s\n", (int)big.count(), big.to_string('.', '#').c_str());
    std::bitset<100> small(~0ULL);
    std::printf("%llu %d\n", small.to_ullong(), (small ^ small) == std::bitset<100>());
    return 0;
}
`,
    }),
    tut({
        id: "t_optional_basics", stage: 12, status: "supported", title: "T194: std::optional",
        code: c`#include <cstdio>
#include <optional>
#include <string>
#include <utility>
static std::optional<int> parse(const std::string &s) {
    if (s.empty()) return std::nullopt;
    int v = 0;
    for (char ch : s) {
        if (ch < '0' || ch > '9') return {};
        v = v * 10 + (ch - '0');
    }
    return v;
}
struct Loud {
    int id;
    explicit Loud(int i) : id(i) { std::printf("+%d ", id); }
    ~Loud() { std::printf("-%d ", id); }
};
int main() {
    for (const char *s : { "42", "x1", "" }) {
        if (auto v = parse(s)) std::printf("%d ", *v);
        else std::printf("none ");
    }
    std::printf("%d %d\n", parse("7").value(), parse("?").value_or(-1));
    std::optional<std::string> name;
    std::printf("%d ", name.has_value());
    name = "Ngozi";
    name->push_back('!');
    std::optional<std::string> copy = name, moved = std::move(name);
    std::printf("%s %s %d\n", copy->c_str(), moved.value().c_str(), (int)name.has_value());
    copy.reset();
    std::printf("%d %d %d %d\n", copy == std::nullopt, copy < moved, moved == "Ngozi!", std::optional<int>(3) > 2);
    {
        std::optional<Loud> l;
        l.emplace(1);
        l.emplace(2);
        std::printf("| ");
        l = std::nullopt;
        l.emplace(3);
    }
    auto made = std::make_optional<std::string>(3, 'z');
    std::swap(copy, made);
    std::printf("\n%s %d\n", copy->c_str(), made.has_value());
    return 0;
}
`,
    }),
    tut({
        id: "t_variant_basics", stage: 12, status: "supported", title: "T195: std::variant, std::get, std::get_if and std::visit",
        code: c`#include <cstdio>
#include <string>
#include <type_traits>
#include <variant>
#include <vector>
struct Circle { double r; };
struct Box { double w, h; };
using Shape = std::variant<Circle, Box>;
struct Area {
    double operator()(const Circle &c) const { return 3.0 * c.r * c.r; }
    double operator()(const Box &b) const { return b.w * b.h; }
};
int main() {
    std::variant<int, double, std::string> v;
    std::printf("%d %d\n", (int)v.index(), std::get<int>(v));
    v = 2.5;
    std::printf("%d %.1f %d\n", (int)v.index(), std::get<1>(v), std::holds_alternative<int>(v));
    v = std::string("text long enough to need memory of its own");
    if (auto *s = std::get_if<std::string>(&v)) std::printf("%s %d\n", s->c_str(), std::get_if<0>(&v) == nullptr);
    auto copy = v;
    v.emplace<int>(7);
    for (const auto &each : { v, copy }) {
        std::visit([](const auto &x) {
            using T = std::decay_t<decltype(x)>;
            if constexpr (std::is_same_v<T, std::string>) std::printf("string %d, ", (int)x.size());
            else std::printf("number %g, ", (double)x);
        }, each);
    }
    std::printf("%d %d\n", v == copy, v < copy);
    std::vector<Shape> shapes{ Circle{ 2 }, Box{ 3, 4 } };
    double sum = 0;
    for (const Shape &s : shapes) sum += std::visit(Area(), s);
    std::printf("%.1f\n", sum);
    auto meet = [](const auto &a, const auto &b) { return (int)(sizeof a > sizeof b); };
    std::printf("%d %d\n", std::visit(meet, shapes[0], shapes[1]), std::visit(meet, shapes[1], shapes[0]));
    std::variant<std::monostate, int> maybe;
    std::printf("%d ", (int)maybe.index());
    maybe = 4;
    std::printf("%d %d\n", (int)maybe.index(), (int)std::variant_size_v<Shape>);
    return 0;
}
`,
    }),
    tut({
        id: "t_any_basics", stage: 12, status: "supported", title: "T196: std::any and std::any_cast",
        code: c`#include <any>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>
struct Big { int v[20]; };
static void show(const std::any &a) {
    if (!a.has_value()) std::printf("empty ");
    else if (auto *i = std::any_cast<int>(&a)) std::printf("int %d ", *i);
    else if (auto *s = std::any_cast<std::string>(&a)) std::printf("string %s ", s->c_str());
    else if (auto *b = std::any_cast<Big>(&a)) std::printf("big %d ", b->v[19]);
    else std::printf("other ");
}
int main() {
    Big big{};
    big.v[19] = 5;
    std::vector<std::any> items{ 1, std::string("two"), 3.0, big, std::any() };
    for (const std::any &a : items) show(a);
    std::printf("\n");
    std::any a = 10;
    std::any_cast<int &>(a) += 5;
    std::printf("%d ", std::any_cast<int>(a));
    a = std::string("now a string");
    std::any copy = a, moved = std::move(a);
    std::any_cast<std::string &>(copy) += "!";
    show(copy);
    show(moved);
    copy.swap(moved);
    show(copy);
    moved.reset();
    show(moved);
    moved.emplace<std::string>(3, 'q');
    show(moved);
    std::printf("%d\n", std::any_cast<double>(&moved) == nullptr);
    show(std::make_any<int>(77));
    std::printf("\n");
    return 0;
}
`,
    }),
    tut({
        id: "t_tuple_basics", stage: 12, status: "supported", title: "T197: std::tuple, tie, apply and structured bindings",
        code: c`#include <cstdio>
#include <functional>
#include <string>
#include <tuple>
#include <utility>
static std::tuple<int, int, double> stats(const int *v, int n) {
    int low = v[0], high = v[0], sum = 0;
    for (int i = 0; i < n; ++i) {
        if (v[i] < low) low = v[i];
        if (v[i] > high) high = v[i];
        sum += v[i];
    }
    return { low, high, (double)sum / n };
}
int main() {
    int v[] = { 4, 9, 2, 5 };
    auto [low, high, mean] = stats(v, 4);
    std::printf("%d %d %.2f\n", low, high, mean);
    std::tuple<int, std::string, char> t(1, "one", 'x');
    std::get<0>(t) = 11;
    std::get<std::string>(t) += "!";
    std::printf("%d %s %c %d\n", std::get<0>(t), std::get<1>(t).c_str(), std::get<2>(t), (int)std::tuple_size<decltype(t)>::value);
    int a = 0;
    double c = 0;
    std::tie(a, std::ignore, c) = stats(v, 3);
    std::printf("%d %.1f\n", a, c);
    int x = 1, y = 2;
    std::tie(x, y) = std::make_tuple(y, x);
    std::printf("%d %d\n", x, y);
    std::printf("%d %d %d\n", std::make_tuple(1, 2, 3) < std::make_tuple(1, 3, 0), std::tuple(1, 'a') == std::tuple(1, 'a'),
                std::make_tuple(std::string("b")) > std::make_tuple("a"));
    std::printf("%d\n", std::apply([](int p, int q, int r) { return p * q + r; }, std::make_tuple(3, 4, 5)));
    auto joined = std::tuple_cat(std::make_tuple(1, 2.5), t, std::pair<int, char>(9, 'z'));
    std::printf("%d %.1f %s %c\n", (int)std::tuple_size_v<decltype(joined)>, std::get<1>(joined), std::get<3>(joined).c_str(), std::get<6>(joined));
    auto refs = std::make_tuple(std::ref(x), y);
    std::get<0>(refs) = 50;
    std::get<1>(refs) = 60;
    std::printf("%d %d\n", x, y);
    std::tuple<int, long> wide = std::make_tuple(short(3), 4);
    std::tuple<int, long> other{ 5, 6 };
    wide.swap(other);
    std::printf("%d %ld\n", std::get<0>(wide), std::get<1>(other));
    return 0;
}
`,
    }),
    tut({
        id: "t_bind_basics", stage: 12, status: "supported", title: "T198: std::bind and placeholders",
        code: c`#include <algorithm>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>
static int area(int w, int h) { return w * 100 + h; }
static void add(int &total, int v) { total += v; }
struct Counter {
    int step;
    int next(int from) const { return from + step; }
};
int main() {
    using namespace std::placeholders;
    auto wide = std::bind(area, 8, _1);
    auto turned = std::bind(area, _2, _1);
    std::printf("%d %d\n", wide(5), turned(1, 2));
    Counter by3{ 3 };
    auto method = std::bind(&Counter::next, &by3, _1);
    auto copied = std::bind(&Counter::next, by3, _1);
    by3.step = 5;
    std::printf("%d %d\n", method(10), copied(10));
    int by_ref = 0, by_copy = 0;
    auto sum = std::bind(add, std::ref(by_ref), _1);
    auto lost = std::bind(add, by_copy, _1);
    sum(4);
    sum(5);
    lost(9);
    std::printf("%d %d\n", by_ref, by_copy);
    std::vector<int> v{ 3, 12, 7, 20, 15 };
    std::printf("%d\n", (int)std::count_if(v.begin(), v.end(), std::bind(std::greater<int>(), _1, 10)));
    std::sort(v.begin(), v.end(), std::bind(std::less<int>(), _2, _1));
    for (int x : v) std::printf("%d ", x);
    auto nested = std::bind(area, std::bind(std::plus<int>(), _1, 1), _1);
    std::function<int(int)> f = nested;
    std::printf("| %d %d %d\n", nested(6), f(2), std::is_placeholder<decltype(_2)>::value);
    return 0;
}
`,
    }),
    tut({
        id: "t_list_members", stage: 12, status: "supported", title: "T199: Every member of std::list",
        code: c`#include <cstdio>
#include <functional>
#include <iterator>
#include <list>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

template <typename L>
static void show(const char *what, const L &l) {
    std::printf("%-14s %d:", what, (int)l.size());
    for (const auto &x : l) std::printf(" %d", (int)x);
    std::printf(" |");
    for (auto it = l.rbegin(); it != l.rend(); ++it) std::printf(" %d", (int)*it);
    std::printf("\n");
}

using ints = std::list<int>;
static_assert(std::is_same_v<ints::value_type, int>);
static_assert(std::is_same_v<ints::reference, int &>);
static_assert(std::is_same_v<ints::const_reference, const int &>);
static_assert(std::is_same_v<ints::pointer, int *>);
static_assert(std::is_same_v<ints::const_pointer, const int *>);
static_assert(std::is_same_v<ints::allocator_type, std::allocator<int>>);
static_assert(std::is_same_v<ints::size_type, std::size_t>);
static_assert(std::is_same_v<ints::difference_type, std::ptrdiff_t>);
static_assert(std::is_same_v<std::iterator_traits<ints::iterator>::iterator_category, std::bidirectional_iterator_tag>);
static_assert(std::is_same_v<std::iterator_traits<ints::const_iterator>::reference, const int &>);
static_assert(std::is_same_v<ints::reverse_iterator, std::reverse_iterator<ints::iterator>>);
static_assert(std::is_convertible_v<ints::iterator, ints::const_iterator>);
static_assert(!std::is_convertible_v<ints::const_iterator, ints::iterator>);
static_assert(!std::is_convertible_v<int, ints>);

/* A list may hold the type that contains it. */
struct Folder {
    std::string name;
    std::list<Folder> inside;
};
static int count(const Folder &f) {
    int n = 1;
    for (const Folder &g : f.inside) n += count(g);
    return n;
}

struct Point {
    int x, y;
    Point(int a, int b) : x(a), y(b) {}
};

int main() {
    ints empty;
    show("empty", empty);
    std::printf("%d %d\n", empty.empty(), empty.begin() == empty.end());
    show("sized", ints(3));
    show("filled", ints(3, 7));
    show("braces", ints{3, 7});
    const int raw[] = {4, 5, 6, 7};
    ints a(raw, raw + 4);
    show("range", a);
    std::list guessed(raw, raw + 2);
    std::list listed{1.5, 2.5};
    static_assert(std::is_same_v<decltype(guessed), std::list<int>>);
    static_assert(std::is_same_v<decltype(listed), std::list<double>>);
    show("guessed", guessed);
    show("listed", listed);
    ints b(a), c(std::move(a));
    show("copy", b);
    show("moved", c);
    show("moved from", a);
    a = b;
    show("assigned", a);
    a = std::move(b);
    show("move assigned", a);
    show("moved from", b);
    b = {9, 8};
    show("list assigned", b);
    b.assign(5, 1);
    show("assign n", b);
    b.assign(2, 3);
    show("assign fewer", b);
    b.assign(raw, raw + 3);
    show("assign range", b);
    b.assign({1, 2});
    show("assign list", b);
    a = *&a;
    show("self", a);

    std::printf("%d %d\n", a.front(), a.back());
    a.front() = 40;
    a.back() = 70;
    const ints &ca = a;
    std::printf("%d %d %d %d\n", ca.front(), ca.back(), *ca.begin(), *std::prev(ca.end()));
    std::printf("%d %d %d %d\n", *a.cbegin(), *a.crbegin(), *a.rbegin(), *std::prev(a.crend()));

    a.push_back(1);
    a.push_front(2);
    std::printf("%d %d\n", a.emplace_back(3), a.emplace_front(4));
    show("pushed", a);
    a.pop_back();
    a.pop_front();
    show("popped", a);
    ints::iterator it = std::next(a.begin(), 2);
    it = a.insert(it, 100);
    std::printf("%d\n", *it);
    it = a.insert(it, 2, 200);
    std::printf("%d\n", *it);
    it = a.insert(a.cend(), raw, raw + 2);
    std::printf("%d\n", *it);
    it = a.insert(a.begin(), {-1, -2});
    std::printf("%d\n", *it);
    it = a.insert(it, 0, 5);
    std::printf("%d\n", *it);
    it = a.emplace(it, 55);
    std::printf("%d\n", *it);
    show("inserted", a);
    it = a.erase(a.begin());
    std::printf("%d\n", *it);
    it = a.erase(a.begin(), std::next(a.begin(), 3));
    std::printf("%d\n", *it);
    std::printf("%d\n", a.erase(std::prev(a.end())) == a.end());
    std::printf("%d\n", a.erase(a.end(), a.end()) == a.end());
    show("erased", a);
    a.resize(4);
    show("smaller", a);
    a.resize(6);
    show("larger", a);
    a.resize(8, 12);
    show("larger value", a);
    ints other{1, 2};
    a.swap(other);
    show("swapped", a);
    std::swap(a, other);
    show("swapped back", a);
    ints none;
    a.swap(none);
    show("swap empty", a);
    show("swap empty", none);
    none.clear();
    show("cleared", none);
    none.push_back(1);
    show("used again", none);

    ints s{1, 2, 3}, t{10, 20, 30, 40, 50};
    s.splice(std::next(s.begin()), t, std::next(t.begin()));
    show("splice one", s);
    s.splice(s.end(), t, std::next(t.begin()), t.end());
    show("splice range", s);
    show("left", t);
    s.splice(s.begin(), t);
    show("splice all", s);
    show("left", t);
    s.splice(s.begin(), ints{7, 8});
    show("splice temp", s);
    s.splice(s.begin(), s, std::prev(s.end()));
    show("splice own", s);
    s.splice(s.end(), s, s.begin(), std::next(s.begin(), 3));
    show("splice own", s);
    s.splice(s.begin(), s, s.begin());
    show("splice same", s);
    s.reverse();
    show("reversed", s);
    s.sort();
    show("sorted", s);
    s.sort(std::greater<int>());
    show("sorted down", s);
    ints m{95, 25, 15, 6, 0};
    s.merge(m, std::greater<>());
    show("merged down", s);
    show("left", m);
    s.reverse();
    s.merge(ints{-5, 26, 100});
    show("merged", s);
    s.merge(s);
    show("merged self", s);
    s.insert(s.begin(), {-5, -5});
    s.push_back(100);
    s.unique();
    show("unique", s);
    s.unique([](int x, int y) { return x / 10 == y / 10; });
    show("unique tens", s);
    s.push_front(20);
    s.remove(20);
    show("removed", s);
    s.remove(s.front());
    show("removed own", s);
    s.remove_if([](int x) { return x % 2 != 0; });
    show("removed odd", s);

    std::printf("%d%d%d%d%d%d\n", ints{1, 2} == ints{1, 2}, ints{1, 2} != ints{1, 3}, ints{1, 2} < ints{1, 2, 0},
                ints{2} > ints{1, 9}, ints{} <= ints{}, ints{1} >= ints{2});
    std::list<Point> points;
    points.emplace_back(1, 2);
    points.emplace_front(3, 4);
    points.emplace(points.end(), 5, 6);
    for (const Point &p : points) std::printf("(%d,%d)", p.x, p.y);
    std::printf(" %d\n", points.begin()->y);
    Folder root{"root", {{"a", {}}, {"b", {{"c", {}}, {"d", {}}}}}};
    Folder same = root;
    same.inside.back().inside.pop_front();
    std::printf("%d %d %s\n", count(root), count(same), same.inside.back().inside.front().name.c_str());

    std::list<std::unique_ptr<int>> owners;
    owners.push_back(std::make_unique<int>(3));
    owners.push_front(std::make_unique<int>(1));
    owners.insert(owners.end(), std::make_unique<int>(2));
    owners.sort([](const auto &x, const auto &y) { return *x < *y; });
    std::list<std::unique_ptr<int>> taken = std::move(owners);
    for (const auto &p : taken) std::printf("%d ", *p);
    std::printf("%d\n", (int)owners.size());
    std::list<std::string> words{"pear", "fig", "apple"};
    words.sort();
    std::vector<std::string> copy(words.begin(), words.end());
    for (const std::string &w : copy) std::printf("%s ", w.c_str());
    std::printf("%d\n", words.max_size() > 1000);
    ints::const_iterator post = s.begin();
    ints::const_iterator old = post++;
    std::printf("%d %d %d\n", *old, *post--, post == s.begin());
    return 0;
}
`,
    }),
    tut({
        id: "t_list_order", stage: 12, status: "supported", title: "T200: The order in which std::list copies, moves, compares and destroys",
        code: c`#include <cstdio>
#include <iterator>
#include <list>
#include <utility>

/* Prints every copy, move, comparison and destruction, so that the order of the work is visible. */
struct Loud {
    int n;
    Loud() : n(0) { std::printf("+%d ", n); }
    Loud(int v) : n(v) { std::printf("+%d ", n); }
    Loud(int a, int b) : n(a * 10 + b) { std::printf("+%d ", n); }
    Loud(const Loud &o) : n(o.n) { std::printf("c%d ", n); }
    Loud(Loud &&o) noexcept : n(o.n) { std::printf("m%d ", n); o.n = -1; }
    Loud &operator=(const Loud &o) { n = o.n; std::printf("C%d ", n); return *this; }
    Loud &operator=(Loud &&o) noexcept { n = o.n; o.n = -2; std::printf("M%d ", n); return *this; }
    ~Loud() { std::printf("~%d ", n); }
    friend bool operator<(const Loud &a, const Loud &b) { std::printf("%d<%d ", a.n, b.n); return a.n < b.n; }
    friend bool operator==(const Loud &a, const Loud &b) { std::printf("%d=%d ", a.n, b.n); return a.n == b.n; }
};

static void line(const char *what, const std::list<Loud> &l) {
    std::printf("| %s %d:", what, (int)l.size());
    for (const Loud &x : l) std::printf(" %d", x.n);
    std::printf("\n");
}

int main() {
    const Loud raw[] = {5, 6, 7};
    line("array", {});
    {
        std::list<Loud> l;
        l.push_back(Loud(1)); line("push", l);
        const Loud two(2);
        l.push_back(two); line("push copy", l);
        l.emplace_back(3); l.emplace_front(4, 5); line("emplace", l);
        l.push_front(l.back()); line("push own", l);
        l.insert(std::next(l.begin()), two); line("insert", l);
        l.insert(l.end(), Loud(9)); line("insert moved", l);
        l.insert(l.begin(), 3, l.back()); line("insert three", l);
        l.insert(std::next(l.begin()), raw, raw + 3); line("insert range", l);
        l.erase(std::next(l.begin()), std::next(l.begin(), 4)); line("erase range", l);
        l.erase(l.begin()); line("erase", l);
        l.pop_back(); l.pop_front(); line("pop", l);
        l.resize(4); line("smaller", l);
        l.resize(6); line("larger", l);
        l.resize(7, two); line("larger copy", l);
        std::list<Loud> k(l); line("copy", k);
        k.resize(2);
        k = l; line("copy assign", k);
        l.resize(3);
        k = l; line("smaller assign", k);
        k = std::move(l); line("move assign", k);
        l = {1, 2}; line("list", l);
        l.assign(raw, raw + 3); line("assign", l);
        l.assign(2, two); line("assign n", l);
        l.swap(k); line("swap", l);
        l.clear(); line("clear", l);
        std::list<Loud> three(3); line("three", three);
        std::list<Loud> filled(2, two); line("filled", filled);
    }
    std::printf("\n");
    {
        std::list<Loud> l;
        for (int i = 0; i < 11; ++i) l.emplace_back(i * 7 % 11);
        line("mixed", l);
        l.sort(); line("sort", l);
        l.sort(); line("sort again", l);
        std::list<Loud> odd;
        for (int i = 1; i < 14; i += 2) odd.emplace_back(i);
        line("odd", odd);
        l.merge(odd); line("merge", l);
        l.unique(); line("unique", l);
        l.push_front(4);
        l.insert(l.end(), 2, 4);
        l.remove(4); line("remove", l);
        l.remove_if([](const Loud &x) { std::printf("?%d ", x.n); return x.n > 4 && x.n < 9; }); line("remove_if", l);
        l.reverse(); line("reverse", l);
        std::list<Loud> two{l.front(), l.back()};
        std::printf("%d ", two == l);
        std::printf("%d ", two < l); line("compare", two);
    }
    std::printf("\n");
    return 0;
}
`,
    }),
    tut({
        id: "t_list_deque_allocators", stage: 12, status: "supported", title: "T201: Lists and deques with allocators that do and do not follow the container",
        code: c`#include <cstdio>
#include <deque>
#include <forward_list>
#include <iterator>
#include <list>
#include <memory>
#include <type_traits>
#include <utility>

static int live_blocks, live_elements;

/* Remembers which pool it belongs to and counts what is still in use. */
template <typename T, bool Follow>
struct Pool {
    using value_type = T;
    using propagate_on_container_copy_assignment = std::bool_constant<Follow>;
    using propagate_on_container_move_assignment = std::bool_constant<Follow>;
    using propagate_on_container_swap = std::bool_constant<Follow>;
    using is_always_equal = std::false_type;
    template <typename U>
    struct rebind { using other = Pool<U, Follow>; };
    int id;
    explicit Pool(int i = 0) : id(i) {}
    template <typename U>
    Pool(const Pool<U, Follow> &o) : id(o.id) {}
    T *allocate(std::size_t n) {
        ++live_blocks;
        return static_cast<T *>(::operator new(n * sizeof(T)));
    }
    void deallocate(T *p, std::size_t) {
        --live_blocks;
        ::operator delete(p);
    }
    template <typename U, typename... Args>
    void construct(U *p, Args &&...args) {
        ++live_elements;
        ::new (static_cast<void *>(p)) U(std::forward<Args>(args)...);
    }
    template <typename U>
    void destroy(U *p) {
        --live_elements;
        p->~U();
    }
    Pool select_on_container_copy_construction() const { return Pool(id + 100); }
};
template <typename T, typename U, bool F>
bool operator==(const Pool<T, F> &a, const Pool<U, F> &b) { return a.id == b.id; }
template <typename T, typename U, bool F>
bool operator!=(const Pool<T, F> &a, const Pool<U, F> &b) { return a.id != b.id; }

/* Shows whether it was copied or moved. */
struct Item {
    int n;
    const char *how;
    Item(int v = 0) : n(v), how("new") {}
    Item(const Item &o) : n(o.n), how("copied") {}
    Item(Item &&o) : n(o.n), how("moved") { o.how = "gone"; }
    Item &operator=(const Item &o) { n = o.n; how = "copy-assigned"; return *this; }
    Item &operator=(Item &&o) { n = o.n; how = "move-assigned"; o.how = "gone"; return *this; }
};

template <typename C>
static void show(const char *what, const C &c) {
    std::printf("  %-10s pool %d:", what, c.get_allocator().id);
    for (const Item &x : c) std::printf(" %d-%s", x.n, x.how);
    std::printf("\n");
}

template <typename C>
static void try_all(const char *name) {
    using A = typename C::allocator_type;
    std::printf("%s\n", name);
    {
        const A one(1), two(2);
        C none(one);
        show("none", none);
        C sized(2, one), filled(2, Item(5), one), listed({1, 2, 3}, one);
        const int raw[] = {7, 8};
        C range(raw, raw + 2, two);
        show("sized", sized);
        show("filled", filled);
        show("listed", listed);
        show("range", range);
        C copy(listed), copy_two(listed, two);
        show("copy", copy);
        show("copy two", copy_two);
        C moved(std::move(copy)), same(std::move(moved), A(101)), other(std::move(same), two);
        show("moved", moved);
        show("same", same);
        show("other", other);
        other = listed;
        show("assigned", other);
        range = std::move(listed);
        show("moved", range);
        show("from", listed);
        sized = std::move(filled);
        show("moved same", sized);
        show("from", filled);
        filled.assign(3, 4);
        filled.swap(sized);
        show("swapped", filled);
        show("swapped", sized);
        if (std::allocator_traits<A>::propagate_on_container_swap::value) {
            swap(filled, range);
            show("swapped", filled);
            show("swapped", range);
        }
    }
    std::printf("  left %d %d\n", live_blocks, live_elements);
}

int main() {
    try_all<std::list<Item, Pool<Item, false>>>("list");
    try_all<std::list<Item, Pool<Item, true>>>("list, following");
    try_all<std::forward_list<Item, Pool<Item, false>>>("forward_list");
    try_all<std::forward_list<Item, Pool<Item, true>>>("forward_list, following");
    try_all<std::deque<Item, Pool<Item, false>>>("deque");
    try_all<std::deque<Item, Pool<Item, true>>>("deque, following");
    const int raw[] = {3, 1, 2};
    std::list guess(raw, raw + 3, Pool<int, true>(4));
    static_assert(std::is_same_v<decltype(guess), std::list<int, Pool<int, true>>>);
    guess.sort();
    guess.remove(2);
    guess.unique();
    std::printf("%d %d %d %d\n", (int)guess.size(), guess.front(), guess.back(), guess.get_allocator().id);
    return 0;
}
`,
    }),
    tut({
        id: "t_forward_list_members", stage: 12, status: "supported", title: "T202: Every member of std::forward_list",
        code: c`#include <cstdio>
#include <forward_list>
#include <functional>
#include <iterator>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>

using ints = std::forward_list<int>;
static_assert(std::is_same_v<ints::value_type, int>);
static_assert(std::is_same_v<ints::reference, int &>);
static_assert(std::is_same_v<ints::const_reference, const int &>);
static_assert(std::is_same_v<ints::pointer, int *>);
static_assert(std::is_same_v<ints::const_pointer, const int *>);
static_assert(std::is_same_v<ints::allocator_type, std::allocator<int>>);
static_assert(std::is_same_v<ints::size_type, std::size_t>);
static_assert(std::is_same_v<ints::difference_type, std::ptrdiff_t>);
static_assert(std::is_same_v<std::iterator_traits<ints::iterator>::iterator_category, std::forward_iterator_tag>);
static_assert(std::is_convertible_v<ints::iterator, ints::const_iterator>);
static_assert(!std::is_convertible_v<ints::const_iterator, ints::iterator>);
static_assert(sizeof(ints) == sizeof(void *));

template <typename L>
static void show(const char *what, const L &l) {
    std::printf("%-14s:", what);
    for (const auto &x : l) std::printf(" %d", (int)x);
    std::printf("\n");
}

struct Tree {
    int value;
    std::forward_list<Tree> children;
};
static int sum(const Tree &t) {
    int n = t.value;
    for (const Tree &c : t.children) n += sum(c);
    return n;
}

int main() {
    ints empty;
    show("empty", empty);
    std::printf("%d %d %d\n", empty.empty(), empty.begin() == empty.end(), std::next(empty.before_begin()) == empty.end());
    show("sized", ints(3));
    show("filled", ints(3, 7));
    show("braces", ints{3, 7});
    const int raw[] = {4, 5, 6, 7};
    ints a(raw, raw + 4);
    show("range", a);
    std::forward_list guessed(raw, raw + 2);
    std::forward_list listed{1.5, 2.5};
    static_assert(std::is_same_v<decltype(guessed), std::forward_list<int>>);
    static_assert(std::is_same_v<decltype(listed), std::forward_list<double>>);
    show("guessed", guessed);
    show("listed", listed);
    ints b(a), c(std::move(a));
    show("copy", b);
    show("moved", c);
    show("moved from", a);
    a = b;
    show("assigned", a);
    a = std::move(b);
    show("move assigned", a);
    show("moved from", b);
    b = {9, 8};
    show("list assigned", b);
    b.assign(5, 1);
    show("assign n", b);
    b.assign(2, 3);
    show("assign fewer", b);
    b.assign(raw, raw + 3);
    show("assign range", b);
    b.assign({1, 2});
    show("assign list", b);

    a.front() = 40;
    const ints &ca = a;
    std::printf("%d %d %d\n", ca.front(), *ca.begin(), *std::next(ca.before_begin()));
    std::printf("%d %d\n", *a.cbegin(), *std::next(a.cbefore_begin(), 2));
    a.push_front(1);
    std::printf("%d\n", a.emplace_front(2));
    a.pop_front();
    ints::iterator it = a.insert_after(a.before_begin(), 10);
    std::printf("%d\n", *it);
    it = a.insert_after(it, 2, 20);
    std::printf("%d %d\n", *it, *std::next(it));
    it = a.insert_after(it, raw, raw + 2);
    std::printf("%d %d\n", *it, *std::next(it));
    it = a.insert_after(it, {-1, -2});
    std::printf("%d %d\n", *it, *std::next(it));
    it = a.insert_after(it, 0, 3);
    std::printf("%d\n", *it);
    it = a.insert_after(it, raw, raw);
    std::printf("%d\n", *it);
    it = a.emplace_after(a.cbefore_begin(), 99);
    std::printf("%d\n", *it);
    show("inserted", a);
    it = a.erase_after(a.begin());
    std::printf("%d\n", *it);
    it = a.erase_after(a.begin(), std::next(a.begin(), 3));
    std::printf("%d\n", *it);
    std::printf("%d\n", a.erase_after(std::next(a.begin(), 7), a.end()) == a.end());
    show("erased", a);
    a.resize(4);
    show("smaller", a);
    a.resize(6);
    show("larger", a);
    a.resize(8, 12);
    show("larger value", a);
    a.swap(b);
    show("swapped", a);
    std::swap(a, b);
    show("swapped back", a);
    b.clear();
    show("cleared", b);

    ints s{1, 2, 3}, t{10, 20, 30, 40, 50};
    s.splice_after(s.begin(), t, t.begin());
    show("splice one", s);
    s.splice_after(s.before_begin(), t, std::next(t.begin()), t.end());
    show("splice range", s);
    show("left", t);
    s.splice_after(std::next(s.begin(), 4), t);
    show("splice all", s);
    show("left", t);
    s.splice_after(s.before_begin(), ints{7, 8});
    show("splice temp", s);
    s.splice_after(s.before_begin(), s, std::next(s.begin(), 2));
    show("splice own", s);
    s.splice_after(s.begin(), s, s.begin());
    show("splice same", s);
    s.splice_after(s.begin(), s, s.begin(), std::next(s.begin()));
    show("splice none", s);
    s.reverse();
    show("reversed", s);
    s.sort();
    show("sorted", s);
    s.sort(std::greater<int>());
    show("sorted down", s);
    ints m{95, 25, 15, 6, 0};
    s.merge(m, std::greater<>());
    show("merged down", s);
    show("left", m);
    s.reverse();
    s.merge(ints{-5, 26, 100});
    show("merged", s);
    s.merge(s);
    s.insert_after(s.before_begin(), {-5, -5});
    s.unique();
    show("unique", s);
    s.unique([](int x, int y) { return x / 10 == y / 10; });
    show("unique tens", s);
    s.push_front(20);
    s.remove(20);
    show("removed", s);
    s.remove(s.front());
    show("removed own", s);
    s.remove_if([](int x) { return x % 2 != 0; });
    show("removed odd", s);

    std::printf("%d%d%d%d%d%d%d\n", ints{1, 2} == ints{1, 2}, ints{1, 2} != ints{1, 3}, ints{1, 2} < ints{1, 2, 0},
                ints{2} > ints{1, 9}, ints{} <= ints{}, ints{1} >= ints{2}, ints{1} == ints{1, 2});
    Tree root{1, {{2, {}}, {3, {{4, {}}, {5, {}}}}}};
    Tree same = root;
    same.children.pop_front();
    std::printf("%d %d\n", sum(root), sum(same));
    std::forward_list<std::unique_ptr<std::string>> owners;
    owners.push_front(std::make_unique<std::string>("pear"));
    owners.emplace_front(new std::string("fig"));
    owners.insert_after(owners.begin(), std::make_unique<std::string>("apple"));
    owners.sort([](const auto &x, const auto &y) { return *x < *y; });
    auto taken = std::move(owners);
    for (const auto &p : taken) std::printf("%s ", p->c_str());
    std::printf("%d %d\n", owners.empty(), taken.max_size() > 1000);
    return 0;
}
`,
    }),
    tut({
        id: "t_forward_list_order", stage: 12, status: "supported", title: "T203: The order in which std::forward_list copies, moves, compares and destroys",
        code: c`#include <cstdio>
#include <forward_list>
#include <iterator>
#include <utility>

/* Prints every copy, move, comparison and destruction, so that the order of the work is visible. */
struct Loud {
    int n;
    Loud() : n(0) { std::printf("+%d ", n); }
    Loud(int v) : n(v) { std::printf("+%d ", n); }
    Loud(int a, int b) : n(a * 10 + b) { std::printf("+%d ", n); }
    Loud(const Loud &o) : n(o.n) { std::printf("c%d ", n); }
    Loud(Loud &&o) noexcept : n(o.n) { std::printf("m%d ", n); o.n = -1; }
    Loud &operator=(const Loud &o) { n = o.n; std::printf("C%d ", n); return *this; }
    Loud &operator=(Loud &&o) noexcept { n = o.n; o.n = -2; std::printf("M%d ", n); return *this; }
    ~Loud() { std::printf("~%d ", n); }
    friend bool operator<(const Loud &a, const Loud &b) { std::printf("%d<%d ", a.n, b.n); return a.n < b.n; }
    friend bool operator==(const Loud &a, const Loud &b) { std::printf("%d=%d ", a.n, b.n); return a.n == b.n; }
};

static void line(const char *what, const std::forward_list<Loud> &l) {
    std::printf("| %s:", what);
    for (const Loud &x : l) std::printf(" %d", x.n);
    std::printf("\n");
}

int main() {
    const Loud raw[] = {5, 6, 7};
    line("array", {});
    {
        std::forward_list<Loud> l;
        l.push_front(Loud(1)); line("push", l);
        const Loud two(2);
        l.push_front(two); line("push copy", l);
        l.emplace_front(3); l.emplace_front(4, 5); line("emplace", l);
        l.push_front(l.front()); line("push own", l);
        l.insert_after(l.begin(), two); line("insert", l);
        l.insert_after(l.before_begin(), Loud(9)); line("insert moved", l);
        l.emplace_after(l.begin(), 8, 8); line("emplace after", l);
        l.insert_after(l.begin(), 3, l.front()); line("insert three", l);
        l.insert_after(l.begin(), raw, raw + 3); line("insert range", l);
        l.erase_after(l.begin(), std::next(l.begin(), 4)); line("erase range", l);
        l.erase_after(l.begin()); line("erase", l);
        l.pop_front(); line("pop", l);
        l.resize(4); line("smaller", l);
        l.resize(6); line("larger", l);
        l.resize(7, two); line("larger copy", l);
        std::forward_list<Loud> k(l); line("copy", k);
        k.resize(2);
        k = l; line("copy assign", k);
        l.resize(3);
        k = l; line("smaller assign", k);
        k = std::move(l); line("move assign", k);
        l = {1, 2}; line("list", l);
        l.assign(raw, raw + 3); line("assign", l);
        l.assign(2, two); line("assign n", l);
        l.swap(k); line("swap", l);
        l.clear(); line("clear", l);
        std::forward_list<Loud> three(3); line("three", three);
        std::forward_list<Loud> filled(2, two); line("filled", filled);
    }
    std::printf("\n");
    {
        std::forward_list<Loud> l;
        for (int i = 0; i < 11; ++i) l.emplace_front(i * 7 % 11);
        line("mixed", l);
        l.sort(); line("sort", l);
        l.sort(); line("sort again", l);
        std::forward_list<Loud> odd;
        for (int i = 13; i > 0; i -= 2) odd.emplace_front(i);
        line("odd", odd);
        l.merge(odd); line("merge", l);
        l.unique(); line("unique", l);
        l.push_front(4);
        l.insert_after(std::next(l.begin(), 7), 2, 4);
        l.remove(4); line("remove", l);
        l.remove_if([](const Loud &x) { std::printf("?%d ", x.n); return x.n > 4 && x.n < 9; }); line("remove_if", l);
        l.reverse(); line("reverse", l);
        std::forward_list<Loud> two{l.front(), 3};
        std::printf("%d ", two == l);
        std::printf("%d ", two < l); line("compare", two);
    }
    std::printf("\n");
    return 0;
}
`,
    }),
    tut({
        id: "t_deque_members", stage: 12, status: "supported", title: "T204: Every member of std::deque and a long run of random edits",
        code: c`#include <algorithm>
#include <cstdio>
#include <deque>
#include <functional>
#include <iterator>
#include <memory>
#include <numeric>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

using ints = std::deque<int>;
static_assert(std::is_same_v<ints::value_type, int>);
static_assert(std::is_same_v<ints::reference, int &>);
static_assert(std::is_same_v<ints::const_reference, const int &>);
static_assert(std::is_same_v<ints::pointer, int *>);
static_assert(std::is_same_v<ints::const_pointer, const int *>);
static_assert(std::is_same_v<ints::allocator_type, std::allocator<int>>);
static_assert(std::is_same_v<ints::size_type, std::size_t>);
static_assert(std::is_same_v<ints::difference_type, std::ptrdiff_t>);
static_assert(std::is_same_v<std::iterator_traits<ints::iterator>::iterator_category, std::random_access_iterator_tag>);
static_assert(std::is_same_v<ints::const_reverse_iterator, std::reverse_iterator<ints::const_iterator>>);
static_assert(std::is_convertible_v<ints::iterator, ints::const_iterator>);
static_assert(!std::is_convertible_v<ints::const_iterator, ints::iterator>);

template <typename D>
static void show(const char *what, const D &d) {
    std::printf("%-14s %d:", what, (int)d.size());
    for (const auto &x : d) std::printf(" %d", (int)x);
    std::printf("\n");
}
/* A short fingerprint of a long deque. */
static void mark(const char *what, const ints &d) {
    unsigned h = 17;
    for (int x : d) h = h * 31 + (unsigned)x;
    unsigned k = 17;
    for (std::size_t i = 0; i < d.size(); ++i) k = k * 31 + (unsigned)d[i];
    std::printf("%-14s %d %u %d", what, (int)d.size(), h, h == k);
    if (!d.empty()) std::printf(" %d %d", d.front(), d.back());
    std::printf("\n");
}

struct Big {
    int id;
    char filler[700];
    Big(int i) : id(i) { filler[0] = (char)i; }
};

int main() {
    ints empty;
    show("empty", empty);
    std::printf("%d %d %d\n", empty.empty(), empty.begin() == empty.end(), (int)(empty.end() - empty.begin()));
    show("sized", ints(3));
    show("filled", ints(3, 7));
    show("braces", ints{3, 7});
    const int raw[] = {4, 5, 6, 7};
    ints a(raw, raw + 4);
    show("range", a);
    std::deque guessed(raw, raw + 2);
    std::deque listed{1.5, 2.5};
    static_assert(std::is_same_v<decltype(guessed), std::deque<int>>);
    static_assert(std::is_same_v<decltype(listed), std::deque<double>>);
    show("guessed", guessed);
    show("listed", listed);
    ints b(a), c(std::move(a));
    show("copy", b);
    show("moved", c);
    show("moved from", a);
    a.push_front(1);
    show("used again", a);
    a = b;
    a = std::move(b);
    show("move assigned", a);
    show("moved from", b);
    b = {9, 8};
    show("list assigned", b);
    b.assign(5, 1);
    show("assign n", b);
    b.assign(2, 3);
    show("assign fewer", b);
    b.assign(raw, raw + 3);
    show("assign range", b);
    b.assign({1, 2});
    show("assign list", b);
    const ints &ca = a;
    a[1] = 50;
    a.at(2) = 60;
    std::printf("%d %d %d %d %d\n", ca[1], ca.at(2), ca.front(), ca.back(), *ca.rbegin());
    std::printf("%d %d\n", a.emplace_back(8), a.emplace_front(3));
    a.push_back(9);
    a.push_front(2);
    show("pushed", a);
    a.pop_back();
    a.pop_front();
    show("popped", a);
    ints::iterator it = a.insert(a.begin() + 2, 100);
    std::printf("%d %d\n", *it, (int)(it - a.begin()));
    it = a.insert(a.end() - 1, 2, 200);
    std::printf("%d %d\n", *it, (int)(it - a.begin()));
    it = a.insert(a.begin() + 1, raw, raw + 3);
    std::printf("%d %d\n", *it, (int)(it - a.begin()));
    it = a.insert(a.cend(), {-1, -2});
    std::printf("%d %d\n", *it, (int)(it - a.begin()));
    it = a.emplace(a.begin() + 3, 55);
    std::printf("%d %d\n", *it, (int)(it - a.begin()));
    it = a.insert(a.begin() + 3, 0, 1);
    std::printf("%d %d\n", *it, (int)(it - a.begin()));
    show("inserted", a);
    a.insert(a.begin() + 2, 3, a[1]);
    a.insert(a.end() - 2, 3, a.back());
    a.insert(a.begin() + 1, 4, a[9]);
    show("inserted own", a);
    it = a.erase(a.begin() + 1);
    std::printf("%d %d\n", *it, (int)(it - a.begin()));
    it = a.erase(a.end() - 2);
    std::printf("%d %d\n", *it, (int)(it - a.begin()));
    it = a.erase(a.begin() + 1, a.begin() + 5);
    std::printf("%d %d\n", *it, (int)(it - a.begin()));
    it = a.erase(a.end() - 5, a.end() - 1);
    std::printf("%d %d\n", *it, (int)(it - a.begin()));
    std::printf("%d\n", a.erase(a.begin(), a.begin()) == a.begin());
    show("erased", a);
    a.resize(4);
    a.resize(6);
    a.resize(8, 12);
    show("resized", a);
    a.swap(b);
    std::swap(a, b);
    show("swapped", b);
    a.shrink_to_fit();
    show("shrunk", a);
    a.clear();
    a.shrink_to_fit();
    show("cleared", a);
    std::printf("%d%d%d%d%d%d\n", ints{1, 2} == ints{1, 2}, ints{1, 2} != ints{1, 3}, ints{1, 2} < ints{1, 2, 0},
                ints{2} > ints{1, 9}, ints{} <= ints{}, ints{1} >= ints{2});

    ints d;
    for (int i = 0; i < 3000; ++i) i % 3 ? d.push_back(i) : d.push_front(-i);
    mark("grown", d);
    int *held = &d[1500];
    const int value = *held;
    for (int i = 0; i < 2000; ++i) { d.push_front(i); d.push_back(i); }
    std::printf("%d %d\n", *held == value, &d[3500] == held);
    std::vector<int> model(d.begin(), d.end());
    std::printf("%d\n", std::equal(d.begin(), d.end(), model.begin()));
    unsigned seed = 5;
    for (int i = 0; i < 300; ++i) {
        seed = seed * 1103515245u + 12345u;
        const int at = (int)((seed >> 8) % (model.size() + 1)), n = (int)((seed >> 4) % 90);
        if (i % 3 == 2) {
            const int last = std::min(at + n * 2, (int)model.size());
            d.erase(d.begin() + at, d.begin() + last);
            model.erase(model.begin() + at, model.begin() + last);
        } else if (i % 3 == 1) {
            d.insert(d.begin() + at, n, i);
            model.insert(model.begin() + at, n, i);
        } else {
            const std::vector<int> part(model.begin(), model.begin() + n);
            d.insert(d.begin() + at, part.begin(), part.end());
            model.insert(model.begin() + at, part.begin(), part.end());
        }
        if (d.size() != model.size() || !std::equal(d.begin(), d.end(), model.begin())) std::printf("wrong %d\n", i);
    }
    mark("edited", d);
    std::sort(d.begin(), d.end());
    std::printf("%d ", std::is_sorted(d.begin(), d.end()));
    std::printf("%d ", (int)(std::lower_bound(d.begin(), d.end(), 1000) - d.begin()));
    std::reverse(d.begin(), d.end());
    std::rotate(d.begin(), d.begin() + 777, d.end());
    std::printf("%lld\n", std::accumulate(d.begin(), d.end(), 0ll));
    mark("rotated", d);
    ints::iterator i = d.begin(), e = d.end();
    ints::const_iterator j = i + 700;
    std::printf("%d %d %d %d\n", (int)(j - i), (int)(i - j), j > i, i[700] == *j);
    j += -300; j -= 100; --j; j++; ++j; j--;
    std::printf("%d %d %d\n", (int)(j - d.cbegin()), *(2 + j) == d[302], j <= e);
    long steps = 0;
    for (ints::reverse_iterator r = d.rbegin(); r != d.rend(); ++r) steps += *r;
    for (; e != i; ) steps -= *--e;
    std::printf("%ld\n", steps);
    for (int k = 0; k < 20000; ++k) { d.push_back(k); d.pop_front(); }
    mark("queue", d);
    for (int k = 0; k < 20000; ++k) { d.push_front(k); d.pop_back(); }
    mark("backwards", d);
    while (d.size() > 1) { d.pop_front(); if (d.size() > 1) d.pop_back(); }
    mark("emptied", d);

    std::deque<Big> bigs;
    for (int k = 0; k < 40; ++k) k % 2 ? bigs.emplace_back(k) : bigs.emplace_front(k);
    bigs.erase(bigs.begin() + 5, bigs.begin() + 25);
    for (const Big &x : bigs) std::printf("%d ", x.id);
    std::printf("\n");
    std::deque<std::string> words{"pear", "fig", "a rather long word that needs memory"};
    words.insert(words.begin() + 1, words.back());
    words.push_front(words.back());
    std::sort(words.begin(), words.end());
    for (const std::string &w : words) std::printf("%s,", w.c_str());
    std::deque<std::unique_ptr<int>> owners;
    owners.push_back(std::make_unique<int>(3));
    owners.push_front(std::make_unique<int>(1));
    owners.insert(owners.begin() + 1, std::make_unique<int>(2));
    owners.erase(owners.begin());
    std::deque<std::unique_ptr<int>> taken = std::move(owners);
    for (const auto &p : taken) std::printf(" %d", *p);
    std::printf(" %d %d\n", (int)owners.size(), taken.max_size() > 1000);
    return 0;
}
`,
    }),
    tut({
        id: "t_deque_order", stage: 12, status: "supported", title: "T205: The order in which std::deque copies, moves and destroys",
        code: c`#include <cstdio>
#include <deque>
#include <iterator>
#include <list>
#include <utility>

/* Prints every copy, move and destruction, so that the order of the work is visible. */
struct Loud {
    int n;
    Loud() : n(0) { std::printf("+%d ", n); }
    Loud(int v) : n(v) { std::printf("+%d ", n); }
    Loud(int a, int b) : n(a * 10 + b) { std::printf("+%d ", n); }
    Loud(const Loud &o) : n(o.n) { std::printf("c%d ", n); }
    Loud(Loud &&o) noexcept : n(o.n) { std::printf("m%d ", n); o.n = -1; }
    Loud &operator=(const Loud &o) { n = o.n; std::printf("C%d ", n); return *this; }
    Loud &operator=(Loud &&o) noexcept { n = o.n; o.n = -2; std::printf("M%d ", n); return *this; }
    ~Loud() { std::printf("~%d ", n); }
};

static void line(const char *what, const std::deque<Loud> &d) {
    std::printf("| %s %d:", what, (int)d.size());
    for (const Loud &x : d) std::printf(" %d", x.n);
    std::printf("\n");
}

/* Gives each number once, as a stream does. */
struct Source {
    using iterator_category = std::input_iterator_tag;
    using value_type = int;
    using difference_type = std::ptrdiff_t;
    using pointer = const int *;
    using reference = int;
    int at;
    int operator*() const { return at; }
    Source &operator++() { ++at; return *this; }
    Source operator++(int) { Source old = *this; ++at; return old; }
    bool operator==(const Source &o) const { return at == o.at; }
    bool operator!=(const Source &o) const { return at != o.at; }
};

int main() {
    const Loud raw[] = {5, 6, 7};
    line("array", {});
    {
        std::deque<Loud> d;
        d.push_back(Loud(1)); line("push", d);
        const Loud two(2);
        d.push_back(two); line("push copy", d);
        d.emplace_back(3); d.emplace_front(4, 5); line("emplace", d);
        d.push_front(d.back()); d.push_front(Loud(6)); line("push front", d);
        d.insert(d.begin(), two); line("insert first", d);
        d.insert(d.end(), two); line("insert last", d);
        d.insert(d.begin() + 1, two); line("insert second", d);
        d.insert(d.begin() + 3, Loud(9)); line("insert front half", d);
        d.insert(d.end() - 1, d[3]); line("insert near end", d);
        d.emplace(d.end() - 3, 8, 8); line("emplace back half", d);
        d.insert(d.begin() + 1, 3, two); line("three near start", d);
        d.insert(d.begin() + 4, 2, d[2]); line("two in front half", d);
        d.insert(d.end() - 1, 3, two); line("three near end", d);
        d.insert(d.end() - 4, 2, d.back()); line("two in back half", d);
        d.insert(d.begin() + 1, raw, raw + 3); line("range near start", d);
        d.insert(d.begin() + 5, raw, raw + 3); line("range in front half", d);
        d.insert(d.end() - 1, raw, raw + 3); line("range near end", d);
        d.insert(d.end() - 5, raw, raw + 3); line("range in back half", d);
        d.erase(d.begin()); line("erase first", d);
        d.erase(d.begin() + 2); line("erase front half", d);
        d.erase(d.end() - 1); line("erase last", d);
        d.erase(d.end() - 3); line("erase back half", d);
        d.erase(d.begin() + 2, d.begin() + 8); line("erase front range", d);
        d.erase(d.end() - 9, d.end() - 2); line("erase back range", d);
        d.pop_back(); d.pop_front(); line("pop", d);
        d.resize(4); line("smaller", d);
        d.resize(6); line("larger", d);
        d.resize(7, two); line("larger copy", d);
        d.shrink_to_fit(); line("shrink", d);
        std::deque<Loud> k(d); line("copy", k);
        k.resize(2);
        k = d; line("copy assign", k);
        d.resize(3);
        k = d; line("smaller assign", k);
        k = std::move(d); line("move assign", k);
        d = {1, 2}; line("list", d);
        d.assign(raw, raw + 3); line("assign", d);
        d.assign(2, two); line("assign n", d);
        const std::list<int> chain{31, 32, 33};
        d.assign(chain.begin(), chain.end()); line("assign chain", d);
        d.insert(d.begin() + 1, chain.begin(), chain.end()); line("insert chain", d);
        d.assign(Source{1}, Source{5}); line("assign source", d);
        d.swap(k); line("swap", d);
        d.clear(); line("clear", d);
        std::deque<Loud> three(3); line("three", three);
        std::deque<Loud> filled(2, two); line("filled", filled);
        std::deque<Loud> read(Source{7}, Source{9}); line("read", read);
    }
    std::printf("\n");
    return 0;
}
`,
    }),
    tut({
        id: "t_init_list_lifetime", stage: 12, status: "supported", title: "T206: How long the array behind a braced list lives",
        code: c`#include <cstdio>
#include <initializer_list>
struct L {
    int n;
    L(int v) : n(v) { std::printf("+%d ", n); }
    L(const L &o) : n(o.n) { std::printf("c%d ", n); }
    ~L() { std::printf("~%d ", n); }
};
struct Box {
    int sum = 0;
    Box(std::initializer_list<L> l) { for (const L &x : l) sum += x.n; std::printf("box "); }
    Box(int, std::initializer_list<L> l) { for (const L &x : l) sum += x.n; std::printf("box2 "); }
    ~Box() { std::printf("~box "); }
};
struct Holder {
    Box b{L(7), L(8)};
    Holder() { std::printf("holder "); }
};
static void take(const Box &b) { std::printf("take%d ", b.sum); }
int main() {
    L a(1);
    { Box b{a, a}; std::printf("| "); }
    std::printf("\n");
    { Box b = {a, L(3)}; std::printf("| "); }
    std::printf("\n");
    { Box b({a, 4}); std::printf("| "); }
    std::printf("\n");
    { Box b(1, {a, 5}); std::printf("| "); }
    std::printf("\n");
    { Box b = Box{a, 6}; std::printf("| "); }
    std::printf("\n");
    { take({a, 7}); std::printf("| "); }
    std::printf("\n");
    { const Box &r = {a, 8}; std::printf("| %d ", r.sum); }
    std::printf("\n");
    { std::initializer_list<L> l = {a, 9}; std::printf("| %d ", (int)l.size()); }
    std::printf("\n");
    { std::initializer_list<L> l{a, 9}; std::printf("| %d ", (int)l.size()); }
    std::printf("\n");
    { auto l = {L(1), L(2)}; std::printf("| %d ", (int)l.size()); }
    std::printf("\n");
    { Holder h; std::printf("| "); }
    std::printf("\n");
    { Box bs[] = {{a, 1}, {a, 2}}; std::printf("| %d ", bs[1].sum); }
    std::printf("\n");
    { Box *p = new Box{a, 2}; std::printf("| "); delete p; }
    std::printf("\n");
    return 0;
}
`,
    }),
    tut({
        id: "t_class_named_early", stage: 12, status: "supported", title: "T207: A template argument class that is still being defined",
        code: c`#include <cstdio>
/* A template argument that is a class template name must not complete that class. */
template <typename T> struct Node { Node *next; T value; };
template <typename T> struct Alloc { using value_type = T; T *get() { return nullptr; } static int size() { return sizeof(T); } };
template <typename A> struct Traits {
    using type = typename A::value_type;
    using pointer = type *;
    static pointer none() { return nullptr; }
};
template <typename T> struct List {
    using node = Node<T>;
    using traits = Traits<Alloc<node>>;
    typename traits::pointer first = nullptr;
    int size() const { return Alloc<node>::size(); }
};
struct Folder { int id; List<Folder> inside; };
int main() {
    Folder f{3, {}};
    std::printf("%d %d %d\n", f.id, f.inside.first == nullptr, f.inside.size() == (int)sizeof(Node<Folder>));
    return 0;
}
`,
    }),
    tut({
        id: "t_class_completed_on_use", stage: 12, status: "supported", title: "T208: Classes that only a pointer or reference named before their use",
        code: c`#include <cstdio>
#include <type_traits>
/* Each kind of use of a pointer or reference to a class that nothing completed before. */
template <int N> struct Base { int b = N; int base() const { return b; } };
template <int N> struct C : Base<N> {
    int v = N * 10;
    int get() const { return v; }
    static int s() { return N; }
    int operator()(int x) const { return x + v; }
    int operator[](int i) const { return v + i; }
    C &operator++() { ++v; return *this; }
    C &operator+=(int x) { v += x; return *this; }
    operator int() const { return v; }
    int *begin() { return &v; }
    int *end() { return &v + 1; }
    friend int hidden(const C &c) { return c.v + 1; }
    friend bool operator==(const C &a, const C &b) { return a.v == b.v; }
    ~C() { std::printf("~%d ", N); }
};
template <int N> void *raw() { return ::operator new(sizeof(C<N>) * 3); }
static char room[64 * 40];
template <int N> C<N> *at() { return reinterpret_cast<C<N> *>(room + 64 * N); }

static int arrow(C<1> *p) { return p->v; }
static int method(C<2> *p) { return p->get(); }
static int ref(C<3> &r) { return r.v; }
static int call(C<4> &r) { return r(1); }
static int index(C<5> &r) { return r[2]; }
static int conv(C<6> &r) { return r; }
static int inc(C<7> &r) { ++r; r += 2; return r.v; }
static int adl(C<8> &r) { return hidden(r); }
static int equal(C<9> &a, C<9> &b) { return a == b; }
static int up(C<10> *p) { Base<10> *b = p; return b->b; }
static int up_ref(C<11> &r) { const Base<11> &b = r; return b.b; }
static int down(Base<12> *b) { return static_cast<C<12> *>(b)->v; }
static long step(C<13> *p) { return (char *)(p + 2) - (char *)p == 2 * (long)sizeof(int) * 2; }
static long diff(C<14> *p, C<14> *q) { return q - p; }
static int sub(C<15> *p) { return p[1].v; }
static int star(C<16> *p) { return (*p).v; }
static int copy(C<17> &r) { auto c = r; return c.v; }
static int loop(C<18> &r) { int n = 0; for (int x : r) n += x; return n; }
static int destroy(C<19> *p) { p->~C(); return 1; }
static int member(C<20> *p) { int C<20>::*m = &C<20>::v; return p->*m; }
static int overload(const void *) { return 0; }
static int overload(const Base<21> *) { return 1; }
static int choose(C<21> *p) { return overload(p); }
static int next(C<22> *p) { ++p; return (int)((char *)p - (room + 64 * 22)) == (int)sizeof(C<22>); }
static int cond(bool x, C<23> *p, Base<23> *q) { return (x ? p : q)->b; }
static int compare(C<24> *p, Base<24> *q) { return p == q; }
static int through(C<25> **p) { return (*p)->v; }
template <typename T> int deduce(const Base<26> &, T *p) { return p->b; }
static int infer(C<26> *p) { return deduce(*p, p); }
struct Keep {
    C<27> *p;
    C<28> &r;
    int sum() const { return p->v + r.v; }
};
static int kept(C<27> *p, C<28> &r) { return Keep{p, r}.sum(); }
static int lambda(C<29> *p) { return [p] { return p->v; }(); }
static int trait(C<30> *) { return std::is_base_of_v<Base<30>, C<30>>; }
using P31 = C<31> *;
static int alias(P31 p) { return p->v; }
static int assign(C<32> &a, C<32> &b) { b.v = 5; a = b; return a.v; }
static int comma(C<33> *p) { return (0, p)->base(); }
static C<34> *give(C<34> *p) { return p; }
static int given(C<34> *p) { return give(p)->v; }
static int structured(C<35> *p) { auto &[x] = static_cast<Base<35> &>(*p); return x; }

template <int N> C<N> *make() { return new (at<N>()) C<N>; }
inline void *operator new(std::size_t, C<36> *p) { return p; }
#include <new>

int main() {
    C<9> *nine = make<9>();
    std::printf("%d %d %d %d %d\n", arrow(make<1>()), method(make<2>()), ref(*make<3>()), call(*make<4>()), index(*make<5>()));
    std::printf("%d %d %d %d\n", conv(*make<6>()), inc(*make<7>()), adl(*make<8>()), equal(*nine, *nine));
    std::printf("%d %d %d %ld %ld\n", up(make<10>()), up_ref(*make<11>()), down(make<12>()), step(at<13>()), diff(at<14>(), at<14>() + 3));
    make<15>();
    std::printf("%d %d %d %d %d\n", sub(at<15>()) != -1, star(make<16>()), copy(*make<17>()), loop(*make<18>()), destroy(make<19>()));
    std::printf("%d %d %d %d %d\n", member(make<20>()), choose(make<21>()), next(at<22>()), cond(true, make<23>(), nullptr), compare(at<24>(), at<24>()));
    C<25> *p25 = make<25>();
    std::printf("%d %d %d %d %d\n", through(&p25), infer(make<26>()), kept(make<27>(), *make<28>()), lambda(make<29>()), trait(nullptr));
    C<32> a, b;
    std::printf("%d %d %d %d %d\n", alias(make<31>()), assign(a, b), comma(make<33>()), given(make<34>()), structured(make<35>()));
    return 0;
}
`,
    }),
    tut({
        id: "t_class_completed_in_operators", stage: 12, status: "supported", title: "T209: Operators, captures, bindings and steps that need the whole class",
        code: c`#include <cstdio>
#include <new>
#include <utility>
/* More uses of classes that only a pointer or reference named so far. */
template <int N> struct Base { int b = N; virtual ~Base() {} virtual int who() const { return N; } };
template <int N> struct C : Base<N> {
    int v = N * 10;
    int who() const override { return N + 100; }
    C *self() { return this; }
    C &me() { return *this; }
    explicit operator bool() const { return v > 0; }
    static int count() { return N; }
    enum { size = N * 2 };
    using type = int;
    friend int near(const C *p) { return p->v; }
    friend C operator+(const C &a, int n) { C r = a; r.v += n; return r; }
};
template <int N> struct P { int x, y; };
template <int N> struct Guard {
    int *n;
    explicit Guard(int *p) : n(p) {}
    ~Guard() { *n += N; }
};

static void free_it(C<1> *p) { delete p; }
static void free_all(C<2> *p) { delete[] p; }
static int friend_of(C<3> *p) { return near(p); }
static int plus(C<4> &r) { return (r + 5).v; }
static int truth(C<5> &r) { if (r) return 1; return 0; }
static int negated(C<6> &r) { return !r; }
static int copy_capture(C<7> &r) { return [r] { return r.v; }(); }
static int init_capture(C<8> &r) { return [c = r] { return c.v; }(); }
static int moved(C<9> &r) { C<9> c = std::move(r); return c.v; }
static int virt(C<10> *p) { return static_cast<Base<10> *>(p)->who() + p->who(); }
static int bind(P<11> &r) { auto [x, y] = r; return x * y; }
static int bind_ref(P<12> *p) { auto &[x, y] = *p; x = 9; return p->x + y; }
static int minus(P<13> *a, P<13> *b) { return (int)(a - b); }
static int before(P<14> *a) { a -= 1; a--; --a; return (a + 3)->x; }
static int plus_assign(P<15> *a) { a += 1; return a->x; }
static int reversed(P<16> *a) { return 1[a].y; }
static int size_of(P<17> &r) { return (int)(sizeof r + sizeof(P<18>) + sizeof(P<19> &)); }
static int fn_ptr(P<20> *(*f)(P<20> *), P<20> *p) { return f(p)->x; }
static P<20> *same(P<20> *p) { return p; }
static int nested(P<21> *(&arr)[2]) { return arr[1]->y; }
static int assign(P<22> &a, const P<22> &b) { a = b; return a.y; }
static int ternary(bool c, P<23> &a, P<23> &b) { return (c ? a : b).x; }
static int range(P<24> (&a)[2]) { int n = 0; for (auto &q : a) n += q.x; return n; }
static int by_value(P<25> q) { return q.x; }
static int pass(P<25> &r) { return by_value(r); }
static int name_type(C<26> *p) { typename C<26>::type n = p->v; return n + C<26>::size + C<26>::count(); }
static int deduced(C<27> *p) { auto *q = p; auto &r = *q; return r.me().self()->v; }
static int placed(void *m) { Guard<28> *g; int n = 0; g = new (m) Guard<28>(&n); g->~Guard(); return n; }
static bool null(C<29> *p) { return p == nullptr || !p; }
template <typename T> int first(T *p) { return p->x; }
template <typename T> int second(const T &r) { return r.y; }
static int generic(P<30> *p, P<31> &r) { return first(p) + second(r); }
static int to_void(C<32> *p) { void *q = p; return static_cast<C<32> *>(q)->v; }
static int dyn(const C<33> &r) { const Base<33> &b = r; return static_cast<const C<33> &>(b).v; }

int main() {
    free_it(new C<1>);
    free_all(new C<2>[3]);
    C<3> c3; C<4> c4; C<5> c5; C<6> c6; C<7> c7; C<8> c8; C<9> c9; C<10> c10;
    std::printf("%d %d %d %d %d %d %d %d\n", friend_of(&c3), plus(c4), truth(c5), negated(c6), copy_capture(c7), init_capture(c8), moved(c9), virt(&c10));
    P<11> p11{3, 4}; P<12> p12{1, 2}; P<13> p13[4]; P<14> p14[4] = {{1, 1}, {2, 2}, {3, 3}, {4, 4}}; P<15> p15[2] = {{1, 2}, {3, 4}};
    P<16> p16[2] = {{1, 2}, {3, 4}}; P<17> p17{};
    std::printf("%d %d %d %d %d %d %d\n", bind(p11), bind_ref(&p12), minus(p13 + 3, p13), before(p14 + 3), plus_assign(p15), reversed(p16), size_of(p17));
    P<20> p20{8, 9}; P<21> p21{5, 6}; P<21> *a21[2] = {&p21, &p21}; P<22> x22{1, 2}, y22{3, 4}; P<23> x23{1, 2}, y23{3, 4};
    P<24> a24[2] = {{1, 2}, {3, 4}}; P<25> p25{7, 7};
    std::printf("%d %d %d %d %d %d\n", fn_ptr(same, &p20), nested(a21), assign(x22, y22), ternary(false, x23, y23), range(a24), pass(p25));
    C<26> c26; C<27> c27; alignas(8) char room[64]; P<30> p30{1, 2}; P<31> p31{3, 4}; C<32> c32; C<33> c33;
    std::printf("%d %d %d %d %d %d %d\n", name_type(&c26), deduced(&c27), placed(room), null(nullptr), generic(&p30, p31), to_void(&c32), dyn(c33));
    return 0;
}
`,
    }),
    tut({
        id: "t_sizeof_and_enumerators", stage: 12, status: "supported", title: "T210: sizeof of references and enumerators of class templates",
        code: c`#include <cstdio>
template <int N> struct P { int x, y; };
template <int N> struct E {
    enum { size = N * 2 };
    enum Named { one = N + 1 };
    static const int fixed = N + 2;
    int v;
};
struct Plain { enum { size = 5 }; };
static int a(P<1> &r) { return (int)sizeof r; }
static int b() { return (int)sizeof(P<2>); }
static int c() { return (int)sizeof(P<3> &); }
static int d(E<4> *p) { return p != nullptr ? E<4>::size : 0; }
static int e(E<5> *) { return E<5>::size; }
static int f() { return E<6>::size; }
static int g() { E<7> o; o.v = 1; return E<7>::size + o.v; }
static int h() { return E<8>::one * 100 + E<8>::fixed; }
static int i(E<9> *) { int n = 1; return n + E<9>::size + E<9>::one; }
static int j(E<9> *p) { return p->size; }
int main() {
    P<1> p{};
    E<9> n{};
    std::printf("%d %d %d\n", a(p), b(), c());
    std::printf("%d %d %d %d %d %d %d %d\n", d(nullptr), e(nullptr), f(), g(), h(), i(nullptr), j(&n), (int)Plain::size);
    std::printf("%d %d\n", (int)sizeof(char &), (int)sizeof(double &));
    return 0;
}
`,
    }),
    tut({
        id: "t_members_through_template", stage: 12, status: "supported", title: "T211: Members named through a class template",
        code: c`#include <cstdio>
/* Members named through a class template: Base<N>::member. */
template <int N> struct Base {
    enum { size = N * 2 };
    enum Kind { low = N, high };
    enum class Tone { soft = N + 5 };
    int b = N;
    int list[3] = {N, N + 1, N + 2};
    static int count;
    static constexpr int limit = N + 9;
    int get() const { return b; }
    static int twice() { return 2 * N; }
    struct Inner { static constexpr int deep = N + 50; enum { floor = N + 60 }; };
    using Self = Base;
};
template <int N> int Base<N>::count = N * 7;
template <typename T> using Alias = Base<sizeof(T)>;

struct Plain : Base<3> {
    int b = 100;
    int own() const { return b + Base<3>::b + this->Base<3>::b; }
    int arr() const { return Base<3>::list[2] + Base<3>::get() + Base<3>::twice(); }
    int more() { Base<3>::b = 8; int *p = &(Base<3>::b); return *p + Base::size; }
    int put() { return Base<3>::Inner::deep + Base<3>::Inner::floor + Base<3>::Self::size; }
};
template <typename T> struct Dep : Base<sizeof(T)> {
    using B = Base<sizeof(T)>;
    int f() const { return B::b + Base<sizeof(T)>::b + B::size + Base<sizeof(T)>::high; }
};
int global[Base<4>::size];
int main() {
    Plain p;
    std::printf("%d %d %d %d\n", p.own(), p.arr(), p.more(), p.put());
    std::printf("%d %d %d\n", Dep<int>().f(), Dep<char>().f(), (int)(sizeof global / sizeof global[0]));
    std::printf("%d %d %d %d\n", Base<5>::size, Base<6>::low, Base<7>::high, Base<7>::Kind::high);
    std::printf("%d %d %d %d\n", Base<8>::count, Base<8>::limit, Base<8>::twice(), (int)Base<8>::Tone::soft);
    std::printf("%d %d %d\n", Alias<int>::size, Alias<char>::count, (int)sizeof(Base<9>::list));
    std::printf("%d %d\n", (int)sizeof(Base<9>::b), p.size + p.Base<3>::high);
    switch (p.b % 5) { case Base<0>::size: std::printf("zero\n"); }
    return 0;
}
`,
    }),
    tut({
        id: "t_inherited_class_name", stage: 12, status: "supported", title: "T212: The name of a base class template used in derived classes",
        code: c`#include <cstdio>
/* A base class template's own name, used without arguments in the classes that derive from it. */
template <int N> struct Base {
    int b;
    enum { size = N };
    explicit Base(int v = N) : b(v) {}
    int get() const { return b; }
    static int twice() { return N * 2; }
};
struct Mid : Base<3> {
    Mid() : Base(30) {}
    int first() { return Base::size; }
    int second() { return Base::b + Base::get() + Base::twice(); }
    Base &up() { return *this; }
    int copy() { Base c(7); Base d = c; return d.b + (int)sizeof(Base); }
};
struct Low : Mid {
    int third() { return Base::size + Mid::Base::b; }
};
namespace far { template <typename T> struct Hidden { T t = 5; static constexpr int k = 6; }; }
struct User : far::Hidden<int> {
    int fourth() { return Hidden::t + Hidden::k; }
};
int main() {
    Mid m; Low l; User u;
    std::printf("%d %d %d %d\n", m.first(), m.second(), m.up().b, m.copy());
    std::printf("%d %d %d\n", l.third(), u.fourth(), l.Base::b + u.Hidden::t);
}
`,
    }),
    tut({
        id: "t_stack_queue_members", stage: 12, status: "supported", title: "T213: std::stack and std::queue: every member, guide and comparison",
        code: c`#include <array>
#include <cstdio>
#include <deque>
#include <list>
#include <memory>
#include <queue>
#include <stack>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>
/* Every member of std::stack and std::queue. */
struct Point {
    int x, y;
    Point(int a, int b) : x(a), y(b) {}
};
template <typename S> static void drain(const char *name, S s) {
    std::printf("%s %d:", name, (int)s.size());
    while (!s.empty()) {
        std::printf(" %d", s.top());
        s.pop();
    }
    std::printf("\n");
}
template <typename Q> static void run(const char *name, Q q) {
    std::printf("%s %d:", name, (int)q.size());
    while (!q.empty()) {
        std::printf(" %d", q.front());
        q.pop();
    }
    std::printf("\n");
}
template <typename Q> static void compare(const Q &a, const Q &b) {
    std::printf("%d%d%d%d%d%d\n", a == b, a != b, a < b, a > b, a <= b, a >= b);
}

/* The container and its name are open to classes that derive from the adaptor. */
struct Peek : std::stack<int> {
    using std::stack<int>::stack;
    int at(int i) const { return c[i]; }
    void clear() { c.clear(); }
};
struct Line : std::queue<int> {
    int sum() const {
        int n = 0;
        for (int v : c) n += v;
        return n;
    }
};

using S = std::stack<int>;
using Q = std::queue<int>;
static_assert(std::is_same_v<S::container_type, std::deque<int>>);
static_assert(std::is_same_v<S::value_type, int> && std::is_same_v<S::reference, int &>);
static_assert(std::is_same_v<S::const_reference, const int &> && std::is_same_v<S::size_type, std::size_t>);
static_assert(std::is_same_v<Q::container_type, std::deque<int>>);
static_assert(std::is_same_v<Q::value_type, int> && std::is_same_v<Q::reference, int &>);
static_assert(std::is_same_v<std::queue<int, std::list<int>>::container_type, std::list<int>>);
static_assert(!std::is_convertible_v<std::deque<int>, S> && !std::is_convertible_v<std::deque<int>, Q>);
static_assert(std::is_constructible_v<S, const std::deque<int> &> && !std::is_constructible_v<S, std::vector<int>>);
static_assert(std::uses_allocator_v<S, std::allocator<int>> && !std::uses_allocator_v<S, int>);
static_assert(std::uses_allocator_v<Q, std::allocator<char>> && !std::uses_allocator_v<Q, char *>);
static_assert(std::is_constructible_v<Q, std::allocator<int>> && !std::is_constructible_v<Q, int>);
static_assert(std::is_same_v<decltype(std::declval<const S &>().top()), const int &>);
static_assert(std::is_same_v<decltype(std::declval<const Q &>().back()), const int &>);
static_assert(std::is_same_v<decltype(std::declval<std::stack<Point> &>().emplace(1, 2)), Point &>);
static_assert(std::is_same_v<decltype(std::declval<std::queue<Point> &>().emplace(1, 2)), Point &>);
static_assert(std::is_same_v<decltype(std::declval<Q &>().push(1)), void>);
static_assert(sizeof(S) == sizeof(std::deque<int>) && sizeof(Q) == sizeof(std::deque<int>));

int main() {
    S s;
    std::printf("%d %d\n", s.empty(), (int)s.size());
    for (int i = 1; i <= 5; ++i) s.push(i * i);
    s.top() += 100;
    const S &cs = s;
    std::printf("%d %d %d\n", cs.top(), (int)cs.size(), cs.empty());
    drain("copy", s);
    drain("moved", std::move(s));

    const std::deque<int> d{4, 5, 6};
    const std::vector<int> v{7, 8, 9};
    drain("from deque", S(d));
    drain("over vector", std::stack<int, std::vector<int>>(v));
    drain("over list", std::stack<int, std::list<int>>(std::list<int>{1, 2, 3}));
    run("from deque", Q(d));
    run("over list", std::queue<int, std::list<int>>(std::list<int>{1, 2, 3}));

    std::allocator<int> a;
    drain("alloc", S(a));
    drain("alloc copy", S(d, a));
    drain("alloc move", S(std::deque<int>{3, 2}, a));
    const S other(d);
    drain("alloc stack", S(other, a));
    drain("alloc moved stack", S(S(d), a));
    run("alloc", Q(a));
    run("alloc copy", Q(d, a));
    run("alloc move", Q(std::deque<int>{3, 2}, a));
    const Q line(d);
    run("alloc queue", Q(line, a));
    run("alloc moved queue", Q(Q(d), a));

    Q q;
    for (int i = 0; i < 6; ++i) q.push(i);
    q.front() = 50;
    q.back() = 60;
    q.pop();
    const Q &cq = q;
    std::printf("%d %d %d %d\n", cq.front(), cq.back(), (int)cq.size(), cq.empty());

    std::stack<Point> ps;
    std::queue<Point, std::list<Point>> pq;
    ps.emplace(1, 2).x = 10;
    ps.emplace(3, 4);
    pq.emplace(5, 6).y = 60;
    pq.emplace(7, 8);
    std::printf("%d %d %d %d\n", ps.top().x, ps.top().y, pq.front().x, pq.front().y);
    ps.pop();
    std::printf("%d %d\n", ps.top().x, ps.top().y);

    std::stack<std::string> words;
    std::string w = "a word longer than the short buffer";
    words.push(w);
    words.push(std::move(w));
    words.emplace(3, 'x');
    std::printf("%s %d %d\n", words.top().c_str(), (int)words.size(), (int)w.size());
    std::queue<std::unique_ptr<int>> owners;
    owners.push(std::make_unique<int>(4));
    owners.emplace(new int(5));
    std::queue<std::unique_ptr<int>> taken = std::move(owners);
    std::printf("%d %d %d\n", *taken.front(), *taken.back(), (int)owners.size());

    S x(d), y(std::deque<int>{4, 6});
    compare(x, y);
    compare(x, x);
    compare(y, x);
    compare(Q(d), Q(std::deque<int>{4, 5}));
    x.swap(y);
    drain("swapped", x);
    swap(x, y);
    drain("back", x);
    std::swap(x, y);
    drain("std::swap", x);
    Q m(d), n;
    m.swap(n);
    std::printf("%d %d\n", (int)m.size(), (int)n.size());
    swap(m, n);
    std::printf("%d %d\n", (int)m.size(), (int)n.size());

    std::stack from_deque(d);
    std::stack from_vector(v);
    std::queue from_list(std::list<char>{'a', 'b'});
    std::stack with_alloc(v, std::allocator<int>());
    std::queue queue_alloc(d, std::allocator<int>());
    std::stack copied(from_vector);
    static_assert(std::is_same_v<decltype(from_deque), std::stack<int>>);
    static_assert(std::is_same_v<decltype(from_vector), std::stack<int, std::vector<int>>>);
    static_assert(std::is_same_v<decltype(from_list), std::queue<char, std::list<char>>>);
    static_assert(std::is_same_v<decltype(with_alloc), std::stack<int, std::vector<int>>>);
    static_assert(std::is_same_v<decltype(queue_alloc), std::queue<int>>);
    static_assert(std::is_same_v<decltype(copied), std::stack<int, std::vector<int>>>);
    std::printf("%d %d %c %d %d %d\n", from_deque.top(), from_vector.top(), from_list.back(), with_alloc.top(), queue_alloc.front(), copied.top());

    Peek p;
    for (int i = 0; i < 4; ++i) p.push(i + 20);
    std::printf("%d %d\n", p.at(0), p.at(3));
    p.clear();
    std::printf("%d\n", p.empty());
    Line l;
    for (int i = 0; i < 4; ++i) l.push(i);
    std::printf("%d\n", l.sum());

    S assigned;
    assigned = from_deque;
    drain("assigned", assigned);
    assigned = S();
    std::printf("%d\n", (int)assigned.size());
    std::stack<bool, std::vector<bool>> bits;
    bits.push(true);
    bits.push(false);
    bits.top() = true;
    std::printf("%d %d\n", (int)bits.top(), (int)bits.size());
    return 0;
}
`,
    }),
    tut({
        id: "t_priority_queue_members", stage: 12, status: "supported", title: "T214: std::priority_queue: every constructor, guide and member, and a random test",
        code: c`#include <cstdio>
#include <deque>
#include <functional>
#include <memory>
#include <queue>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>
/* Every member of std::priority_queue. */
template <typename Q> static void drain(const char *name, Q q) {
    std::printf("%s %d:", name, (int)q.size());
    while (!q.empty()) {
        std::printf(" %d", q.top());
        q.pop();
    }
    std::printf("\n");
}
struct ByLast {
    int base;
    explicit ByLast(int b = 10) : base(b) {}
    bool operator()(int a, int b) const { return a % base < b % base; }
};
struct Job {
    int priority;
    std::string name;
    Job(int p, std::string n) : priority(p), name(std::move(n)) {}
    friend bool operator<(const Job &a, const Job &b) { return a.priority < b.priority; }
};
static bool shorter(const std::string &a, const std::string &b) { return a.size() > b.size(); }

/* The container and the comparison are open to classes that derive from the queue. */
struct Heap : std::priority_queue<int> {
    void show() const {
        for (int v : c) std::printf("%d ", v);
        std::printf("%d\n", comp(1, 2));
    }
};

using P = std::priority_queue<int>;
using V = std::vector<int>;
static_assert(std::is_same_v<P::container_type, V> && std::is_same_v<P::value_compare, std::less<int>>);
static_assert(std::is_same_v<P::value_type, int> && std::is_same_v<P::const_reference, const int &>);
static_assert(std::is_same_v<decltype(std::declval<P &>().top()), const int &>);
static_assert(std::is_same_v<decltype(std::declval<P &>().emplace(1)), void>);
static_assert(std::is_convertible_v<std::less<int>, P> == false && std::uses_allocator_v<P, std::allocator<int>>);
static_assert(!std::uses_allocator_v<P, int> && !std::is_constructible_v<P, int, int>);

int main() {
    P p;
    std::printf("%d %d\n", p.empty(), (int)p.size());
    for (int v : {5, 1, 8, 3, 9, 2, 8}) p.push(v);
    const P &cp = p;
    std::printf("%d %d %d\n", cp.top(), (int)cp.size(), cp.empty());
    drain("copy", p);
    drain("moved", std::move(p));

    const V v{31, 12, 53, 24, 45};
    const int raw[] = {17, 28, 19, 30};
    const std::greater<int> more;
    drain("range", P(v.begin(), v.end()));
    drain("range greater", std::priority_queue<int, V, std::greater<int>>(v.begin(), v.end(), more));
    drain("comp and container", P(std::less<int>(), v));
    drain("comp and moved", P(std::less<int>(), V{3, 1, 2}));
    drain("range, comp, container", P(raw, raw + 4, std::less<int>(), v));
    drain("range, comp, moved", P(raw, raw + 4, std::less<int>(), V{99, 1}));
    drain("over deque", std::priority_queue<int, std::deque<int>>(raw, raw + 4));
    std::priority_queue<int, V, ByLast> last(ByLast(7));
    for (int x : v) last.push(x);
    std::printf("last %d\n", last.top());
    drain("last digit", std::priority_queue<int, V, ByLast>(v.begin(), v.end()));

    std::allocator<int> a;
    const std::less<int> less;
    const P source(v.begin(), v.end());
    drain("alloc", P(a));
    drain("comp, alloc", P(less, a));
    drain("comp, container, alloc", P(less, v, a));
    drain("comp, moved, alloc", P(less, V{6, 7}, a));
    drain("queue, alloc", P(source, a));
    drain("moved queue, alloc", P(P(source), a));
    drain("range, alloc", P(raw, raw + 4, a));
    drain("range, comp, alloc", P(raw, raw + 4, less, a));
    drain("range, comp, container, alloc", P(raw, raw + 4, less, v, a));
    drain("range, comp, moved, alloc", P(raw, raw + 4, less, V{100}, a));

    std::priority_queue<Job> jobs;
    jobs.push(Job(2, "write"));
    jobs.emplace(5, "a name longer than the short buffer");
    jobs.emplace(1, "rest");
    Job extra(3, "test");
    jobs.push(extra);
    jobs.push(std::move(extra));
    std::printf("%d:", (int)jobs.size());
    for (; !jobs.empty(); jobs.pop()) std::printf(" %d=%s", jobs.top().priority, jobs.top().name.c_str());
    std::printf("\n");

    std::priority_queue<std::string, std::vector<std::string>, bool (*)(const std::string &, const std::string &)> words(shorter);
    for (const char *w : {"pear", "fig", "banana", "kiwis"}) words.push(w);
    for (; !words.empty(); words.pop()) std::printf("%s ", words.top().c_str());
    std::printf("\n");
    int calls = 0;
    auto count = [&calls](int x, int y) { ++calls; return x > y; };
    std::priority_queue<int, V, decltype(count)> counted(count);
    for (int x : v) counted.push(x);
    std::printf("%d after %d calls\n", counted.top(), calls);
    counted.pop();
    std::printf("%d after %d calls\n", counted.top(), calls);
    std::priority_queue<int, V, std::function<bool(int, int)>> any(count);
    any.push(4);
    any.push(3);
    std::printf("%d\n", any.top());
    std::priority_queue<std::unique_ptr<int>> owners;
    owners.push(std::make_unique<int>(4));
    owners.emplace(new int(5));
    std::printf("%d\n", (int)owners.size());
    std::priority_queue<std::pair<int, char>, std::vector<std::pair<int, char>>, std::greater<>> pairs;
    pairs.push({2, 'b'});
    pairs.push({1, 'z'});
    pairs.emplace(1, 'a');
    std::printf("%d%c\n", pairs.top().first, pairs.top().second);

    P x(v.begin(), v.end()), y;
    x.swap(y);
    std::printf("%d %d\n", (int)x.size(), (int)y.size());
    swap(x, y);
    std::printf("%d %d\n", (int)x.size(), (int)y.size());
    y = x;
    drain("assigned", y);

    std::priority_queue g1(more, v);
    std::priority_queue g2(v.begin(), v.end());
    std::priority_queue g3(v.begin(), v.end(), more);
    std::priority_queue g4(v.begin(), v.end(), more, std::deque<int>{1});
    std::priority_queue g5(more, v, a);
    std::priority_queue g6(v.begin(), v.end(), a);
    std::priority_queue g7(v.begin(), v.end(), more, a);
    std::priority_queue g8(v.begin(), v.end(), more, v, a);
    using G = std::priority_queue<int, V, std::greater<int>>;
    static_assert(std::is_same_v<decltype(g1), G> && std::is_same_v<decltype(g2), P> && std::is_same_v<decltype(g3), G>);
    static_assert(std::is_same_v<decltype(g4), std::priority_queue<int, std::deque<int>, std::greater<int>>>);
    static_assert(std::is_same_v<decltype(g5), G> && std::is_same_v<decltype(g6), P>);
    static_assert(std::is_same_v<decltype(g7), G> && std::is_same_v<decltype(g8), G>);
    std::printf("%d %d %d %d %d %d %d %d\n", g1.top(), g2.top(), g3.top(), g4.top(), g5.top(), g6.top(), g7.top(), (int)g8.size());

    Heap h;
    unsigned seed = 7;
    for (int i = 0; i < 20; ++i) {
        seed = seed * 1103515245u + 12345u;
        h.push((int)(seed >> 16) % 50);
        if (i % 4 == 3) h.pop();
        if (i % 5 == 4) h.show();
    }
    P big;
    long long sum = 0;
    for (int i = 0; i < 5000; ++i) {
        seed = seed * 1103515245u + 12345u;
        big.push((int)(seed >> 16) % 10000);
        if (i % 3 == 0) {
            sum = (sum * 31 + big.top()) % 1000003;
            big.pop();
        }
    }
    int before = 10000, sorted = 1;
    for (; !big.empty(); big.pop()) {
        sorted &= big.top() <= before;
        before = big.top();
        sum = (sum * 31 + before) % 1000003;
    }
    std::printf("%lld %d\n", sum, sorted);
    return 0;
}
`,
    }),
    tut({
        id: "t_adaptor_operations", stage: 12, status: "supported", title: "T215: Container adaptors: the copies, moves and comparisons they make",
        code: c`#include <cstdio>
#include <deque>
#include <list>
#include <queue>
#include <stack>
#include <utility>
#include <vector>
/* The order in which the container adaptors copy, move, compare and destroy. */
struct Loud {
    int n;
    explicit Loud(int v) : n(v) { std::printf("+%d ", n); }
    Loud(const Loud &o) : n(o.n) { std::printf("c%d ", n); }
    Loud(Loud &&o) noexcept : n(o.n) { o.n = 0; std::printf("m%d ", n); }
    Loud &operator=(const Loud &o) { n = o.n; std::printf("=c%d ", n); return *this; }
    Loud &operator=(Loud &&o) noexcept { n = o.n; o.n = 0; std::printf("=m%d ", n); return *this; }
    ~Loud() { std::printf("~%d ", n); }
    friend bool operator<(const Loud &a, const Loud &b) { std::printf("%d<%d ", a.n, b.n); return a.n < b.n; }
    friend bool operator==(const Loud &a, const Loud &b) { std::printf("%d==%d ", a.n, b.n); return a.n == b.n; }
};
struct Less {
    int id;
    explicit Less(int i = 0) : id(i) { std::printf("L%d ", id); }
    Less(const Less &o) : id(o.id) { std::printf("Lc%d ", id); }
    Less &operator=(const Less &o) { id = o.id; std::printf("L=%d ", id); return *this; }
    bool operator()(const Loud &a, const Loud &b) const { return a.n < b.n; }
};
/* Only the operations a stack or queue may ask of its container. */
struct Few {
    using value_type = int;
    using reference = int &;
    using const_reference = const int &;
    using size_type = unsigned;
    int data[8] = {};
    unsigned from = 0, to = 0;
    bool empty() const { std::printf("empty "); return from == to; }
    size_type size() const { std::printf("size "); return to - from; }
    reference front() { std::printf("front "); return data[from]; }
    const_reference front() const { std::printf("cfront "); return data[from]; }
    reference back() { std::printf("back "); return data[to - 1]; }
    const_reference back() const { std::printf("cback "); return data[to - 1]; }
    void push_back(const int &v) { std::printf("push "); data[to++] = v; }
    void push_back(int &&v) { std::printf("push&& "); data[to++] = v; }
    void pop_back() { std::printf("pop_back "); --to; }
    void pop_front() { std::printf("pop_front "); ++from; }
    template <typename... Args> int emplace_back(Args... args) { data[to++] = (args + ...); return 77; }
    friend bool operator==(const Few &, const Few &) { std::printf("== "); return true; }
    friend bool operator!=(const Few &, const Few &) { std::printf("!= "); return true; }
    friend bool operator<(const Few &, const Few &) { std::printf("< "); return true; }
    friend bool operator>(const Few &, const Few &) { std::printf("> "); return true; }
    friend bool operator<=(const Few &, const Few &) { std::printf("<= "); return true; }
    friend bool operator>=(const Few &, const Few &) { std::printf(">= "); return true; }
    friend void swap(Few &, Few &) { std::printf("swap "); }
};
template <typename T> static void all(const T &a, const T &b) {
    const int r = (a == b) + (a != b) + (a < b) + (a > b) + (a <= b) + (a >= b);
    std::printf(": %d\n", r);
}
static void end() { std::printf("\n"); }

int main() {
    {
        std::stack<Loud, std::vector<Loud>> s;
        Loud one(1);
        s.push(one);
        s.push(Loud(2));
        s.emplace(3);
        end();
        std::stack<Loud, std::vector<Loud>> t(s);
        end();
        std::stack<Loud, std::vector<Loud>> u(std::move(s));
        std::printf("%d", (int)s.size());
        end();
        std::printf("%d %d", t == u, t < u);
        end();
        t.pop();
        t = u;
        end();
    }
    end();
    {
        std::queue<Loud, std::list<Loud>> q;
        q.emplace(4);
        q.push(Loud(5));
        q.pop();
        std::queue<Loud, std::list<Loud>> r(q);
        end();
    }
    end();
    {
        std::priority_queue<Loud, std::vector<Loud>, Less> p(Less(1));
        end();
        for (int i : {3, 9, 4}) {
            p.emplace(i);
            end();
        }
        Loud six(6);
        p.push(six);
        end();
        p.push(Loud(7));
        end();
        p.pop();
        end();
        auto copy = p;
        end();
        auto moved = std::move(p);
        std::printf("%d", (int)p.size());
        end();
        copy.pop();
        copy = moved;
        end();
        std::vector<Loud> v;
        v.reserve(8);
        for (int i : {1, 5, 2}) v.emplace_back(i);
        end();
        std::priority_queue<Loud, std::vector<Loud>, Less> from(Less(2), v);
        end();
        std::priority_queue<Loud, std::vector<Loud>, Less> took(Less(3), std::move(v));
        end();
        std::priority_queue<Loud, std::vector<Loud>, Less> range(&copy.top(), &copy.top() + 1, Less(4));
        end();
        std::priority_queue<Loud, std::vector<Loud>, Less> plain(&copy.top(), &copy.top() + 1);
        end();
        std::priority_queue<Loud> usual;
        usual.emplace(1);
        usual.emplace(2);
        usual.pop();
        end();
    }
    end();
    std::stack<int, Few> fs;
    std::queue<int, Few> fq;
    const int lv = 5;
    fs.push(lv);
    fs.push(6);
    std::printf("%d ", fs.top());
    std::printf("%d ", std::as_const(fs).top());
    std::printf("%d ", (int)fs.size());
    fs.pop();
    std::printf("%d ", fs.empty());
    std::printf("%d", fs.emplace(1, 2, 3));
    end();
    fq.push(lv);
    fq.push(6);
    std::printf("%d %d ", fq.front(), fq.back());
    std::printf("%d ", std::as_const(fq).front());
    std::printf("%d ", std::as_const(fq).back());
    fq.pop();
    std::printf("%d", fq.emplace(4));
    end();
    all(fs, fs);
    all(fq, fq);
    fs.swap(fs);
    swap(fq, fq);
    end();
    return 0;
}
`,
    }),
    tut({
        id: "t_class_using_declarations", stage: 12, status: "supported", title: "T216: using-declarations in classes and inherited constructors",
        code: c`#include <cstdio>
#include <string>
#include <utility>
#include <vector>
/* using-declarations in classes: base members and inherited constructors. */
struct Shape {
    int w, h;
    const char *how;
    Shape() : w(1), h(1), how("default") {}
    explicit Shape(int s) : w(s), h(s), how("one") {}
    Shape(int a, int b, const char *m = "two") : w(a), h(b), how(m) {}
    template <typename T> Shape(T *p, int n) : w(static_cast<int>(*p)), h(n), how("template") {}
    int area() const { return w * h; }
    int scale(int k) const { return area() * k; }
    static int sides() { return 4; }
    using number = int;
    enum Kind { flat = 3, solid };
protected:
    int secret = 42;
    int hidden() const { return secret; }
    template <typename T> T twice(T v) const { return v + v; }
};
struct Named : Shape {
    using Shape::Shape;
    std::string name = "unnamed";
    int extra = w * 10;
};
struct Open : private Shape {
    using Shape::area;
    using Shape::hidden;
    using Shape::secret;
    using Shape::sides;
    using Shape::twice;
    using Shape::number;
    using Shape::flat;
    using Shape::scale;
    double scale(double k) const { return area() * k * 0.5; }
    Open() : Shape(3, 5) {}
};

template <typename T> struct Box {
    T v;
    Box(T a) : v(a) { std::printf("Box(%d) ", (int)a); }
    Box(const Box &) = default;
    Box(T a, T b) : v(a + b) {}
    T get() const { return v; }
    void put(T a) { v = a; }
protected:
    ~Box() { std::printf("~Box(%d) ", (int)v); }
};
struct IntBox : Box<int> {
    using Box<int>::Box;
    using Box<int>::put;
    void put(const char *s) { v = s[0]; }
};
template <typename T> struct Any : Box<T> {
    using Box<T>::Box;
    using Box<T>::get;
    using Box<T>::v;
    T sum() const { return get() + v; }
};
template <typename T> struct Via : Box<T> {
    using Base = Box<T>;
    using Base::Base;
    using Base::v;
    int marks = 5;
    T total() const { return v + marks; }
};
/* The derived class's own constructor wins over an inherited one with the same parameters. */
struct Own : Shape {
    using Shape::Shape;
    int from = 1;
    explicit Own(int s) : Shape(s, s, "own"), from(2) {}
};
struct Low : Named {
    using Named::Named;
    int low = 9;
};
struct Moves : std::vector<int> {
    using std::vector<int>::vector;
    using vector::operator=;
    using std::vector<int>::operator[];
    int operator[](const char *s) const { return (int)std::string(s).size(); }
};
template <typename... Fs> struct Count { static constexpr int n = sizeof...(Fs); };
template <typename F> struct Call : F {
    using F::operator();
    explicit Call(F f) : F(f) {}
    int operator()(const char *) const { return -1; }
};
template <typename F> Call(F) -> Call<F>;

int main() {
    Named a, b(4), c(2, 3), d(5, 6, "three");
    double x = 7.9;
    Named e(&x, 2);
    for (const Named *n : {&a, &b, &c, &d, &e}) {
        std::printf("%d %d %s %s %d\n", n->w, n->h, n->how, n->name.c_str(), n->extra);
    }
    Open o;
    Open::number k = 2;
    std::printf("%d %d %d %d %d %d %.1f %d\n", o.area(), o.hidden(), o.secret, Open::sides(), o.twice(8), o.scale(k), o.scale(2.0), Open::flat);
    {
        IntBox i(5), j(6, 7);
        i.put(3);
        std::printf("%d %d\n", i.get(), j.get());
        i.put("A");
        std::printf("%d\n", i.get());
        Any<int> y(8);
        Via<int> z(9), q(1, 2);
        std::printf("%d %d %d\n", y.sum(), z.total(), q.total());
        IntBox copy = i;
        std::printf("%d\n", copy.get());
    }
    Own w(6), u(1, 2);
    std::printf("\n%d %s %d | %d %s %d\n", w.w, w.how, w.from, u.w, u.how, u.from);
    Low l(3), m;
    std::printf("%d %s %d %d | %s\n", l.w, l.how, l.extra, l.low, m.how);
    Moves v{1, 2, 3}, r(4, 7);
    std::printf("%d %d %d %d %d\n", (int)v.size(), v[1], v["four"], (int)r.size(), r[3]);
    v = {9, 8};
    std::printf("%d %d\n", (int)v.size(), v[0]);
    Call call([](int n) { return n * 2; });
    std::printf("%d %d %d\n", call(21), call("text"), Count<int, char>::n);
    return 0;
}
`,
    }),
    tut({
        id: "t_inherited_constructors", stage: 12, status: "supported", title: "T217: Inherited constructors: which one is chosen, what is copied and what still runs",
        code: c`#include <cstdio>
#include <initializer_list>
#include <type_traits>
#include <utility>
/* Inherited constructors: what is copied, which one is chosen, and what still runs in the derived class. */
struct Loud {
    int n;
    explicit Loud(int v) : n(v) { std::printf("+%d ", n); }
    Loud(const Loud &o) : n(o.n) { std::printf("c%d ", n); }
    Loud(Loud &&o) : n(o.n) { o.n = 0; std::printf("m%d ", n); }
    ~Loud() { std::printf("~%d ", n); }
};
static Loud stamp(int n) { return Loud(n); }

struct Base {
    int kind = 0;
    Base() { std::printf("Base() "); }
    Base(Loud a) : kind(a.n) { std::printf("value "); }
    Base(const Loud &a, int b) : kind(a.n + b) { std::printf("ref "); }
    Base(Loud &&a, Loud b, char c = 'q') : kind(a.n * b.n + c) { std::printf("two "); }
    Base(std::initializer_list<int> l) : kind(100 + (int)l.size()) { std::printf("list "); }
    template <typename T> explicit Base(T *p) : kind((int)sizeof(T)) { std::printf("pointer%d ", p == nullptr); }
    Base(const Base &o) : kind(o.kind) { std::printf("copy "); }
    virtual int id() const { return kind; }
    virtual ~Base() { std::printf("~Base "); }
};
struct Mid : Base {
    using Base::Base;
    Loud mark{7};
    int id() const override { return kind * 10; }
};
struct Low : Mid {
    using Mid::Mid;
    Loud last = Loud(8);
};
static int ask(const Base &b) { return b.id(); }

struct Num {
    int v;
    constexpr Num(int a, int b = 2) : v(a * b) {}
    constexpr explicit Num(char) : v(-1) {}
};
struct Big : Num {
    using Num::Num;
    int more = v + 1;
};
constexpr Big big(5), five(5, 5);
static_assert(big.v == 10 && big.more == 11 && five.v == 25);
static_assert(std::is_convertible_v<int, Big> && !std::is_convertible_v<char *, Big>);
static_assert(std::is_constructible_v<Big, int, int> && !std::is_default_constructible_v<Big>);
static_assert(!std::is_constructible_v<Big, Num>);

struct Gone {
    Gone(int) {}
    Gone(char) = delete;
protected:
    Gone(int, int) {}
};
struct Kept : Gone {
    using Gone::Gone;
    static Kept make() { return Kept(1); }
};
static_assert(std::is_constructible_v<Kept, int> && !std::is_constructible_v<Kept, char>);
static_assert(!std::is_constructible_v<Kept, int, int>);

/* A base with a vtable pointer that only the derived class adds. */
struct Flat {
    int a, b;
    Flat(int x, int y) : a(x), b(y) {}
    int sum() const { return a + b; }
};
struct Tall : Flat {
    using Flat::Flat;
    using Flat::sum;
    virtual int sum(int k) const { return sum() * k; }
    virtual ~Tall() {}
};
/* using-declarations for types, operators, conversions and several names at once. */
template <typename T> struct Holder {
    using item = T;
    struct Inner { int deep = 6; };
    T value;
    Holder(T v) : value(v) {}
    operator T() const { return value; }
    T operator+(int n) const { return value + n; }
    T operator()(int n) const { return value * n; }
    template <typename U> T cast(U u) const { return value + (T)u; }
};
template <typename T> struct User : private Holder<T> {
    using Holder<T>::Holder;
    using typename Holder<T>::item;
    using typename Holder<T>::Inner;
    using Holder<T>::value, Holder<T>::cast;
    using Holder<T>::operator+;
    using Holder<T>::operator();
    using Holder<T>::operator T;
    item twice() const { return value * 2; }
    T operator+(const char *) const { return -1; }
};

int main() {
    {
        Mid a(stamp(1));
        std::printf("= %d\n", ask(a));
        Loud two(2);
        Mid b(two);
        std::printf("= %d\n", ask(b));
        Mid c(two, 3), d(std::move(two), stamp(4)), e{1, 2, 3}, f((short *)nullptr), g;
        std::printf("= %d %d %d %d %d\n", ask(c), ask(d), ask(e), ask(f), ask(g));
        Mid h(g);
        std::printf("= %d\n", ask(h));
        Low l(two, 5), m(&two);
        std::printf("= %d %d %d\n", ask(l), l.last.n, ask(m));
    }
    std::printf("\n");
    Tall t(3, 4);
    const Flat &f = t;
    std::printf("%d %d %d %d\n", t.sum(), t.sum(2), f.a, f.b);
    User<int> u(20);
    User<int>::Inner in;
    int plain = u;
    std::printf("%d %d %d %d %d %d %d %d\n", u.value, u.twice(), u + 1, u + "x", u(3), u.cast(2.9), in.deep, plain);
    Kept k = Kept::make();
    (void)k;
    return 0;
}
`,
    }),
    tut({
        id: "t_tuple_in_depth", stage: 12, status: "supported", title: "T218: std::tuple: every constructor, comparison, tuple_cat, apply and piecewise pairs",
        code: c`#include <array>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>
/* std::tuple: every constructor, assignment, access function and helper. */
struct Loud {
    int n;
    Loud(int v = 0) : n(v) { std::printf("+%d ", n); }
    Loud(const Loud &o) : n(o.n) { std::printf("c%d ", n); }
    Loud(Loud &&o) : n(o.n) { o.n = -1; std::printf("m%d ", n); }
    Loud &operator=(const Loud &o) { n = o.n; std::printf("=c%d ", n); return *this; }
    Loud &operator=(Loud &&o) { n = o.n; o.n = -2; std::printf("=m%d ", n); return *this; }
    ~Loud() { std::printf("~%d ", n); }
};
struct Only { explicit Only(int v) : v(v) {} int v; };
struct Lazy { explicit Lazy() {} };
struct Whole { int size; template <typename... T> Whole(const std::tuple<T...> &) : size((int)sizeof...(T)) {} };

/* An allocator-aware element, one with the allocator first and one with it last. */
struct Tag { using value_type = int; int id = 0; };
struct First {
    using allocator_type = Tag;
    int id, v;
    First(int v = 1) : id(-1), v(v) {}
    First(std::allocator_arg_t, const Tag &a, int v = 2) : id(a.id), v(v) {}
};
struct Last {
    using allocator_type = Tag;
    int id, v;
    Last(int v = 3) : id(-1), v(v) {}
    Last(const Tag &a) : id(a.id), v(4) {}
    Last(int v, const Tag &a) : id(a.id), v(v) {}
};

template <typename T, typename U> constexpr bool same = std::is_same_v<T, U>;
using Three = std::tuple<int, char, std::string>;
static_assert(std::tuple_size_v<Three> == 3 && std::tuple_size_v<const Three> == 3 && std::tuple_size_v<std::tuple<>> == 0);
static_assert(same<std::tuple_element_t<1, Three>, char> && same<std::tuple_element_t<2, const Three>, const std::string>);
static_assert(same<decltype(std::get<0>(std::declval<Three &>())), int &>);
static_assert(same<decltype(std::get<0>(std::declval<const Three &>())), const int &>);
static_assert(same<decltype(std::get<0>(std::declval<Three>())), int &&>);
static_assert(same<decltype(std::get<0>(std::declval<const Three>())), const int &&>);
static_assert(same<decltype(std::get<0>(std::declval<std::tuple<int &>>())), int &>);
static_assert(std::is_convertible_v<int, std::tuple<int>> && !std::is_convertible_v<int, std::tuple<Only>>);
static_assert(std::is_constructible_v<std::tuple<Only>, int> && !std::is_constructible_v<Three, int, char>);
static_assert(std::is_default_constructible_v<std::tuple<Lazy>> && !std::is_default_constructible_v<std::tuple<int, Only>>);
static_assert(!std::is_copy_constructible_v<std::tuple<std::unique_ptr<int>>>);
static_assert(std::is_move_constructible_v<std::tuple<std::unique_ptr<int>>>);
static_assert(!std::is_copy_assignable_v<std::tuple<const int>> && std::is_copy_assignable_v<std::tuple<int &>>);
static_assert(std::is_constructible_v<Three, std::tuple<short, char, const char *>>);
static_assert(std::is_assignable_v<Three &, std::tuple<short, char, const char *>> && !std::is_assignable_v<Three &, std::tuple<int>>);
static_assert(std::uses_allocator_v<std::tuple<int>, Tag>);
static_assert(same<decltype(std::make_tuple(1, "ab", std::ref(std::declval<int &>()))), std::tuple<int, const char *, int &>>);
static_assert(same<decltype(std::forward_as_tuple(1, std::declval<int &>())), std::tuple<int &&, int &>>);
static_assert(same<decltype(std::tuple_cat(std::tuple<int, char &>(1, std::declval<char &>()), std::pair<long, int>(), std::array<short, 2>())),
                   std::tuple<int, char &, long, int, short, short>>);
static_assert(same<decltype(std::tuple(1, 'a')), std::tuple<int, char>>);
static_assert(same<decltype(std::tuple(std::pair(1, 2.0))), std::tuple<int, double>>);
static_assert(same<decltype(std::tuple(std::allocator_arg, Tag(), 1, 2)), std::tuple<int, int>>);

constexpr int sum(int a, int b, int c) { return a * 100 + b * 10 + c; }
constexpr std::tuple<int, int, int> digits(1, 2, 3);
static_assert(std::apply(sum, digits) == 123 && std::get<1>(digits) == 2);
static_assert(digits == std::make_tuple(1, 2, 3L) && digits < std::tuple(1, 2, 4) && !(digits < digits) && digits >= digits);
static_assert(std::get<2>(std::tuple_cat(digits, std::tuple(4))) == 3 && std::get<char>(std::tuple(1, 'x', 2.0)) == 'x');
static_assert(std::tuple<>() == std::tuple<>() && !(std::tuple<>() < std::tuple<>()));

struct Point {
    int x, y;
    Point(int x, int y) : x(x), y(y) {}
    int shifted(int by) const { return x + y + by; }
};

int main() {
    Three a, b(1, 'b', "two"), c{3, 'c', std::string("four")}, d = b;
    std::printf("[%d %d %s] %d %c %s\n", std::get<0>(a), std::get<1>(a), std::get<2>(a).c_str(), std::get<int>(b), std::get<char>(b), std::get<2>(b).c_str());
    d = c;
    std::get<2>(d) += "!";
    auto &[i, ch, s] = d;
    i += 10;
    std::printf("%d %c %s %d\n", i, ch, s.c_str(), std::get<0>(d));
    std::swap(a, d);
    a.swap(b);
    std::printf("%s|%s|%s\n", std::get<2>(a).c_str(), std::get<2>(b).c_str(), std::get<2>(d).c_str());
    {
        std::printf("make: ");
        std::tuple<Loud, Loud> x(1, 2);
        std::printf("\ncopy: ");
        std::tuple<Loud, Loud> y(x), z(std::move(x));
        std::printf("\nassign: ");
        y = z;
        y = std::move(z);
        std::printf("\nconvert: ");
        std::tuple<int, int> plain(7, 8);
        std::tuple<Loud, Loud> w(plain), v(std::pair<int, Loud>(5, 6));
        w = plain;
        w = std::make_pair(3, 4);
        std::printf("\ncat: ");
        auto all = std::tuple_cat(std::move(w), std::tie(std::get<0>(v)), std::tuple<>(), std::make_tuple(9));
        std::printf("\napply: ");
        std::printf("(%d) ", std::apply([](const Loud &p, Loud q, Loud &r, int t) { return p.n + q.n * 10 + r.n * 100 + t * 1000; }, all));
        std::printf("\nend: ");
    }
    std::printf("\n");
    int n = 0;
    std::string word;
    std::tie(n, std::ignore, word) = b;
    std::printf("%d %s\n", n, word.c_str());
    std::tie(n, word) = std::make_pair(77, "pair");
    std::printf("%d %s\n", n, word.c_str());
    int p = 1, q = 2;
    std::tie(p, q) = std::make_tuple(q, p);
    std::printf("%d %d\n", p, q);

    Tag tag{5};
    std::tuple<First, int, Last> m, m0(std::allocator_arg, tag), m1(std::allocator_arg, tag, 6, 7, 8), m2(std::allocator_arg, tag, std::make_tuple(1, 2, 3));
    for (auto *t : {&m, &m0, &m1, &m2}) {
        std::printf("%d/%d %d %d/%d\n", std::get<0>(*t).id, std::get<0>(*t).v, std::get<1>(*t), std::get<2>(*t).id, std::get<2>(*t).v);
    }
    std::tuple<First, Last> m3(std::allocator_arg, tag, std::pair(4, 5));
    std::printf("%d %d\n", std::get<0>(m3).id, std::get<Last>(m3).v);

    std::tuple<std::unique_ptr<int>, std::vector<int>> own(std::make_unique<int>(4), std::vector<int>{1, 2, 3});
    std::tuple<std::vector<int>, int> braces({4, 5}, 6);
    std::printf("%zu\n", std::get<0>(braces).size());
    auto moved = std::move(own);
    std::printf("%d %zu %d\n", *std::get<0>(moved), std::get<1>(moved).size(), std::get<0>(own) == nullptr);
    std::tuple<Whole> whole(std::tuple<int, int, int>(1, 2, 3));
    std::tuple<std::tuple<int>> nested(std::tuple<int>(9));
    std::printf("%d %d\n", std::get<0>(whole).size, std::get<0>(std::get<0>(nested)));
    Point at = std::make_from_tuple<Point>(std::make_tuple(3, 4));
    std::printf("%d %d %d\n", at.x, at.y, std::apply(&Point::shifted, std::make_tuple(at, 100)));
    std::printf("%d %d\n", std::apply(sum, std::array<int, 3>{4, 5, 6}), std::apply([](auto... v) { return (0 + ... + v); }, std::pair(8, 9)));
    int calls = 0;
    std::apply([&calls](auto &&...v) { ((calls += (int)sizeof(v)), ...); }, std::forward_as_tuple(1, 'c', 2.0));
    std::printf("%d\n", calls);
    std::tuple<int, std::string> k1(1, "b"), k2(1, "c"), k3(2, "a");
    std::printf("%d%d%d%d%d%d\n", k1 < k2, k2 < k3, k3 > k1, k1 == k2, k1 != k2, k3 <= k2);
    std::pair<std::string, std::vector<int>> pc(std::piecewise_construct, std::forward_as_tuple(3, 'z'), std::forward_as_tuple(2, 5));
    std::pair<Loud, std::string> pd(std::piecewise_construct, std::forward_as_tuple(6), std::tuple<>());
    std::printf("%s %zu %d %zu\n", pc.first.c_str(), pc.second.size(), pc.second[1], pd.second.size());
    std::printf("%zu %zu %zu\n", sizeof(std::tuple<int, char, char>), sizeof(std::tuple<char, int, char>), sizeof(std::tuple<char, double, char, short>));
    return 0;
}
`,
    }),
    tut({
        id: "t_set_in_depth", stage: 12, status: "supported", title: "T219: std::set under load: order, and how often keys are compared, copied and moved",
        code: c`/* Sets under load: contents, order, and how often keys are compared, copied and moved. */
#include <cstdio>
#include <iterator>
#include <set>
#include <utility>
#include <vector>

struct Tally {
    int made = 0, copied = 0, moved = 0, dead = 0, compared = 0;
};
static Tally tally;

struct Key {
    int v;
    Key(int v) : v(v) { ++tally.made; }
    Key(const Key &o) : v(o.v) { ++tally.copied; }
    Key(Key &&o) noexcept : v(o.v) { o.v = -1; ++tally.moved; }
    Key &operator=(const Key &o) { v = o.v; ++tally.copied; return *this; }
    Key &operator=(Key &&o) noexcept { v = o.v; o.v = -1; ++tally.moved; return *this; }
    ~Key() { ++tally.dead; }
};
struct ByValue {
    bool operator()(const Key &a, const Key &b) const { ++tally.compared; return a.v < b.v; }
};
using Set = std::set<Key, ByValue>;
using Many = std::multiset<Key, ByValue>;

static void report(const char *what) {
    std::printf("%s: made %d copied %d moved %d dead %d compared %d\n", what, tally.made, tally.copied, tally.moved,
                tally.dead, tally.compared);
    tally = Tally();
}
template <typename C>
static unsigned sum(const C &c) {
    unsigned h = 17;
    for (const Key &k : c) h = h * 31 + static_cast<unsigned>(k.v);
    unsigned back = 17;
    for (auto it = c.rbegin(); it != c.rend(); ++it) back = back * 37 + static_cast<unsigned>(it->v);
    return h ^ back;
}
static unsigned state = 12345;
static int next(int below) {
    state = state * 1103515245u + 12345u;
    return static_cast<int>((state >> 16) % static_cast<unsigned>(below));
}

template <typename C>
static void stress(const char *name, int range) {
    C c;
    unsigned h = 0;
    for (int round = 0; round < 4000; ++round) {
        const int what = next(10), v = next(range);
        if (what < 5) c.insert(Key(v));
        else if (what < 7) h = h * 7 + static_cast<unsigned>(c.erase(Key(v)));
        else if (what == 7) { auto it = c.lower_bound(Key(v)); if (it != c.end()) h = h * 7 + static_cast<unsigned>(c.erase(it) == c.end()); }
        else if (what == 8) h = h * 7 + static_cast<unsigned>(c.count(Key(v)));
        else { auto r = c.equal_range(Key(v)); h = h * 7 + static_cast<unsigned>(std::distance(r.first, r.second)); }
        if (round % 1000 == 999) std::printf("%s %d: %u %x %x\n", name, round, static_cast<unsigned>(c.size()), sum(c), h);
    }
    report(name);
}

int main() {
    stress<Set>("set", 300);
    stress<Many>("multiset", 120);

    std::vector<int> up, down, mixed;
    for (int i = 0; i < 200; ++i) { up.push_back(i); down.push_back(200 - i); mixed.push_back(next(100)); }
    { Set s(up.begin(), up.end()); std::printf("%u %x\n", static_cast<unsigned>(s.size()), sum(s)); }
    report("rising range");
    { Set s(down.begin(), down.end()); std::printf("%u %x\n", static_cast<unsigned>(s.size()), sum(s)); }
    report("falling range");
    { Set s(mixed.begin(), mixed.end()); std::printf("%u %x\n", static_cast<unsigned>(s.size()), sum(s)); }
    report("mixed range");
    { Many s(mixed.begin(), mixed.end()); std::printf("%u %x\n", static_cast<unsigned>(s.size()), sum(s)); }
    report("mixed range, multi");
    {
        std::vector<Key> keys(mixed.begin(), mixed.end());
        report("keys");
        Set s(keys.begin(), keys.end());
        report("from keys");
        s.insert(keys.begin(), keys.begin() + 50);
        report("again");
        Many m(std::make_move_iterator(keys.begin()), std::make_move_iterator(keys.end()));
        report("moved from keys");
        std::printf("%x %x %d\n", sum(s), sum(m), keys[7].v);
    }
    report("end of keys");
    {
        Set s{5, 1, 4, 1, 3};
        report("list");
        for (int hint = 0; hint < 6; ++hint) {
            for (int v = 0; v < 8; ++v) {
                Set t(s);
                tally = Tally();
                auto at = t.begin();
                std::advance(at, hint < 5 ? (hint < static_cast<int>(t.size()) ? hint : static_cast<int>(t.size())) : 0);
                auto got = t.insert(at, Key(v));
                std::printf("%d%c", tally.compared, got->v == v ? ' ' : '!');
                got = t.emplace_hint(at, v);
                std::printf("%d/%u ", tally.compared, static_cast<unsigned>(t.size()));
            }
        }
        std::printf("\n");
        Many m{5, 1, 4, 1, 3, 4, 4};
        for (int hint = 0; hint < 8; ++hint) {
            for (int v = 0; v < 7; ++v) {
                Many t(m);
                tally = Tally();
                auto at = t.begin();
                std::advance(at, hint);
                if (hint == 7) at = t.end();
                auto got = t.insert(at, Key(v));
                std::printf("%d@%d ", tally.compared, static_cast<int>(std::distance(t.begin(), got)));
            }
        }
        std::printf("\n");
    }
    tally = Tally();
    {
        Set a{1, 2, 3, 4, 5, 6, 7}, b{9, 8}, none;
        tally = Tally();
        Set c(a);
        report("copy");
        c = b;
        report("assign smaller");
        c = a;
        report("assign larger");
        c = none;
        report("assign empty");
        c = std::move(a);
        report("move assign");
        std::printf("%u %u\n", static_cast<unsigned>(a.size()), static_cast<unsigned>(c.size()));
        Set d(std::move(c));
        report("move");
        d = {4, 2, 2};
        report("assign list");
        swap(d, b);
        std::printf("%x %x\n", sum(d), sum(b));
        d.clear();
        std::printf("%d %d\n", d.empty(), d.begin() == d.end());
        d.insert(3);
        d.insert({6, 1, 3});
        std::printf("%x\n", sum(d));
        report("rest");
    }
    report("end");
    {
        const Set s{10, 20, 30, 40, 50, 60, 70, 80};
        tally = Tally();
        for (int v = 5; v <= 85; v += 5) {
            const Key k(v);
            tally.compared = 0;
            auto f = s.find(k);
            const int a = tally.compared;
            auto l = s.lower_bound(k);
            const int b = tally.compared;
            auto u = s.upper_bound(k);
            const int c = tally.compared;
            auto r = s.equal_range(k);
            const int d = tally.compared;
            const int n = static_cast<int>(s.count(k));
            std::printf("%d[%d %d %d %d %d]%d%d%d%d%d ", v, a, b, c, d, tally.compared, f == s.end(),
                        l == s.end() ? 0 : l->v, u == s.end() ? 0 : u->v, r.first == l && r.second == u, n);
        }
        std::printf("\n");
        const Many m{10, 20, 20, 20, 30, 30, 40, 40, 40, 40, 50};
        for (int v = 5; v <= 55; v += 5) {
            const Key k(v);
            tally.compared = 0;
            auto f = m.find(k);
            const int a = tally.compared, at = static_cast<int>(std::distance(m.begin(), f));
            auto l = m.lower_bound(k);
            const int b = tally.compared;
            auto u = m.upper_bound(k);
            const int c = tally.compared;
            auto r = m.equal_range(k);
            const int d = tally.compared;
            const int n = static_cast<int>(m.count(k));
            std::printf("%d[%d %d %d %d %d]%d %d %d ", v, a, b, c, d, tally.compared, at, r.first == l && r.second == u, n);
        }
        std::printf("\n");
    }
}
`,
    }),
    tut({
        id: "t_map_in_depth", stage: 12, status: "supported", title: "T220: std::map: every way to add, change, find and remove an element",
        code: c`/* std::map: every way to add, change, find and remove an element. */
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

struct Loud {
    int v;
    Loud() : v(0) { std::printf("L() "); }
    Loud(int v) : v(v) { std::printf("L(%d) ", v); }
    Loud(int a, int b) : v(a * b) { std::printf("L(%d,%d) ", a, b); }
    Loud(const Loud &o) : v(o.v) { std::printf("copy %d ", v); }
    Loud(Loud &&o) noexcept : v(o.v) { o.v = -1; std::printf("move %d ", v); }
    Loud &operator=(const Loud &o) { v = o.v; std::printf("=copy %d ", v); return *this; }
    Loud &operator=(Loud &&o) noexcept { v = o.v; o.v = -1; std::printf("=move %d ", v); return *this; }
    ~Loud() { std::printf("~%d ", v); }
    bool operator<(const Loud &o) const { return v < o.v; }
    bool operator==(const Loud &o) const { return v == o.v; }
};
using Map = std::map<Loud, Loud>;

static void show(const char *what, const Map &m) {
    std::printf("| %s:", what);
    for (const auto &[k, v] : m) std::printf(" %d=%d", k.v, v.v);
    std::printf("\n");
}

int main() {
    {
        Map m;
        const Loud one(1);
        m[one] = 10;
        show("[] const", m);
        m[Loud(2)].v = 20;
        show("[] moved", m);
        m[one].v = 11;
        show("[] present", m);
        auto r = m.insert(std::pair<const Loud, Loud>(3, 30));
        show("insert moved", m);
        std::printf("%d %d\n", r.first->first.v, r.second);
        r = m.insert({3, 31});
        show("insert braces, present", m);
        std::printf("%d %d\n", r.first->second.v, r.second);
        r = m.insert(std::make_pair(4, 40));
        show("insert pair of int", m);
        const std::pair<Loud, Loud> p(5, 50);
        m.insert(p);
        show("insert other pair", m);
        m.insert(p);
        show("insert other pair, present", m);
        m.emplace(6, 60);
        show("emplace ints", m);
        m.emplace(6, 61);
        show("emplace ints, present", m);
        m.emplace(one, 12);
        show("emplace key, present", m);
        m.emplace(std::piecewise_construct, std::forward_as_tuple(7), std::forward_as_tuple(7, 10));
        show("emplace piecewise", m);
        m.emplace(std::piecewise_construct, std::forward_as_tuple(one), std::forward_as_tuple(7, 10));
        show("emplace piecewise, present", m);
        Loud key(8), value(80);
        m.try_emplace(key, 8, 10);
        show("try_emplace", m);
        m.try_emplace(std::move(key), std::move(value));
        std::printf("%d %d ", key.v, value.v);
        show("try_emplace, present", m);
        key.v = 9;
        m.try_emplace(std::move(key), std::move(value));
        std::printf("%d %d ", key.v, value.v);
        show("try_emplace, moved", m);
        auto it = m.try_emplace(m.end(), 10);
        std::printf("%d ", it->second.v);
        show("try_emplace, hint", m);
        value.v = 15;
        auto [at, fresh] = m.insert_or_assign(one, value);
        std::printf("%d %d ", at->second.v, fresh);
        show("insert_or_assign, present", m);
        auto again = m.insert_or_assign(Loud(11), std::move(value));
        std::printf("%d %d ", again.second, value.v);
        show("insert_or_assign, moved", m);
        it = m.insert_or_assign(m.begin(), one, 16);
        std::printf("%d ", it->second.v);
        show("insert_or_assign, hint", m);
        m.emplace_hint(m.begin(), 0, 1);
        show("emplace_hint", m);
        m.insert(m.end(), std::make_pair(12, 120));
        show("insert, hint", m);

        std::printf("%d %d ", m.at(4).v, static_cast<const Map &>(m).at(5).v);
        m.at(4) = Loud(44);
        show("at", m);
        std::printf("%d %d ", static_cast<int>(m.erase(4)), static_cast<int>(m.erase(99)));
        show("erase key", m);
        it = m.erase(m.find(5));
        std::printf("%d ", it->first.v);
        show("erase at", m);
        const Map::const_iterator c = m.find(6);
        it = m.erase(c);
        std::printf("%d ", it->first.v);
        show("erase const", m);
        it = m.erase(m.lower_bound(7), m.upper_bound(9));
        std::printf("%d ", it->first.v);
        show("erase range", m);
        for (auto i = m.begin(); i != m.end();) {
            if (i->first.v % 2 == 1) i = m.erase(i);
            else ++i;
        }
        show("erase while going", m);
        const Map copy(m);
        show("copy", copy);
        m[1].v = 5;
        m = copy;
        show("copy assigned", m);
        std::printf("%d %d %d %d %d %d\n", m == copy, m != copy, m < copy, m <= copy, m > copy, m >= copy);
        m[2].v++;
        std::printf("%d %d %d %d %d %d\n", m == copy, m != copy, m < copy, m <= copy, m > copy, m >= copy);
    }
    std::printf("\n");
    {
        std::map<std::string, std::vector<int>> index;
        const char *words[] = {"the", "cat", "and", "the", "dog", "and", "the", "end"};
        int at = 0;
        for (const char *w : words) index[w].push_back(at++);
        for (const auto &[w, places] : index) {
            std::printf("%s:", w.c_str());
            for (int p : places) std::printf(" %d", p);
            std::printf(", ");
        }
        std::printf("\n");
        std::map<int, std::unique_ptr<std::string>> owners;
        owners[2] = std::make_unique<std::string>("two");
        owners.emplace(1, std::make_unique<std::string>("one"));
        owners.try_emplace(3, new std::string("three"));
        owners.insert(std::make_pair(4, std::make_unique<std::string>("four")));
        auto moved = std::move(owners);
        for (auto &e : moved) std::printf("%d %s ", e.first, e.second->c_str());
        std::printf("%u\n", static_cast<unsigned>(owners.size()));
        auto by = moved.value_comp();
        std::printf("%d %d %d\n", by(*moved.begin(), *moved.rbegin()), by(*moved.rbegin(), *moved.begin()),
                    moved.key_comp()(1, 2));
        std::map<int, int, std::greater<int>> back{{1, 10}, {3, 30}, {2, 20}, {3, 31}};
        for (auto &e : back) std::printf("%d-%d ", e.first, e.second);
        bool (*odd_first)(int, int) = [](int a, int b) { return a % 2 != b % 2 ? a % 2 > b % 2 : a < b; };
        std::map<int, char, bool (*)(int, int)> odd(odd_first);
        for (int i = 0; i < 8; ++i) odd[i] = static_cast<char>('a' + i);
        for (auto &e : odd) std::printf("%d%c ", e.first, e.second);
        std::printf("\n");
    }
}
`,
    }),
    tut({
        id: "t_node_handles", stage: 12, status: "supported", title: "T221: Node handles, merge, allocators that differ and transparent lookup",
        code: c`/* Node handles, merging, allocators that differ, and searching for other types than the key. */
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <type_traits>
#include <utility>

static int blocks = 0, total = 0;
template <typename T, bool Follow>
struct Arena {
    using value_type = T;
    using propagate_on_container_copy_assignment = std::bool_constant<Follow>;
    using propagate_on_container_move_assignment = std::bool_constant<Follow>;
    using propagate_on_container_swap = std::bool_constant<Follow>;
    template <typename U>
    struct rebind { using other = Arena<U, Follow>; };
    int id;
    explicit Arena(int id = 0) : id(id) {}
    template <typename U>
    Arena(const Arena<U, Follow> &o) : id(o.id) {}
    T *allocate(std::size_t n) { ++blocks; ++total; return std::allocator<T>().allocate(n); }
    void deallocate(T *p, std::size_t n) { --blocks; std::allocator<T>().deallocate(p, n); }
    Arena select_on_container_copy_construction() const { return Arena(id + 100); }
};
template <typename T, typename U, bool F>
bool operator==(const Arena<T, F> &a, const Arena<U, F> &b) { return a.id == b.id; }
template <typename T, typename U, bool F>
bool operator!=(const Arena<T, F> &a, const Arena<U, F> &b) { return a.id != b.id; }

template <typename C>
static void show(const char *what, const C &c) {
    std::printf("%s:", what);
    for (const auto &e : c) {
        if constexpr (std::is_same<typename C::value_type, typename C::key_type>::value) std::printf(" %s", e.c_str());
        else std::printf(" %s=%d", e.first.c_str(), e.second);
    }
    std::printf(" (%u)\n", static_cast<unsigned>(c.size()));
}

template <bool Follow>
static void allocators() {
    using A = Arena<std::pair<const std::string, int>, Follow>;
    using M = std::map<std::string, int, std::less<std::string>, A>;
    M a({{"one", 1}, {"two", 2}, {"three", 3}}, A(1)), b({{"four", 4}, {"five", 5}}, A(2));
    std::printf("%d %d | ", blocks, total);
    M c(a), d(a, A(3)), e(std::move(b), A(2)), f(std::move(a), A(4));
    std::printf("%d %d %d %d | %d %d | ", c.get_allocator().id, d.get_allocator().id, e.get_allocator().id,
                f.get_allocator().id, blocks, total);
    show("moved from", a);
    c = e;
    std::printf("%d %d %d ", c.get_allocator().id, blocks, total);
    show("copied", c);
    d = std::move(e);
    std::printf("%d %d %d ", d.get_allocator().id, blocks, total);
    show("moved", d);
    M g(f.get_allocator());
    g["zero"] = 0;
    swap(g, f);
    show("swapped", g);
    M h(A(7));
    if (Follow) swap(h, g);
    std::printf("%d %d %d %d\n", h.get_allocator().id, g.get_allocator().id, blocks, total);
}

struct Near {
    int v;
};
static int calls = 0;
struct Loose {
    using is_transparent = int;
    bool operator()(int a, int b) const { ++calls; return a < b; }
    bool operator()(int a, Near b) const { ++calls; return a < b.v - 1; }
    bool operator()(Near a, int b) const { ++calls; return a.v + 1 < b; }
};

int main() {
    {
        std::map<std::string, int> a{{"b", 2}, {"d", 4}, {"a", 1}, {"c", 3}}, b{{"c", 33}, {"e", 55}};
        auto node = a.extract("b");
        std::printf("%d %d %s %d\n", node.empty(), static_cast<bool>(node), node.key().c_str(), node.mapped());
        node.key() = "z";
        node.mapped() = 26;
        auto r = b.insert(std::move(node));
        std::printf("%d %d %s\n", r.inserted, r.node.empty(), r.position->first.c_str());
        std::printf("%d\n", node.empty());
        auto taken = b.insert(a.extract(a.find("c")));
        std::printf("%d %d %d %s\n", taken.inserted, taken.position->second, taken.node.mapped(), taken.node.key().c_str());
        auto none = b.insert(a.extract("nothing"));
        std::printf("%d %d %d\n", none.inserted, none.position == b.end(), none.node.empty());
        a.insert(a.begin(), std::move(taken.node));
        show("a", a);
        show("b", b);
        b.merge(a);
        show("a", a);
        show("b", b);
        std::multimap<std::string, int> m{{"b", 0}, {"a", 9}, {"b", 1}};
        m.merge(a);
        m.merge(std::map<std::string, int>{{"b", 7}, {"0", 8}});
        show("m", m);
        std::map<std::string, int, std::greater<std::string>> down{{"q", 1}, {"b", 100}};
        down.merge(m);
        show("down", down);
        show("m", m);
        auto x = m.extract("b"), y = down.begin() == down.end() ? decltype(x)() : decltype(x)();
        x.swap(y);
        std::printf("%d %d %d\n", x.empty(), y.empty(), y.mapped());
        swap(x, y);
        y = std::move(x);
        std::printf("%d %d %d\n", x.empty(), y.empty(), y.mapped());
        auto it = m.insert(std::move(y));
        std::printf("%s %d\n", it->first.c_str(), it->second);
        static_assert(std::is_same<decltype(m)::node_type, decltype(a)::node_type>::value, "");
    }
    {
        std::set<std::string> s{"pear", "fig", "apple"};
        std::multiset<std::string, std::greater<std::string>> m{"fig", "fig", "kiwi"};
        auto node = s.extract(s.begin());
        node.value() += "s";
        m.insert(std::move(node));
        m.insert(m.begin(), s.extract("pear"));
        s.merge(m);
        show("s", s);
        show("m", m);
        const auto left = s.extract("fig");
        std::printf("%s\n", left.value().c_str());
    }
    allocators<false>();
    allocators<true>();
    std::printf("left %d of %d\n", blocks, total);
    {
        std::set<std::string, std::less<>> names{"ann", "bob", "cy"};
        std::printf("%d %d %s %s\n", names.find("bob") != names.end(), static_cast<int>(names.count("dan")),
                    names.lower_bound("b")->c_str(), names.upper_bound("bob")->c_str());
        const std::set<int, Loose> s{1, 2, 3, 5, 6, 7, 9};
        for (int v = 0; v < 12; ++v) {
            calls = 0;
            const auto r = s.equal_range(Near{v});
            const int a = calls;
            const int n = static_cast<int>(s.count(Near{v}));
            const int b = calls;
            const bool same = r.first == s.lower_bound(Near{v}) && r.second == s.upper_bound(Near{v});
            const int c = calls;
            const bool found = s.find(Near{v}) != s.end();
            std::printf("%d:%d,%d,%d,%d,%d,%d,%d ", v, n, same, found, a, b, c, calls);
        }
        std::printf("\n");
        std::multimap<int, char, Loose> m{{1, 'a'}, {2, 'b'}, {2, 'c'}, {4, 'd'}, {5, 'e'}};
        for (auto r = m.equal_range(Near{2}); r.first != r.second; ++r.first) std::printf("%c", r.first->second);
        std::printf(" %d\n", static_cast<int>(m.count(Near{4})));
    }
}
`,
    }),
    tut({
        id: "t_map_types", stage: 12, status: "supported", title: "T222: Types of map and set, class deduction, multimap and maps of an incomplete type",
        code: c`/* The types of map and set, class deduction, multimap, and algorithms on them. */
#include <algorithm>
#include <cstdio>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <numeric>
#include <set>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

template <typename A, typename B>
constexpr bool same = std::is_same<A, B>::value;

using M = std::map<int, char>;
static_assert(same<M::key_type, int> && same<M::mapped_type, char> && same<M::value_type, std::pair<const int, char>>, "");
static_assert(same<M::key_compare, std::less<int>> && same<M::allocator_type, std::allocator<std::pair<const int, char>>>, "");
static_assert(same<M::reference, M::value_type &> && same<M::const_pointer, const M::value_type *>, "");
static_assert(same<M::iterator::reference, M::value_type &> && same<M::const_iterator::reference, const M::value_type &>, "");
static_assert(same<M::size_type, std::size_t> && same<M::difference_type, std::ptrdiff_t>, "");
static_assert(std::is_convertible<M::iterator, M::const_iterator>::value && !std::is_convertible<M::const_iterator, M::iterator>::value, "");
static_assert(same<std::iterator_traits<M::iterator>::iterator_category, std::bidirectional_iterator_tag>, "");
using S = std::set<int>;
static_assert(same<S::value_type, int> && same<S::iterator::reference, const int &> && same<S::value_compare, std::less<int>>, "");
static_assert(same<S::node_type, std::multiset<int, std::greater<int>>::node_type>, "");
static_assert(same<S::node_type::value_type, int> && same<M::node_type::mapped_type, char>, "");
static_assert(!std::is_copy_constructible<M::node_type>::value && std::is_move_constructible<M::node_type>::value, "");
static_assert(!std::is_convertible<std::less<int>, S>::value && std::is_constructible<S, std::less<int>>::value, "");
static_assert(!std::is_constructible<S, std::multiset<int>>::value, "");
static_assert(sizeof(M) == 12 && sizeof(S) == 12 && sizeof(M::node_type) == 8 && sizeof(M::iterator) == 4, "");

struct Point {
    int x, y;
    friend bool operator<(const Point &a, const Point &b) { return a.x != b.x ? a.x < b.x : a.y < b.y; }
};
struct Tree {
    std::string name;
    std::map<std::string, Tree> parts;
};
static int depth(const Tree &t) {
    int most = 0;
    for (const auto &p : t.parts) most = std::max(most, depth(p.second));
    return most + 1;
}

int main() {
    {
        std::vector<int> v{3, 1, 2, 3};
        std::set a(v.begin(), v.end());
        std::set b{3, 1, 2};
        std::set c(v.begin(), v.end(), std::greater<int>());
        std::set d({5, 4}, std::greater<>());
        std::set e(v.begin(), v.end(), std::allocator<int>());
        std::set f({1.5, 0.5}, std::allocator<double>());
        std::multiset g(v.begin(), v.end());
        std::multiset h{std::string("x"), std::string("x")};
        std::set i(a);
        static_assert(same<decltype(a), S> && same<decltype(b), S> && same<decltype(e), S> && same<decltype(i), S>, "");
        static_assert(same<decltype(c), std::set<int, std::greater<int>>> && same<decltype(d), std::set<int, std::greater<>>>, "");
        static_assert(same<decltype(f), std::set<double>> && same<decltype(g), std::multiset<int>>, "");
        static_assert(same<decltype(h), std::multiset<std::string>>, "");
        std::printf("%d %d %d %d %d %d %d %d\n", *a.begin(), *b.rbegin(), *c.begin(), *d.begin(), static_cast<int>(e.size()),
                    static_cast<int>(f.size()), static_cast<int>(g.count(3)), static_cast<int>(h.size()));
        std::vector<std::pair<int, char>> p{{2, 'b'}, {1, 'a'}, {2, 'c'}};
        std::map j(p.begin(), p.end());
        std::map k{std::pair<int, char>{2, 'x'}, {1, 'y'}};
        std::map l(p.begin(), p.end(), std::greater<int>());
        std::multimap m(p.begin(), p.end());
        std::multimap n(k.begin(), k.end());
        static_assert(same<decltype(j), M> && same<decltype(k), M> && same<decltype(l), std::map<int, char, std::greater<int>>>, "");
        static_assert(same<decltype(m), std::multimap<int, char>> && same<decltype(n), std::multimap<int, char>>, "");
        std::printf("%c%c%c%d%d\n", j[2], k[2], l.begin()->second, static_cast<int>(m.size()), static_cast<int>(n.size()));
    }
    {
        std::multimap<std::string, int> m;
        m.insert({"b", 1});
        m.emplace("a", 2);
        m.insert(std::make_pair("b", 3));
        m.insert(m.lower_bound("b"), {"b", 4});
        m.emplace_hint(m.end(), "b", 5);
        m.insert({{"c", 6}, {"a", 7}});
        for (auto &e : m) std::printf("%s%d ", e.first.c_str(), e.second);
        auto r = m.equal_range("b");
        std::printf("| %d %d ", static_cast<int>(std::distance(r.first, r.second)), static_cast<int>(m.count("a")));
        r.first->second = 40;
        m.erase(r.first);
        std::printf("| %d ", static_cast<int>(m.erase("b")));
        for (auto &e : m) std::printf("%s%d ", e.first.c_str(), e.second);
        std::multimap<std::string, int> o{{"a", 2}, {"a", 7}, {"c", 6}}, q{{"a", 7}, {"a", 2}, {"c", 6}};
        std::printf("| %d %d %d\n", m == o, m == q, m < q);
    }
    {
        std::map<Point, int> grid;
        for (int x = 0; x < 3; ++x)
            for (int y = 0; y < 3; ++y) grid[{x, y}] = x * y;
        std::printf("%d %d %d\n", grid.at({2, 2}), static_cast<int>(grid.count({3, 0})), static_cast<int>(grid.size()));
        Tree t{"root", {}};
        t.parts["a"].parts["b"].parts["c"].name = "leaf";
        t.parts["d"];
        Tree copy = t;
        copy.parts["a"].parts.clear();
        std::printf("%d %d %d\n", depth(t), depth(copy), static_cast<int>(copy.parts.size()));
    }
    {
        std::set<int> a{1, 2, 3, 4, 5}, b{4, 5, 6}, both, either;
        std::set_intersection(a.begin(), a.end(), b.begin(), b.end(), std::inserter(both, both.begin()));
        std::set_union(a.begin(), a.end(), b.begin(), b.end(), std::inserter(either, either.end()));
        std::printf("%d %d %d %d %d\n", static_cast<int>(both.size()), std::accumulate(either.begin(), either.end(), 0),
                    *std::find_if(a.begin(), a.end(), [](int x) { return x > 2; }), *std::prev(a.end()), *std::next(a.begin(), 3));
        std::map<int, int> squares;
        std::transform(a.begin(), a.end(), std::inserter(squares, squares.end()), [](int x) { return std::make_pair(x, x * x); });
        int sum = 0;
        for (auto it = squares.crbegin(); it != squares.crend(); ++it) sum = sum * 10 + it->second % 10;
        std::printf("%d %d %d\n", sum, static_cast<int>(squares.max_size() > 1000), a > b);
        std::map<int, int>::iterator i = squares.begin();
        std::map<int, int>::const_iterator j = i;
        std::printf("%d %d %d\n", i == j, j != i, (i++)->second + (*++i).second + (--i)->second);
        int limit = 3;
        auto near = [&limit](int x, int y) { return x % limit < y % limit; };
        std::set<int, decltype(near)> rest(near);
        for (int x = 0; x < 9; ++x) rest.insert(x + 4);
        for (int x : rest) std::printf("%d ", x);
        std::printf("\n");
    }
}
`,
    }),
    tut({
        id: "t_fold_operators", stage: 12, status: "supported", title: "T223: Fold expressions with every kind of operator",
        code: c`#include <cstdio>
#include <string>
/* Fold expressions with every kind of operator. */
struct Log { std::string s; Log &operator,(int v) { s += std::to_string(v) + ";"; return *this; } };
struct Node { int v; Node *next; };
template <typename... T> int last(T... v) { return (v, ...); }
template <typename... T> int first_last(T... v) { return (0, ..., v); }
template <typename... T> int minus_l(T... v) { return (... - v); }
template <typename... T> int minus_r(T... v) { return (v - ...); }
template <typename... T> int minus_i(T... v) { return (100 - ... - v); }
template <typename... T> int minus_j(T... v) { return (v - ... - 100); }
template <typename... T> bool any(T... v) { return (v || ...); }
template <typename... T> bool all(T... v) { return (... and v); }
template <typename... T> void assign_all(int x, T &...v) { (v = ... = x); }
template <typename... T> int add_to(int &x, T... v) { return (x += ... += v); }
template <typename... T> int shift(T... v) { return (1 << ... << v); }
template <typename... T> bool same(T... v) { return (... & v); }
template <typename... P> int walk(Node *n, P... p) { return (n->*...->*p)->v; }
template <typename... T> void log(Log &l, T... v) { (l, ..., v); }
template <int... N> struct Sum { static constexpr int value = (N + ...); };
template <int... N> struct Max { static constexpr bool falling = (... >> N); };
template <typename F, typename... T> void each(F f, T &&...v) { (f(v), ...); }
template <typename F, typename... T> void each_back(F f, T &&...v) { int d; (d = ... = (f(v), 0)); }
struct Loud { int n; ~Loud() { std::printf("~%d ", n); } };
template <typename... T> int temps(T... v) { return (Loud{v}.n + ... + 0); }
int main() {
    int a = 1, b = 2, c = 3, t = 1;
    std::printf("%d %d %d %d %d %d\n", last(1, 2, 3), first_last(4, 5), minus_l(10, 3, 2), minus_r(10, 3, 2), minus_i(1, 2), minus_j(1, 2));
    std::printf("%d %d %d %d\n", any(0, 0, 1), any(), all(1, 0), all());
    assign_all(9, a, b, c);
    std::printf("%d %d %d\n", a, b, c);
    (void)add_to(t, a);
    std::printf("%d %d %d\n", t, shift(1, 2), same(3, 3));
    Node n3{3, nullptr}, n2{2, &n3}, n1{1, &n2};
    std::printf("%d\n", walk(&n1, &Node::next, &Node::next));
    Log l;
    log(l, 1, 2, 3);
    std::printf("%s %d %d\n", l.s.c_str(), Sum<1, 2, 3>::value, Max<9, 0>::falling);
    each([](auto v) { std::printf("[%d]", (int)v); }, 1, 'a', 2.5);
    each([](auto v) { std::printf("[%d]", (int)v); });
    each_back([](auto v) { std::printf("<%d>", (int)v); }, 1, 2, 3);
    std::printf("\n%d\n", temps(1, 2, 3));
    return 0;
}
`,
    }),
    tut({
        id: "t_assignment_order", stage: 12, status: "supported", title: "T224: The right side of an assignment is evaluated first",
        code: c`#include <cstdio>
#include <string>
#include <vector>
/* C++17 evaluates the right side of an assignment before its left side. */
int put(int n) { std::printf("%d ", n); return n; }
int slots[8];
int &slot(int n) { std::printf("slot%d ", n); return slots[n]; }
struct Big { int v[4]; };
Big bigs[3];
Big &big(int n) { std::printf("big%d ", n); return bigs[n]; }
Big make(int n) { std::printf("make%d ", n); return Big{{n, n, n, n}}; }
struct Loud {
    int n;
    Loud(int n = 0) : n(n) { std::printf("+%d ", n); }
    Loud(const Loud &o) : n(o.n) { std::printf("c%d ", n); }
    Loud &operator=(const Loud &o) { n = o.n; std::printf("=%d ", n); return *this; }
    Loud &operator+=(int k) { n += k; std::printf("+=%d ", n); return *this; }
    ~Loud() { std::printf("~%d ", n); }
};
Loud louds[3];
Loud &loud(int n) { std::printf("loud%d ", n); return louds[n]; }
struct Grow {
    std::vector<int> v;
    int &operator[](int) { v.push_back(-1); return v.back(); }
    int size() const { return (int)v.size(); }
};
struct ByValue { int n; ByValue &operator=(ByValue o) { n = o.n; return *this; } };
ByValue bv[2];
ByValue &byval(int n) { std::printf("bv%d ", n); return bv[n]; }
struct Bits { unsigned a : 3, b : 5; } bits;
Bits &fields() { std::printf("bits "); return bits; }
int counter;
int bump() { counter += 10; return 1; }
constexpr int at_compile_time() {
    int a[3] = {0, 0, 0}, i = 0;
    a[i] = ++i;
    a[++i] += i;
    return a[1] * 10 + a[2];
}
static_assert(at_compile_time() == 11);
struct Flags { static constexpr bool on = 9; static const bool also = 8; bool x; int y; static constexpr unsigned char low = 0x101 - 0x100 * 0; };
bool plain = 256, half = 0.5, arr[3] = {true, 0, 1};
Flags flags = {1, 1};
int main() {
    slot(1) = put(5);
    slot(2) += put(6);
    (slot(3) = put(1)) = put(2);
    slot(4) = slot(5) = put(9);
    std::printf("\n%d %d %d %d\n", slots[1], slots[2], slots[3], slots[4]);
    big(1) = make(4);
    big(2) = big(1);
    std::printf("%d %d\n", bigs[1].v[3], bigs[2].v[0]);
    loud(1) = loud(2);
    loud(2) = Loud(put(7));
    loud(0) += put(8);
    std::printf("\n");
    Grow g;
    g[0] = g.size();
    g[0] = g.size();
    g[0] += g.size();
    std::printf("%d %d %d\n", g.v[0], g.v[1], g.v[2]);
    byval(0) = ByValue{put(3)};
    fields().b = put(17);
    std::printf("%d %d\n", bv[0].n, bits.b);
    counter += bump();
    int i = 0, a[4] = {0, 0, 0, 0};
    a[i] = i++;
    a[i] = ++i;
    int *p = a;
    *p++ = *p + 5;
    std::printf("%d %d: %d %d %d %d %d\n", counter, i, a[0], a[1], a[2], a[3], (int)(p - a));
    std::string s = "ab";
    s[0] = (s += "cd")[3];
    std::printf("%s %d%d%d%d%d%d%d%d\n", s.c_str(), Flags::on, Flags::also, plain, half, arr[0], arr[1], arr[2], flags.x);
    return 0;
}
`,
    }),
    tut({
        id: "t_assignment_temporaries", stage: 12, status: "supported", title: "T225: Temporaries made by both sides of an assignment",
        code: c`/* Temporaries of an assignment: the right side is made first, so it dies last. */
#include <cstdio>
struct T {
    int v;
    T(int v) : v(v) { std::printf("+%d ", v); }
    T(const T &o) : v(o.v + 100) { std::printf("c%d ", v); }
    ~T() { std::printf("~%d ", v); }
    T &operator=(const T &o) { v = o.v; std::printf("= "); return *this; }
    T &operator+=(const T &o) { v += o.v; std::printf("+= "); return *this; }
    T operator+(const T &o) const { return T(v + o.v); }
    T &at(const T &i) { std::printf("[%d] ", i.v); return *this; }
};
static int cell[4];
static int &slot(const T &t) { return cell[t.v]; }
static int value(const T &t) { return t.v * 10; }
int main() {
    T a(1), b(2);
    std::printf("\n");
    a.at(3) = T(4);
    std::printf("\n");
    a.at(5) = b.at(6) = T(7);
    std::printf("\n");
    (a.at(8) = T(9)) = T(10);
    std::printf("\n");
    slot(T(1)) = value(T(2));
    std::printf("\n");
    slot(T(1)) += value(T(2)) + value(T(3));
    std::printf("\n");
    slot(T(1)) = slot(T(2)) = value(T(3));
    std::printf("\n");
    a.at(T(1) + T(2)) += T(3) + T(4);
    std::printf("\n");
    T(5) = T(6);
    std::printf("\n");
    a.at(1) = 2, b.at(3) = 4;
    std::printf("\n%d %d %d\n", a.v, b.v, cell[1] + cell[2]);
}
`,
    }),
    tut({
        id: "t_generic_lambda_packs", stage: 12, status: "supported", title: "T226: Generic lambdas and calls with parameter packs",
        code: c`#include <cstdio>
template <typename F, typename... A> decltype(auto) call(F &&f, A &&...a) { return f(static_cast<A &&>(a)...); }
int main() {
    int calls = 0;
    auto sum = [](auto... v) { return (0 + ... + v); };
    std::printf("%d %d %d\n", sum(), sum(1), sum(1, 2, 3));
    std::printf("%d\n", call([](auto... v) { return (0 + ... + v); }, 8, 9));
    call([&calls](auto &&...v) { ((calls += (int)sizeof(v)), ...); }, 1, 'c', 2.0);
    auto mixed = [&](int first, const auto &...rest) { calls = first; ((calls = calls * 10 + (int)rest), ...); return sizeof...(rest); };
    std::printf("%d ", calls);
    int n = (int)mixed(4, 5, 6L, 'a' - 90);
    std::printf("%d %d\n", n, calls);
    auto forward = [&sum](auto &&...v) { return sum(static_cast<decltype(v)>(v)...); };
    std::printf("%d\n", forward(1, 2, calls));
    return 0;
}
`,
    }),
    tut({
        id: "t_bool_constants", stage: 12, status: "supported", title: "T227: Constant bool values made from numbers and pointers",
        code: c`#include <cstdio>
bool a = 0.5;
const bool b = 0.25;
constexpr bool c = 0.125;
float f = 0.5f;
bool d = f, e = -0.0, g = "x", h = nullptr != &f;
int main() {
    static bool s = 0.5;
    bool l = 0.5;
    std::printf("%d%d%d%d%d%d%d%d%d\n", a, b, c, d, e, g, h, s, l);
    return 0;
}
`,
    }),
    tut({
        id: "t_pack_values_and_types", stage: 12, status: "supported", title: "T228: Packs of values and packs of types side by side",
        code: c`#include <cstdio>
#include <utility>
namespace n { template <std::size_t I, typename T> struct E { using type = T; }; template <std::size_t I, typename T> using el = typename E<I, T>::type;
template <std::size_t I, typename T> T &nth(T &a) { return a; } }
using namespace n;
template <typename A, std::size_t... I> int g1(A &a, std::index_sequence<I...>) {
    int all[] = {(int)std::forward<el<I, A>>(a)...};
    return all[0] * 10 + all[1];
}
template <typename A, std::size_t... I> int g2(A &a, std::index_sequence<I...>) {
    int all[] = {(int)std::forward<n::el<I, A>>(a)...};
    return all[0] * 10 + all[1];
}
template <typename A, std::size_t... I> int g3(A &a, std::index_sequence<I...>) {
    int all[] = {(int)static_cast<n::el<I, A>>(a)...};
    return all[0] * 10 + all[1];
}
template <typename A, std::size_t... I> int g4(A &a, std::index_sequence<I...>) {
    int all[] = {(int)std::forward<n::el<0, A>>(n::nth<I>(a))...};
    return all[0] * 10 + all[1];
}
int main() {
    int t = 4;
    std::printf("%d\n", g1(t, std::make_index_sequence<2>()));
    std::printf("%d\n", g2(t, std::make_index_sequence<2>()));
    std::printf("%d\n", g3(t, std::make_index_sequence<2>()));
    std::printf("%d\n", g4(t, std::make_index_sequence<2>()));
    return 0;
}
`,
    }),
    tut({
        id: "t_nearer_base", stage: 12, status: "supported", title: "T229: Overloads prefer the nearer base class, and constructors take the base part",
        code: c`#include <cstdio>
template <typename A>
struct Low {
    Low() { std::printf("Low() "); }
    Low(const Low &) { std::printf("Low copy "); }
    Low(const Low &, const A &) { std::printf("Low copy, a "); }
    Low(Low &&, const A &) { std::printf("Low move, a "); }
};
template <typename A>
struct Mid : Low<A> {
    using Low<A>::Low;
    Mid() {}
    Mid(const Mid &) = default;
    Mid(const Mid &o, const A &a) : Low<A>(o, a) { std::printf("Mid copy, a "); }
    Mid(Mid &&o, const A &a) : Low<A>(static_cast<Mid &&>(o), a) { std::printf("Mid move, a "); }
};
template <typename A>
struct Top : Mid<A> {
    using Mid<A>::Mid;
    Top() {}
    Top(const Top &) = default;
    Top(const Top &o, const A &a) : Mid<A>(o, a) { std::printf("Top copy, a "); }
    Top(Top &&o, const A &a) : Mid<A>(static_cast<Top &&>(o), a) { std::printf("Top move, a "); }
};
struct A1 {};
struct A2 : A1 {};
struct A3 : A2 {};
static int which(const A1 &) { return 1; }
static int which(const A2 &) { return 2; }
static int whichp(const A1 *) { return 1; }
static int whichp(const A2 *) { return 2; }
static int whichp(const void *) { return 3; }
static int whichv(A1) { return 1; }
static int whichv(A2) { return 2; }
static int both(const A1 &, int) { return 1; }
static int both(const A2 &, const int &) { return 2; }
static int moved(A1 &&) { return 1; }
static int moved(const A2 &) { return 2; }
int main() {
    A3 a;
    std::printf("%d %d %d %d %d\n", which(a), whichp(&a), whichv(a), both(a, 1), moved(A3()));
    Top<int> t;
    Top<int> u(t, 1);
    Top<int> v(static_cast<Top<int> &&>(t), 1);
    std::printf("\n");
}
`,
    }),
    tut({
        id: "t_implicit_moves_friends", stage: 12, status: "supported", title: "T230: Implicit moves, friend classes and the type of a conditional",
        code: c`#include <cstdio>
#include <type_traits>
#include <utility>
struct Ref { int &&r; };
struct Own { Own() = default; Own(Own &&) = default; Own &operator=(Own &&) = default; int v = 3; };
struct Box { Own o; int n = 1; };
struct Fixed { const int c = 2; int n = 5; };
struct Deep : Box { int k = 9; };
struct A1 { int a = 1; int f() { return 1; } };
struct A2 : A1 { int g() { return 2; } };
struct A3 : A2 {};
static int which(int (A2::*)()) { return 2; }
static int which(int (A3::*)()) { return 3; }
static int null(A1 *) { return 1; }
static int null(...) { return 0; }
class Outer {
    class First { int v = 7; friend class Second; friend class Outer; };
    class Second { public: int see(const First &f) const { return f.v; } };
public:
    int run() const { return First().v; }
};
template <typename T>
class Holder {
public:
    class Part { friend class Holder; T v; explicit Part(T v) : v(v) {} };
    static T out(T v) { return Part(v).v; }
};
template <typename T>
const char *name(T) {
    if (std::is_same<T, char>::value) return "char";
    if (std::is_same<T, bool>::value) return "bool";
    if (std::is_same<T, short>::value) return "short";
    if (std::is_same<T, int>::value) return "int";
    return "other";
}
int main(int argc, char **) {
    int n = 4;
    Ref r{std::move(n)};
    Ref s(std::move(r));
    std::printf("%d\n", s.r);
    std::printf("%d %d %d %d\n", std::is_copy_constructible<Ref>::value, std::is_move_constructible<Ref>::value,
                std::is_copy_assignable<Ref>::value, std::is_move_assignable<Ref>::value);
    std::printf("%d %d %d %d\n", std::is_copy_constructible<Deep>::value, std::is_move_constructible<Deep>::value,
                std::is_copy_assignable<Deep>::value, std::is_move_assignable<Deep>::value);
    std::printf("%d %d %d %d\n", std::is_copy_constructible<Fixed>::value, std::is_move_constructible<Fixed>::value,
                std::is_copy_assignable<Fixed>::value, std::is_move_assignable<Fixed>::value);
    Deep d, e(std::move(d));
    d = std::move(e);
    std::printf("%d %d %d\n", d.o.v, d.n, d.k);
    std::printf("%d %d %d\n", which(&A1::f), null(nullptr), Outer().run() + Holder<int>::out(3));
    const bool t = argc >= 0;
    const char c = 'a';
    const short h = 2;
    std::printf("%s %s %s %s %s\n", name(t ? 'a' : c), name(t ? argc > 5 : argc > 6), name(t ? h : static_cast<short>(3)),
                name(t ? h : c), name(t ? 'a' : 1));
    std::printf("%d %d\n", static_cast<int>(sizeof(t ? 'a' : 'b')), (t ? static_cast<unsigned char>(200) : static_cast<unsigned char>(1)) + 100);
}
`,
    }),
    tut({
        id: "t_named_only_classes", stage: 12, status: "supported", title: "T231: Class templates that a declaration only names",
        code: c`/* A class template that is only named, as in a member's return type, needs no complete arguments. */
#include <cstdio>
#include <type_traits>
#include <utility>
template <typename P>
struct Handle {
    using second = typename P::second_type;
    P *at = nullptr;
};
template <typename It, typename H>
struct Result {
    It position;
    bool inserted;
    H node;
};
template <typename K, typename V, bool Many>
struct Table {
    using value = std::pair<const K, V>;
    using added = Result<value *, Handle<value>>;
    value *first = nullptr;
    added one() { return added{first, true, Handle<value>()}; }
    std::conditional_t<Many, value *, added> two(added &&) { return one(); }
    std::conditional_t<Many, value *, added> three() { return one(); }
    added four(added a) { return a; }
};
struct Tree {
    Table<int, Tree, false> parts;
    int n = 3;
};
template <typename T>
struct Later { T value; };
struct Early {
    Later<Early> make(int n);
    static int count(Later<Early> e);
    int n = 0;
};
Later<Early> Early::make(int k) { Later<Early> r; r.value.n = n + k; return r; }
int Early::count(Later<Early> e) { return e.value.n; }
int main() {
    Tree t;
    std::printf("%d %d %d\n", t.n, t.parts.three().inserted, t.parts.four(t.parts.one()).node.at == nullptr);
    Early e;
    std::printf("%d\n", Early::count(e.make(4)));
}
`,
    }),
    tut({
        id: "t_access_overloads", stage: 12, status: "supported", title: "T232: Access is checked on the overload that a call picks",
        code: c`/* Access is checked on the function that a call picks, not on the first one with that name. */
#include <cstdio>
#include <functional>
class Shelf {
    static int put(int a, int b) { return a * 10 + b; }
    int get(int, int) const { return n; }
    template <typename T> int show(T *) const { return -1; }
    int n = 7;
    static int secret() { return 42; }
    struct Inner {
        int peek(const Shelf &s) { return s.get(1, 2) + secret() + s.n; }
    };
    Shelf &operator+=(const char *) { return *this; }
protected:
    int kept(int a) { return a + n; }
public:
    int put(int a) { return put(a, 1); }
    int get(int) const { return get(0, 0) + 1; }
    template <typename T> int show(T v) const { return (int)v + show(&v); }
    int inner() { Inner i; return i.peek(*this); }
    int by_lambda() {
        auto f = [this](int k) { return get(k, k) + secret() + n; };
        auto g = [](const Shelf &s) { return s.get(1, 1) + secret(); };
        return f(1) + g(*this);
    }
    Shelf &operator+=(int k) { n += k; return *this; }
    int kept(int a, int b) { return kept(a) + b; }
    friend int outside(const Shelf &s);
};
int outside(const Shelf &s) { return s.get(3, 3) + Shelf::secret(); }
class Wide : public Shelf {
public:
    using Shelf::kept;
    int twice(int a) { return kept(a) + Shelf::kept(a, 1); }
};
int main() {
    Shelf s;
    std::printf("%d %d %d\n", s.put(4), s.get(1), s.show(5));
    std::printf("%d %d\n", s.inner(), s.by_lambda());
    s += 3;
    std::printf("%d %d %d\n", s.get(2), s.kept(1, 2), outside(s));
    Wide w;
    std::printf("%d %d\n", w.twice(2), w.kept(5));
}
`,
    }),
    tut({
        id: "t_nested_class_access", stage: 12, status: "supported", title: "T233: Nested classes use the members of the classes around them",
        code: c`/* Functions of nested classes may use everything in the classes around them. */
#include <cstdio>
#include <string>
#include <vector>
class Bank {
    class Account {
    public:
        explicit Account(Bank &b) : bank(b), id(b.next_id++) { b.log("open", id); }
        ~Account() { bank.log("close", id); }
        int fee() const { return bank.rate * limit + twice(id); }
        struct Note {
            int size(const Bank &b) const { return (int)b.lines.size() * factor() + limit; }
            static int factor() { return Bank::base; }
        };
        friend int peek(const Account &a) { return a.id + a.bank.rate; }
    private:
        Bank &bank;
        int id;
    };
    static int twice(int v) { return v * 2; }
    void log(const char *what, int id) { lines.push_back(std::string(what) + std::to_string(id)); }
    static constexpr int limit = 5;
    enum { base = 3 };
    std::vector<std::string> lines;
    int rate = 4, next_id = 1;
public:
    int run() {
        int sum = 0;
        { Account a(*this), b(*this); sum = a.fee() * 100 + b.fee() + peek(b); }
        return sum;
    }
    int note() const { return Account::Note().size(*this); }
    const std::vector<std::string> &all() const { return lines; }
};
template <typename T>
class Stack {
    struct Cell;
    Cell *top = nullptr;
    struct Cell {
        T value;
        Cell *below;
        int depth(const Stack &s) const { return s.start + (below ? below->depth(s) + 1 : 0); }
    };
    int start = 1;
public:
    ~Stack() { while (top) { Cell *c = top; top = c->below; delete c; } }
    void push(T v) { top = new Cell{v, top}; }
    int depth() const { return top ? top->depth(*this) : 0; }
};
class Tag {
    int v = 6;
    struct Reader;
public:
    int read() const;
};
struct Tag::Reader { static int get(const Tag &t) { return t.v; } };
int Tag::read() const { return Reader::get(*this); }
int main() {
    Bank b;
    std::printf("%d %d\n", b.run(), b.note());
    for (const auto &l : b.all()) std::printf("%s ", l.c_str());
    Stack<double> s;
    s.push(1.5);
    s.push(2.5);
    std::printf("\n%d %d\n", s.depth(), Tag().read());
}
`,
    }),
    tut({
        id: "t_unordered_set_buckets", stage: 12, status: "supported", title: "T234: Buckets, growth and order of std::unordered_set with a known hash",
        code: c`/* unordered_set and unordered_multiset: growth, order for a known hash, and how often hash and equality are called. */
#include <cstdio>
#include <initializer_list>
#include <iterator>
#include <string>
#include <type_traits>
#include <unordered_set>
#include <utility>

static int hashes = 0, equals = 0;
struct Hash {
    std::size_t factor = 1;
    std::size_t operator()(int x) const { ++hashes; return static_cast<std::size_t>(x) * factor; }
};
struct Equal {
    bool operator()(int a, int b) const { ++equals; return a == b; }
};
using S = std::unordered_set<int, Hash, Equal>;
using M = std::unordered_multiset<int, Hash, Equal>;

template <typename C>
static void show(const char *what, const C &c) {
    std::printf("%s:", what);
    for (const int x : c) std::printf(" %d", x);
    /* Libraries differ in how often they hash an element of a multiset. */
    if (std::is_same<C, M>::value) hashes = 0;
    std::printf(" | %u in %u, %d %d\n", static_cast<unsigned>(c.size()), static_cast<unsigned>(c.bucket_count()), hashes, equals);
    hashes = equals = 0;
}

template <typename C>
static bool sound(const C &c) {
    std::size_t n = 0;
    for (std::size_t b = 0; b < c.bucket_count(); ++b) {
        std::size_t here = 0;
        for (auto it = c.begin(b); it != c.end(b); ++it, ++here) {
            if (c.bucket(*it) != b) return false;
        }
        if (here != c.bucket_size(b)) return false;
        n += here;
    }
    return n == c.size() && n == static_cast<std::size_t>(std::distance(c.begin(), c.end()));
}

int main() {
    {
        S s;
        show("empty", s);
        for (int i = 0; i < 12; ++i) {
            const auto r = s.insert(i * 7 % 40);
            std::printf("%d%d ", r.second, *r.first == i * 7 % 40);
        }
        show("twelve", s);
        std::printf("%d %d ", s.insert(7).second, static_cast<int>(s.count(8)));
        show("again", s);
        std::printf("%d %d %d ", s.find(14) != s.end(), s.find(1000) == s.end(), sound(s));
        show("found", s);
        s.rehash(50);
        show("rehash 50", s);
        s.rehash(0);
        show("rehash 0", s);
        s.reserve(100);
        show("reserve 100", s);
        s.max_load_factor(2.5f);
        s.rehash(1);
        show("rehash 1", s);
        std::printf("%d %.4f %.4f\n", sound(s), static_cast<double>(s.load_factor()), static_cast<double>(s.max_load_factor()));
        hashes = equals = 0;
        std::printf("%d %d ", static_cast<int>(s.erase(14)), static_cast<int>(s.erase(15)));
        auto it = s.erase(s.begin());
        std::printf("%d ", it == s.begin());
        show("erased", s);
        it = s.erase(std::next(s.begin(), 2), std::next(s.begin(), 6));
        std::printf("%d %d ", it == std::next(s.begin(), 2), sound(s));
        show("range erased", s);
        S t(s), u;
        show("copy", t);
        u = s;
        show("assigned", u);
        u.insert({100, 101, 102});
        t = u;
        show("assigned larger", t);
        u = {5, 6, 5, 7};
        show("list", u);
        t.swap(u);
        show("swapped t", t);
        show("swapped u", u);
        S v(std::move(u));
        show("moved", v);
        std::printf("%d %d\n", static_cast<int>(u.size()), u.begin() == u.end());
        v.clear();
        show("cleared", v);
        v.insert(3);
        show("reused", v);
    }
    {
        S s(8);
        for (int i = 0; i < 20; ++i) s.insert(i * 8);
        show("power of two", s);
        s.rehash(16);
        show("still", s);
        s.rehash(64);
        show("64", s);
        s.erase(s.begin(), std::next(s.begin(), 15));
        s.rehash(0);
        show("shrunk", s);
        S t({1, 2, 3}, 0, Hash{5});
        show("factor", t);
        std::printf("%d %d %d\n", static_cast<int>(t.hash_function()(3)), t.key_eq()(2, 2), static_cast<int>(t.bucket(3)));
        hashes = equals = 0;
        s = t;
        show("other hash", s);
        S all(0, Hash{0});
        for (int i = 0; i < 6; ++i) all.insert(i);
        show("one bucket", all);
        std::printf("%d ", static_cast<int>(all.bucket_size(0)));
        all.erase(3);
        show("one less", all);
    }
    {
        M m;
        for (int i = 0; i < 14; ++i) m.insert(i % 5);
        show("multi", m);
        std::printf("%d %d %d ", static_cast<int>(m.count(2)), static_cast<int>(m.count(9)), sound(m));
        const auto r = m.equal_range(1);
        std::printf("%d ", static_cast<int>(std::distance(r.first, r.second)));
        show("counted", m);
        m.insert({20, 31, 20, 1});
        show("more", m);
        m.rehash(100);
        show("rehash", m);
        std::printf("%d ", static_cast<int>(m.erase(1)));
        m.erase(m.find(2));
        show("erased", m);
        m.insert(m.find(3), 3);
        m.insert(m.begin(), 4);
        m.emplace_hint(m.end(), 0);
        show("hinted", m);
        M n(m.begin(), m.end(), 3);
        show("from range", n);
        std::printf("%d %d ", m == n, m != n);
        show("equal", n);
        n.erase(n.find(0));
        n.insert(77);
        std::printf("%d ", m == n);
        show("different", n);
        M o(0, Hash{0});
        for (int i = 0; i < 9; ++i) o.insert(i % 3);
        show("one bucket", o);
        std::printf("%d %d\n", static_cast<int>(o.erase(1)), sound(o));
    }
    {
        std::unordered_set<std::string> words;
        unsigned state = 7;
        int added = 0, removed = 0;
        for (int i = 0; i < 5000; ++i) {
            state = state * 1103515245u + 12345u;
            const std::string w = "w" + std::to_string(state >> 16 & 1023);
            if (state >> 28 & 1) added += words.insert(w).second;
            else removed += static_cast<int>(words.erase(w));
        }
        std::printf("%d %d %d %d\n", added, removed, static_cast<int>(words.size()), sound(words));
    }
}
`,
    }),
    tut({
        id: "t_unordered_map_adding", stage: 12, status: "supported", title: "T235: Every way to add to an unordered map, and what it copies or moves",
        code: c`/* unordered_map and unordered_multimap: every way to add and look up elements, and what is copied or moved. */
#include <algorithm>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

static int made = 0, copied = 0, moved = 0;
struct Item {
    int v;
    Item(int v = -1) : v(v) { ++made; }
    Item(int a, int b) : v(a * b) { ++made; }
    Item(const Item &o) : v(o.v) { ++copied; }
    Item(Item &&o) noexcept : v(o.v) { o.v = -2; ++moved; }
    Item &operator=(const Item &o) { v = o.v; ++copied; return *this; }
    Item &operator=(Item &&o) noexcept { v = o.v; o.v = -2; ++moved; return *this; }
};
static void counts(const char *what) {
    std::printf("%s %d %d %d\n", what, made, copied, moved);
    made = copied = moved = 0;
}

template <typename C>
static void sorted(const char *what, const C &c) {
    std::vector<std::pair<std::string, int>> v;
    for (const auto &e : c) v.emplace_back(e.first, e.second);
    std::sort(v.begin(), v.end());
    std::printf("%s:", what);
    for (const auto &e : v) std::printf(" %s=%d", e.first.c_str(), e.second);
    std::printf("\n");
}

struct Point {
    int x, y;
    bool operator==(const Point &o) const { return x == o.x && y == o.y; }
};
namespace std {
template <>
struct hash<Point> {
    size_t operator()(const Point &p) const noexcept { return static_cast<size_t>(p.x * 31 + p.y); }
};
}
enum class Color { red, green, blue };

int main() {
    {
        std::unordered_map<std::string, int> m{{"one", 1}, {"two", 2}, {"one", 11}};
        m["three"] = 3;
        ++m["four"];
        m.insert({"five", 5});
        m.insert(std::make_pair("six", 6));
        m.emplace("seven", 7);
        m.insert(m.end(), {"eight", 8});
        m.emplace_hint(m.begin(), "nine", 9);
        std::printf("%d %d ", m.try_emplace("one", 100).second, m.try_emplace("ten", 10).second);
        std::printf("%d %d ", m.insert_or_assign("two", 22).second, m.insert_or_assign("eleven", 11).second);
        m.insert_or_assign(m.begin(), "three", 33);
        m.try_emplace(m.begin(), "twelve", 12);
        std::printf("%d %d %d\n", m.at("three"), static_cast<int>(m.count("none")), static_cast<int>(m.size()));
        sorted("map", m);
        for (auto &e : m) e.second *= 2;
        for (auto it = m.begin(); it != m.end();) {
            if (it->second % 4 == 0) it = m.erase(it);
            else ++it;
        }
        sorted("left", m);
        const auto &c = m;
        std::printf("%d %d %d\n", c.at("one"), c.find("one")->second, c.find("two") == c.end());
        m = {{"x", 1}, {"y", 2}, {"x", 3}};
        sorted("list", m);
        std::printf("%d %d\n", m == std::unordered_map<std::string, int>{{"y", 2}, {"x", 1}}, m != c);
    }
    {
        std::unordered_map<int, Item> m;
        m[1];
        counts("[]");
        m[1] = Item(5);
        counts("[] =");
        m.insert({2, Item(6)});
        counts("insert");
        const std::pair<const int, Item> p(2, 7);
        m.insert(p);
        counts("insert old");
        m.emplace(3, 8);
        counts("emplace");
        m.emplace(3, 9);
        counts("emplace old");
        m.emplace(std::piecewise_construct, std::forward_as_tuple(4), std::forward_as_tuple(5, 6));
        counts("piecewise");
        m.try_emplace(5, 7, 8);
        m.try_emplace(5, 9, 9);
        counts("try_emplace");
        m.insert_or_assign(5, Item(1));
        m.insert_or_assign(6, Item(2));
        counts("insert_or_assign");
        std::unordered_map<int, Item> n(m), o(std::move(m));
        counts("copy, move");
        n = o;
        counts("copy again");
        m = std::move(n);
        counts("move again");
        int sum = 0;
        for (const auto &e : o) sum += e.first * e.second.v;
        std::printf("%d %d %d\n", sum, static_cast<int>(m.size()), static_cast<int>(n.size()));
        std::vector<std::pair<int, Item>> v{{1, 1}, {2, 2}, {1, 3}};
        counts("vector");
        std::unordered_map<int, Item> q(v.begin(), v.end());
        counts("range");
        std::unordered_multimap<int, Item> r(v.begin(), v.end());
        counts("multi range");
        q.insert(v.begin(), v.end());
        counts("range again");
    }
    {
        std::unordered_map<std::string, std::unique_ptr<int>> m;
        m["a"] = std::make_unique<int>(1);
        m.emplace("b", std::make_unique<int>(2));
        m.insert({"c", std::make_unique<int>(3)});
        auto three = std::make_unique<int>(4);
        std::printf("%d ", m.try_emplace("c", std::move(three)).second);
        std::printf("%d %d %d\n", three != nullptr, *m.at("c"), *m["a"] + *m["b"]);
        std::unordered_map<std::string, std::unique_ptr<int>> n = std::move(m);
        std::printf("%d %d\n", static_cast<int>(n.size()), static_cast<int>(m.size()));
    }
    {
        std::unordered_multimap<std::string, int> m{{"b", 1}, {"a", 2}};
        m.insert({"b", 3});
        m.emplace("b", 4);
        m.insert(std::make_pair("c", 5));
        m.insert({{"a", 6}, {"d", 7}});
        std::printf("%d %d %d\n", static_cast<int>(m.count("b")), static_cast<int>(m.count("z")), static_cast<int>(m.size()));
        auto r = m.equal_range("b");
        for (auto it = r.first; it != r.second; ++it) std::printf("%d ", it->second);
        std::unordered_multimap<std::string, int> n{{"d", 7}, {"a", 6}, {"a", 2}, {"b", 4}, {"b", 1}, {"b", 3}, {"c", 5}};
        std::printf("| %d ", m == n);
        n.find("c")->second = 6;
        std::printf("%d ", m == n);
        m.erase(r.first);
        std::printf("%d %d ", static_cast<int>(m.erase("b")), static_cast<int>(m.erase("q")));
        sorted("multi", m);
    }
    {
        std::unordered_map<Point, char> g;
        for (int x = 0; x < 5; ++x)
            for (int y = 0; y < 5; ++y) g[{x, y}] = static_cast<char>('a' + x * 5 + y);
        std::printf("%c %d %c\n", g.at({3, 2}), static_cast<int>(g.count({5, 5})), g.find(Point{1, 1})->second);
        std::unordered_map<Color, const char *> names{{Color::red, "red"}, {Color::blue, "blue"}};
        std::printf("%s %d\n", names[Color::blue], names[Color::green] == nullptr);
        auto hash = [](const std::string &s) { return s.size(); };
        auto same = [](const std::string &a, const std::string &b) { return a.size() == b.size(); };
        std::unordered_map<std::string, int, decltype(hash), decltype(same)> by_size(4, hash, same);
        for (const char *w : {"to", "be", "or", "not", "that", "is", "question"}) ++by_size[w];
        std::printf("%d %d %d\n", by_size["xx"], by_size["yyyy"], static_cast<int>(by_size.size()));
        std::unordered_map<int, std::function<int(int)>> f;
        f[1] = [](int x) { return x + 1; };
        f[2] = [&f](int x) { return f[1](x) * 2; };
        std::printf("%d\n", f[2](10));
        std::unordered_map<int, std::unordered_map<int, std::vector<int>>> deep;
        deep[1][2].push_back(3);
        deep[1][2].push_back(4);
        deep[1][5];
        auto copy = deep;
        copy[1][2][0] = 9;
        std::printf("%d %d %d\n", deep[1][2][0], copy[1][2][0], static_cast<int>(copy[1].size()));
        for (auto &[k, v] : deep[1]) v.push_back(k);
        std::printf("%d %d\n", deep[1][2].back(), deep[1][5].back());
    }
}
`,
    }),
    tut({
        id: "t_unordered_node_handles", stage: 12, status: "supported", title: "T236: Node handles, merging and allocators of the unordered containers",
        code: c`/* Node handles, merging and allocators that differ, for the unordered containers. */
#include <algorithm>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

static int blocks = 0;
template <typename T, bool Follow>
struct Arena {
    using value_type = T;
    using propagate_on_container_copy_assignment = std::bool_constant<Follow>;
    using propagate_on_container_move_assignment = std::bool_constant<Follow>;
    using propagate_on_container_swap = std::bool_constant<Follow>;
    template <typename U>
    struct rebind { using other = Arena<U, Follow>; };
    int id;
    explicit Arena(int id = 0) : id(id) {}
    template <typename U>
    Arena(const Arena<U, Follow> &o) : id(o.id) {}
    T *allocate(std::size_t n) { ++blocks; return std::allocator<T>().allocate(n); }
    void deallocate(T *p, std::size_t n) { --blocks; std::allocator<T>().deallocate(p, n); }
    Arena select_on_container_copy_construction() const { return Arena(id + 100); }
};
template <typename T, typename U, bool F>
bool operator==(const Arena<T, F> &a, const Arena<U, F> &b) { return a.id == b.id; }
template <typename T, typename U, bool F>
bool operator!=(const Arena<T, F> &a, const Arena<U, F> &b) { return a.id != b.id; }

template <typename C>
static void show(const char *what, const C &c) {
    std::vector<std::string> v;
    for (const auto &e : c) {
        if constexpr (std::is_same<typename C::value_type, typename C::key_type>::value) v.push_back(e);
        else v.push_back(e.first + "=" + std::to_string(e.second));
    }
    std::sort(v.begin(), v.end());
    std::printf("%s:", what);
    for (const auto &e : v) std::printf(" %s", e.c_str());
    std::printf(" (%u)\n", static_cast<unsigned>(c.size()));
}

template <bool Follow>
static void allocators() {
    using A = Arena<std::pair<const std::string, int>, Follow>;
    using M = std::unordered_map<std::string, int, std::hash<std::string>, std::equal_to<std::string>, A>;
    M a({{"one", 1}, {"two", 2}, {"three", 3}}, 0, A(1)), b({{"four", 4}, {"five", 5}}, 0, A(2));
    M c(a), d(a, A(3)), e(std::move(b), A(2)), f(std::move(a), A(4));
    std::printf("%d %d %d %d | ", c.get_allocator().id, d.get_allocator().id, e.get_allocator().id, f.get_allocator().id);
    show("moved from", a);
    show("other allocator", f);
    c = e;
    std::printf("%d ", c.get_allocator().id);
    show("copied", c);
    d = std::move(e);
    std::printf("%d ", d.get_allocator().id);
    show("moved", d);
    M g(f.get_allocator());
    g["zero"] = 0;
    swap(g, f);
    show("swapped", g);
    M h(A(7));
    if (Follow) swap(h, g);
    std::printf("%d %d\n", h.get_allocator().id, g.get_allocator().id);
    M i(10, A(8)), j(10, std::hash<std::string>(), A(9));
    M k(f.begin(), f.end(), 3, A(10)), l(f.begin(), f.end(), 3, std::hash<std::string>(), A(11));
    std::printf("%d %d %d %d %d\n", i.get_allocator().id, j.get_allocator().id, k.get_allocator().id, l.get_allocator().id, k == l);
}

int main() {
    {
        std::unordered_map<std::string, int> a{{"b", 2}, {"d", 4}, {"a", 1}, {"c", 3}}, b{{"c", 33}, {"e", 55}};
        auto node = a.extract("b");
        std::printf("%d %d %s %d\n", node.empty(), static_cast<bool>(node), node.key().c_str(), node.mapped());
        node.key() = "z";
        node.mapped() = 26;
        auto r = b.insert(std::move(node));
        std::printf("%d %d %s %d\n", r.inserted, r.node.empty(), r.position->first.c_str(), node.empty());
        auto taken = b.insert(a.extract(a.find("c")));
        std::printf("%d %d %d %s\n", taken.inserted, taken.position->second, taken.node.mapped(), taken.node.key().c_str());
        auto none = b.insert(a.extract("nothing"));
        std::printf("%d %d %d\n", none.inserted, none.position == b.end(), none.node.empty());
        a.insert(a.begin(), std::move(taken.node));
        show("a", a);
        show("b", b);
        b.merge(a);
        show("a", a);
        show("b", b);
        std::unordered_multimap<std::string, int> m{{"b", 0}, {"a", 9}, {"b", 1}};
        m.merge(a);
        m.merge(std::unordered_map<std::string, int>{{"b", 7}, {"0", 8}});
        show("m", m);
        b.merge(m);
        std::printf("%d %d\n", static_cast<int>(b.size()), static_cast<int>(m.size()));
        auto x = m.extract("b");
        auto it = m.insert(std::move(x));
        std::printf("%s %d\n", it->first.c_str(), static_cast<int>(m.count("b")));
        static_assert(std::is_same<decltype(m)::node_type, decltype(a)::node_type>::value, "");
    }
    {
        struct Length {
            std::size_t operator()(const std::string &s) const { return s.size(); }
        };
        std::unordered_set<std::string> s{"pear", "fig", "apple"};
        std::unordered_multiset<std::string, Length> m{"fig", "fig", "kiwi"};
        auto node = s.extract("apple");
        node.value() += "s";
        m.insert(std::move(node));
        m.insert(m.begin(), s.extract("pear"));
        s.merge(m);
        show("s", s);
        show("m", m);
        const auto left = s.extract("fig");
        std::printf("%s\n", left.value().c_str());
        std::unordered_set<int> big, small;
        for (int i = 0; i < 1000; ++i) (i % 3 ? big : small).insert(i % 700);
        const std::size_t all = big.size() + small.size();
        big.merge(small);
        std::printf("%d %d %d\n", static_cast<int>(big.size()), static_cast<int>(small.size()), all == big.size() + small.size());
        int lost = 0;
        for (int i = 0; i < 700; ++i) lost += !big.count(i);
        std::printf("%d\n", lost);
    }
    allocators<false>();
    allocators<true>();
    std::printf("left %d\n", blocks);
}
`,
    }),
    tut({
        id: "t_unordered_types", stage: 12, status: "supported", title: "T237: Types, class deduction and local iterators of the unordered containers",
        code: c`/* The types of the unordered containers, class deduction, local iterators, and algorithms on them. */
#include <algorithm>
#include <cstdio>
#include <functional>
#include <iterator>
#include <memory>
#include <numeric>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

template <typename A, typename B>
constexpr bool same = std::is_same<A, B>::value;

using M = std::unordered_map<int, char>;
static_assert(same<M::key_type, int> && same<M::mapped_type, char> && same<M::value_type, std::pair<const int, char>>, "");
static_assert(same<M::hasher, std::hash<int>> && same<M::key_equal, std::equal_to<int>>, "");
static_assert(same<M::allocator_type, std::allocator<std::pair<const int, char>>>, "");
static_assert(same<M::reference, M::value_type &> && same<M::const_reference, const M::value_type &>, "");
static_assert(same<M::pointer, M::value_type *> && same<M::const_pointer, const M::value_type *>, "");
static_assert(same<M::size_type, std::size_t> && same<M::difference_type, std::ptrdiff_t>, "");
static_assert(same<M::iterator::reference, M::value_type &> && same<M::const_iterator::reference, const M::value_type &>, "");
static_assert(same<M::local_iterator::reference, M::value_type &>, "");
static_assert(same<M::const_local_iterator::reference, const M::value_type &>, "");
static_assert(std::is_convertible<M::iterator, M::const_iterator>::value && !std::is_convertible<M::const_iterator, M::iterator>::value, "");
static_assert(std::is_convertible<M::local_iterator, M::const_local_iterator>::value, "");
static_assert(same<std::iterator_traits<M::iterator>::iterator_category, std::forward_iterator_tag>, "");
static_assert(same<std::iterator_traits<M::local_iterator>::iterator_category, std::forward_iterator_tag>, "");
using S = std::unordered_set<int>;
static_assert(same<S::value_type, int> && same<S::iterator::reference, const int &>, "");
static_assert(same<S::node_type, std::unordered_multiset<int>::node_type> && same<S::node_type::value_type, int>, "");
static_assert(same<M::node_type::mapped_type, char> && !std::is_copy_constructible<M::node_type>::value, "");
static_assert(!std::is_convertible<int, S>::value && std::is_constructible<S, int>::value, "");
static_assert(!std::is_constructible<S, std::unordered_multiset<int>>::value, "");
static_assert(sizeof(S) == 20 && sizeof(M) == 20 && sizeof(M::iterator) == 4, "");

struct Tree {
    std::string name;
    std::unordered_map<std::string, Tree> parts;
};
static int depth(const Tree &t) {
    int most = 0;
    for (const auto &p : t.parts) most = std::max(most, depth(p.second));
    return most + 1;
}

int main() {
    {
        std::vector<int> v{3, 1, 2, 3};
        std::unordered_set a(v.begin(), v.end());
        std::unordered_set b{3, 1, 2};
        std::unordered_set c(v.begin(), v.end(), 5, std::hash<int>(), std::equal_to<>());
        std::unordered_set d({5, 4}, 5, std::hash<int>());
        std::unordered_set e(v.begin(), v.end(), 5, std::allocator<int>());
        std::unordered_set f({1.5, 0.5}, 5, std::allocator<double>());
        std::unordered_multiset g(v.begin(), v.end());
        std::unordered_multiset h{std::string("x"), std::string("x")};
        std::unordered_multiset i(v.begin(), v.end(), 9);
        std::unordered_set j(a);
        static_assert(same<decltype(a), S> && same<decltype(b), S> && same<decltype(d), S> && same<decltype(e), S>, "");
        static_assert(same<decltype(c), std::unordered_set<int, std::hash<int>, std::equal_to<>>>, "");
        static_assert(same<decltype(f), std::unordered_set<double>> && same<decltype(g), std::unordered_multiset<int>>, "");
        static_assert(same<decltype(h), std::unordered_multiset<std::string>> && same<decltype(i), decltype(g)>, "");
        std::printf("%d %d %d %d %d %d %d %d %d\n", a == b, static_cast<int>(c.size()), static_cast<int>(d.size()), e == j,
                    static_cast<int>(f.size()), static_cast<int>(g.count(3)), static_cast<int>(h.size()), i == g, a != j);
        std::vector<std::pair<int, char>> p{{2, 'b'}, {1, 'a'}, {2, 'c'}};
        std::unordered_map k(p.begin(), p.end());
        std::unordered_map l{std::pair<int, char>{2, 'x'}, {1, 'y'}};
        std::unordered_multimap m(p.begin(), p.end());
        std::unordered_multimap n(l.begin(), l.end());
        std::unordered_map o(p.begin(), p.end(), 3, std::hash<int>(), std::equal_to<int>());
        std::unordered_map q(p.begin(), p.end(), 4, std::allocator<std::pair<const int, char>>());
        std::unordered_map r({std::pair<int, char>{4, 'd'}}, 4, std::hash<int>(), std::allocator<std::pair<const int, char>>());
        static_assert(same<decltype(k), M> && same<decltype(l), M> && same<decltype(o), M> && same<decltype(q), M> && same<decltype(r), M>, "");
        static_assert(same<decltype(m), std::unordered_multimap<int, char>> && same<decltype(n), decltype(m)>, "");
        std::printf("%c%c%d%d%c%c%c\n", k[2], l[2], static_cast<int>(m.size()), static_cast<int>(n.size()), o[1], q[2], r[4]);
    }
    {
        std::unordered_map<std::string_view, int> count;
        const std::string_view text = "the cat and the dog and the bird";
        for (std::size_t at = 0; at < text.size();) {
            const std::size_t end = std::min(text.find(' ', at), text.size());
            ++count[text.substr(at, end - at)];
            at = end + 1;
        }
        std::vector<std::pair<std::string_view, int>> best(count.begin(), count.end());
        std::sort(best.begin(), best.end(), [](const auto &a, const auto &b) {
            return a.second != b.second ? a.second > b.second : a.first < b.first;
        });
        for (const auto &e : best) std::printf("%.*s %d, ", static_cast<int>(e.first.size()), e.first.data(), e.second);
        std::printf("\n");
        Tree t{"root", {}};
        t.parts["a"].parts["b"].parts["c"].name = "leaf";
        t.parts["d"];
        Tree copy = t;
        copy.parts["a"].parts.clear();
        std::printf("%d %d %d\n", depth(t), depth(copy), static_cast<int>(copy.parts.size()));
    }
    {
        std::unordered_map<int, int> m;
        for (int i = 0; i < 50; ++i) m[i * i] = i;
        const auto &c = m;
        int sum = 0, buckets = 0;
        for (std::size_t b = 0; b < m.bucket_count(); ++b) {
            for (auto it = m.begin(b); it != m.end(b); it++) it->second += 1;
            for (auto it = c.cbegin(b); it != c.cend(b); ++it) sum += (*it).second;
            std::unordered_map<int, int>::const_local_iterator i = m.begin(b);
            buckets += i == c.begin(b);
        }
        std::printf("%d %d %d %d\n", sum, buckets == static_cast<int>(m.bucket_count()), m.max_bucket_count() > 1000, m.max_size() > 1000);
        std::printf("%d %d\n", m.load_factor() <= m.max_load_factor(), static_cast<int>(m.bucket_size(m.bucket(49))) > 0);
        std::unordered_map<int, int>::iterator i = m.begin();
        std::unordered_map<int, int>::const_iterator j = i, k;
        k = j++;
        std::printf("%d %d %d %d\n", i == k, j != i, ++i == j, std::accumulate(c.begin(), c.end(), 0, [](int s, const auto &e) { return s + e.second; }));
        std::unordered_set<int> evens;
        std::vector<int> v(20);
        std::iota(v.begin(), v.end(), 0);
        std::copy_if(v.begin(), v.end(), std::inserter(evens, evens.end()), [](int x) { return x % 2 == 0; });
        std::printf("%d %d %d\n", static_cast<int>(evens.size()), static_cast<int>(std::count_if(evens.begin(), evens.end(), [](int x) { return x > 9; })),
                    *std::max_element(evens.begin(), evens.end()));
        std::unordered_multiset<int> x{1, 2, 2, 3}, y{2, 3, 1, 2}, z{1, 1, 2, 3};
        std::printf("%d %d %d\n", x == y, x == z, y != z);
        std::unordered_set<std::unique_ptr<int>> owners;
        owners.insert(std::make_unique<int>(4));
        std::printf("%d %d\n", **owners.begin(), static_cast<int>(owners.count(nullptr)));
        std::unordered_set<bool> flags{true, false, true};
        std::unordered_set<double> reals{0.0, -0.0, 1.5};
        std::unordered_set<const char *> pointers{"", nullptr};
        std::printf("%d %d %d\n", static_cast<int>(flags.size()), static_cast<int>(reals.size()), static_cast<int>(pointers.size()));
    }
}
`,
    }),
    tut({
        id: "t_unordered_programs", stage: 12, status: "supported", title: "T238: Two sums, anagrams, a cache and a graph search with unordered containers",
        code: c`/* Everyday programs on the unordered containers: two sums, grouping, graph search, a cache, and a large table. */
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <list>
#include <queue>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

static std::pair<int, int> two_sum(const std::vector<int> &v, int target) {
    std::unordered_map<int, int> seen;
    for (int i = 0; i < static_cast<int>(v.size()); ++i) {
        const auto found = seen.find(target - v[i]);
        if (found != seen.end()) return {found->second, i};
        seen.emplace(v[i], i);
    }
    return {-1, -1};
}
static std::vector<std::vector<std::string>> group(const std::vector<std::string> &words) {
    std::unordered_map<std::string, std::vector<std::string>> groups;
    for (const auto &w : words) {
        std::string key = w;
        std::sort(key.begin(), key.end());
        groups[key].push_back(w);
    }
    std::vector<std::vector<std::string>> result;
    for (auto &[key, list] : groups) result.push_back(std::move(list));
    std::sort(result.begin(), result.end());
    return result;
}
static int longest_run(const std::vector<int> &v) {
    const std::unordered_set<int> all(v.begin(), v.end());
    int best = 0;
    for (const int x : all) {
        if (all.count(x - 1)) continue;
        int n = 1;
        while (all.count(x + n)) ++n;
        best = std::max(best, n);
    }
    return best;
}

class Cache {
    std::size_t room_;
    std::list<std::pair<int, int>> order_;
    std::unordered_map<int, std::list<std::pair<int, int>>::iterator> where_;
public:
    explicit Cache(std::size_t room) : room_(room) {}
    int get(int key) {
        const auto it = where_.find(key);
        if (it == where_.end()) return -1;
        order_.splice(order_.begin(), order_, it->second);
        return it->second->second;
    }
    void put(int key, int value) {
        if (get(key) != -1) {
            order_.front().second = value;
            return;
        }
        if (order_.size() == room_) {
            where_.erase(order_.back().first);
            order_.pop_back();
        }
        order_.emplace_front(key, value);
        where_[key] = order_.begin();
    }
};

struct State {
    int a, b;
    friend bool operator==(State x, State y) { return x.a == y.a && x.b == y.b; }
};
struct StateHash {
    std::size_t operator()(State s) const { return std::hash<int>()(s.a) * 31 + std::hash<int>()(s.b); }
};
/* The fewest steps to measure an amount with two jugs. */
static int jugs(int big, int small, int wanted) {
    std::unordered_map<State, int, StateHash> steps{{State{0, 0}, 0}};
    std::queue<State> todo;
    todo.push({0, 0});
    while (!todo.empty()) {
        const State s = todo.front();
        todo.pop();
        const int so_far = steps.at(s);
        if (s.a == wanted || s.b == wanted) return so_far;
        const int over = std::min(s.a, small - s.b), back = std::min(s.b, big - s.a);
        for (const State next : {State{big, s.b}, State{s.a, small}, State{0, s.b}, State{s.a, 0},
                                 State{s.a - over, s.b + over}, State{s.a + back, s.b - back}}) {
            if (steps.try_emplace(next, so_far + 1).second) todo.push(next);
        }
    }
    return -1;
}

int main() {
    const auto pair = two_sum({2, 7, 11, 15, -4}, 11);
    std::printf("%d %d\n", pair.first, pair.second);
    for (const auto &g : group({"eat", "tea", "tan", "ate", "nat", "bat"})) {
        for (const auto &w : g) std::printf("%s ", w.c_str());
        std::printf("| ");
    }
    std::printf("\n%d\n", longest_run({100, 4, 200, 1, 3, 2, 101, 102}));
    Cache cache(2);
    cache.put(1, 1);
    cache.put(2, 2);
    std::printf("%d ", cache.get(1));
    cache.put(3, 3);
    std::printf("%d ", cache.get(2));
    cache.put(4, 4);
    std::printf("%d %d %d\n", cache.get(1), cache.get(3), cache.get(4));
    std::printf("%d %d %d\n", jugs(5, 3, 4), jugs(9, 4, 6), jugs(6, 4, 5));
    std::unordered_map<std::uint32_t, std::uint32_t> large;
    std::uint32_t x = 1, sum = 0;
    for (int i = 0; i < 100000; ++i) {
        x = x * 1664525u + 1013904223u;
        large[x >> 12] += 1;
        if (i % 3 == 0) large.erase(x >> 13);
    }
    for (const auto &e : large) sum += e.first * e.second;
    std::printf("%u %u\n", static_cast<unsigned>(large.size()), static_cast<unsigned>(sum));
    std::unordered_map<long long, const char *> wide{{1LL << 40, "wide"}, {1, "one"}};
    std::printf("%s %s\n", wide[1LL << 40], wide.count(1LL << 41) ? "?" : "none");
}
`,
    }),
    tut({
        id: "t_unordered_in_classes", stage: 12, status: "supported", title: "T239: Unordered containers as members, bases and template arguments",
        code: c`/* Unordered containers in classes and templates: function pointers as hash, own keys, members, and inheritance. */
#include <algorithm>
#include <array>
#include <cstdio>
#include <functional>
#include <iterator>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

struct PairHash {
    template <typename A, typename B>
    std::size_t operator()(const std::pair<A, B> &p) const { return std::hash<A>{}(p.first) ^ (std::hash<B>{}(p.second) << 1); }
};
static std::size_t last_digit(const int &x) { return static_cast<std::size_t>(x % 10); }
static bool same_digit(const int &a, const int &b) { return a % 10 == b % 10; }

class Person {
    std::string name_;
    int age_;
    friend struct std::hash<Person>;
public:
    Person(std::string name, int age) : name_(std::move(name)), age_(age) {}
    bool operator==(const Person &o) const { return name_ == o.name_ && age_ == o.age_; }
    const std::string &name() const { return name_; }
};
template <>
struct std::hash<Person> {
    std::size_t operator()(const Person &p) const { return std::hash<std::string>()(p.name_) + static_cast<std::size_t>(p.age_); }
};

template <typename Map, typename Pred>
static std::size_t remove_if(Map &m, Pred pred) {
    const auto before = m.size();
    for (auto it = m.begin(), last = m.end(); it != last;) it = pred(*it) ? m.erase(it) : std::next(it);
    return before - m.size();
}
template <template <typename...> class Map, typename K, typename V>
static int total(const Map<K, V> &m) {
    int sum = 0;
    for (const auto &[k, v] : m) sum += v;
    return sum;
}

class Registry {
    static std::unordered_map<std::string, std::function<int(int)>> &table() {
        static std::unordered_map<std::string, std::function<int(int)>> t;
        return t;
    }
public:
    explicit Registry(const char *name, std::function<int(int)> f) { table().emplace(name, std::move(f)); }
    static int call(const std::string &name, int x) {
        const auto it = table().find(name);
        return it == table().end() ? -1 : it->second(x);
    }
};
static const Registry twice("twice", [](int x) { return 2 * x; });
static const Registry square("square", [](int x) { return x * x; });

struct Node;
struct Graph {
    std::unordered_map<int, std::unique_ptr<Node>> nodes;
    Node &at(int id);
};
struct Node {
    int id;
    std::unordered_set<Node *> next;
    explicit Node(int id) : id(id) {}
};
Node &Graph::at(int id) {
    auto &p = nodes[id];
    if (!p) p = std::make_unique<Node>(id);
    return *p;
}
static int reach(const Node *n, std::unordered_set<const Node *> &seen) {
    if (!seen.insert(n).second) return 0;
    int count = 1;
    for (const Node *m : n->next) count += reach(m, seen);
    return count;
}

struct Counter : std::unordered_map<std::string, int> {
    using std::unordered_map<std::string, int>::unordered_map;
    int top() const {
        return std::max_element(begin(), end(), [](const auto &a, const auto &b) { return a.second < b.second; })->second;
    }
};

int main() {
    std::unordered_set<std::pair<int, std::string>, PairHash> pairs;
    pairs.insert({1, "a"});
    pairs.emplace(1, "a");
    pairs.emplace(2, "a");
    std::printf("%d %d\n", static_cast<int>(pairs.size()), static_cast<int>(pairs.count({2, "a"})));
    std::unordered_set<int, std::size_t (*)(const int &), bool (*)(const int &, const int &)> digits(8, last_digit, same_digit);
    for (int x : {12, 22, 35, 47, 5}) digits.insert(x);
    std::vector<int> v(digits.begin(), digits.end());
    std::sort(v.begin(), v.end());
    for (int x : v) std::printf("%d ", x);
    std::unordered_map<int, int, decltype(&last_digit), decltype(&same_digit)> by_digit(0, &last_digit, &same_digit);
    by_digit[31] = 1;
    std::printf("| %d %d\n", ++by_digit[41], static_cast<int>(by_digit.hash_function()(27)));

    std::unordered_set<Person> people{{"ann", 30}, {"bob", 40}, {"ann", 30}, {"ann", 31}};
    const auto found = people.find(Person("bob", 40));
    std::printf("%d %s\n", static_cast<int>(people.size()), found->name().c_str());

    std::unordered_map<std::string, int> m{{"one", 1}, {"two", 2}, {"three", 3}, {"four", 4}};
    if (auto [it, fresh] = m.insert({"five", 5}); fresh) it->second += 10;
    std::printf("%d ", total(m));
    std::printf("%d ", static_cast<int>(remove_if(m, [](const auto &e) { return e.first.size() == 3; })));
    std::printf("%d %d %d\n", total(m), Registry::call("twice", 21), Registry::call("square", 5) + Registry::call("cube", 5));

    Graph g;
    for (int i = 0; i < 6; ++i) g.at(i).next.insert(&g.at((i + 2) % 6));
    std::unordered_set<const Node *> seen;
    std::printf("%d ", reach(&g.at(0), seen));
    g.at(4).next.insert(&g.at(1));
    seen.clear();
    std::printf("%d %d\n", reach(&g.at(0), seen), static_cast<int>(g.nodes.size()));

    Counter c{{"x", 3}, {"y", 8}};
    ++c["y"];
    const Counter d = c;
    std::printf("%d %d %d\n", d.top(), d == c, static_cast<int>(Counter().size()));

    std::unordered_map<char, std::array<int, 3>> rows{{'a', {1, 2, 3}}};
    rows['b'][1] = 7;
    using std::swap;
    swap(rows['a'], rows['b']);
    std::printf("%d %d %d\n", rows['a'][1], rows['b'][2], rows['a'][0]);
    std::array<std::unordered_map<int, int>, 2> layers;
    layers[1].try_emplace(3, 4);
    swap(layers[0], layers[1]);
    std::printf("%d %d\n", static_cast<int>(layers[0].size()), static_cast<int>(layers[1].size()));
    auto *heap = new std::unordered_multimap<int, std::string>{{1, "x"}, {1, "y"}};
    heap->rehash(40);
    std::printf("%d\n", static_cast<int>(heap->count(1)));
    delete heap;
}
`,
    }),
    tut({
        id: "t_deduce_template_defaults", stage: 12, status: "supported", title: "T240: Deducing a template from a class whose last arguments are defaults",
        code: c`/* Deducing a template from a class whose last template arguments are the defaults. */
#include <cstdio>
#include <list>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

template <typename T, typename U = int, int N = 3>
struct Three {
    T t{};
    U u{};
    static constexpr int n = N;
};
template <typename T, typename U = T *>
struct Depends { T t{}; };
template <typename T>
struct One { T t{}; };

template <template <typename> class C, typename T>
int one(const C<T> &) { return static_cast<int>(sizeof(T)); }
template <template <typename...> class C, typename T>
int any(const C<T> &) { return 10 + static_cast<int>(sizeof(T)); }
template <template <typename, typename> class C, typename K, typename V>
int two(const C<K, V> &) { return 20 + static_cast<int>(sizeof(K) + sizeof(V)); }
template <template <typename...> class M, typename K, typename V>
int total(const M<K, V> &m) {
    int sum = 0;
    for (const auto &e : m) sum += e.second;
    return sum;
}
template <template <typename...> class C, typename... Args>
int all(const C<Args...> &) { return static_cast<int>(sizeof...(Args)); }
template <template <typename> class C, typename From, typename To>
C<To> convert(const C<From> &c, To) {
    C<To> result;
    for (const auto &x : c) result.push_back(static_cast<To>(x));
    return result;
}

template <typename T>
struct Inner { static constexpr int value = 0; };
template <template <typename...> class C, typename T>
struct Inner<C<T>> { static constexpr int value = sizeof(T); };

template <typename T>
int pick(const T &) { return 1; }
template <template <typename> class C, typename T>
int pick(const C<T> &) { return 2; }

int main() {
    const std::vector<short> v{1, 2, 3};
    std::printf("%d %d %d\n", one(v), any(v), two(v) > 20);
    std::printf("%d %d %d\n", one(One<char>()), any(One<double>()), one(Depends<short>()));
    std::printf("%d %d %d\n", one(Three<char>()), any(Depends<double>()), two(Three<char, short>()));
    std::printf("%d %d\n", total(std::map<int, int>{{1, 2}, {3, 4}}), total(std::unordered_map<std::string, int>{{"a", 5}, {"b", 6}}));
    std::printf("%d %d\n", all(v), all(std::map<int, int>()));
    const auto l = convert(std::list<int>{65, 66}, 'c');
    std::printf("%c%c\n", l.front(), l.back());
    std::printf("%d %d\n", pick(v), pick(3));
    std::printf("%d %d %d\n", Inner<One<int>>::value, Inner<std::vector<short>>::value, Inner<int>::value);
}
`,
    }),
    tut({
        id: "t_array_member_construction", stage: 12, status: "supported", title: "T241: Default construction of classes whose members are arrays of objects",
        code: c`/* Aggregates without an initialiser still construct members of class type, in every place they can live. */
#include <array>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

static int alive = 0;
struct Loud {
    int v;
    Loud() : v(7) { ++alive; }
    Loud(const Loud &o) : v(o.v) { ++alive; }
    ~Loud() { --alive; }
};
struct Plain { Loud a; int n; Loud b[2]; };
template <typename T, int N>
struct Box { T items[N]; };
struct Holder { Box<Loud, 2> box; std::array<Loud, 2> arr; };
struct Outer : Plain { std::array<Loud, 1> more; };

static std::array<Loud, 2> global;

int main() {
    std::printf("%d %d\n", global[0].v, global[1].v);
    {
        Plain p;
        std::array<Loud, 3> a;
        Box<Loud, 2> b;
        std::array<std::array<Loud, 2>, 2> aa;
        Holder h;
        Outer o;
        std::printf("%d %d %d %d\n", p.a.v, p.b[1].v, a[2].v, b.items[1].v);
        std::printf("%d %d %d %d %d\n", aa[1][1].v, h.box.items[1].v, h.arr[1].v, o.b[0].v, o.more[0].v);
        std::printf("%d\n", alive);
    }
    std::printf("%d\n", alive);
    {
        auto *p = new std::array<Loud, 2>;
        Plain *q = new Plain[2];
        std::array<Loud, 2> list[2];
        std::vector<std::array<Loud, 2>> v(2);
        const auto u = std::make_unique<Holder>();
        std::printf("%d %d %d %d %d %d\n", (*p)[1].v, q[1].b[0].v, list[1][1].v, v[1][0].v, u->arr[0].v, alive);
        delete p;
        delete[] q;
    }
    std::printf("%d\n", alive);
    std::array<std::string, 2> s;
    std::array<std::vector<int>, 2> t;
    s[1] += "text";
    t[0].push_back(4);
    swap(t[0], t[1]);
    std::swap(s[0], s[1]);
    std::printf("%s %d %d\n", s[0].c_str(), static_cast<int>(t[0].size()), t[1][0]);
}
`,
    }),
    tut({
        id: "t_bitset_members", stage: 12, status: "supported", title: "T242: every member of std::bitset for sizes around a word",
        code: c`/* Every member of std::bitset, for sizes around the borders of a word. */
#include <bitset>
#include <cstdio>
#include <functional>
#include <string>
#include <type_traits>
#include <unordered_set>
#include <utility>

static_assert(std::bitset<10>().size() == 10 && std::bitset<0>().size() == 0, "");
constexpr std::bitset<8> cut(0x1ff);
constexpr std::bitset<70> wide(1ULL << 40 | 1);
static_assert(cut[7] && cut[0] && wide[40] && wide[0] && !wide[41] && !wide[64] && !wide[69], "");
static_assert(sizeof(std::bitset<1>) == 4 && sizeof(std::bitset<32>) == 4 && sizeof(std::bitset<33>) == 8, "");
static_assert(std::is_convertible<unsigned long long, std::bitset<4>>::value, "");
static_assert(!std::is_convertible<std::string, std::bitset<4>>::value && std::is_constructible<std::bitset<4>, std::string>::value, "");
static_assert(std::is_trivially_copyable<std::bitset<100>>::value, "");
static_assert(std::is_same<decltype(std::declval<const std::bitset<4> &>()[0]), bool>::value, "");
constexpr std::bitset<12> mask(0xabc);

template <std::size_t N>
static void show(const char *what, const std::bitset<N> &b) {
    std::printf("%s %s %d%d%d %d\n", what, b.to_string().c_str(), b.any(), b.none(), b.all(), static_cast<int>(b.count()));
}

template <std::size_t N>
static void all_operations() {
    std::printf("--- %d\n", static_cast<int>(N));
    std::bitset<N> a, b;
    show("empty", a);
    unsigned x = 5;
    for (std::size_t i = 0; i < N; ++i) {
        x = x * 1103515245u + 12345u;
        a[i] = (x >> 20 & 1) != 0;
        b.set(i, (x >> 25 & 1) != 0);
    }
    show("a", a);
    show("b", b);
    show("and", a & b);
    show("or", a | b);
    show("xor", a ^ b);
    show("not", ~a);
    for (const std::size_t n : {0, 1, 7, 31, 32, 33, 64, 65, 200}) {
        show("left", a << n);
        show("right", a >> n);
        std::bitset<N> c = a;
        c <<= n;
        c >>= n;
        std::printf("%d %d ", c == a, c != a);
    }
    std::bitset<N> c = a;
    c &= b;
    c |= std::bitset<N>(6);
    c ^= std::bitset<N>(12);
    show("\nchained", c.flip().flip(0).reset(N - 1).set(N / 2));
    show("set", c.set());
    show("reset", c.reset());
    show("text", std::bitset<N>(a.to_string()) ^ a);
    std::printf("%d %d %d\n", std::hash<std::bitset<N>>()(a) == std::hash<std::bitset<N>>()(b), a.test(0), a.test(N - 1));
    std::printf("%lu %llu\n", std::bitset<N>(0x12345678).to_ulong(), std::bitset<N>(0x123456789abcdefULL).to_ullong());
}

int main() {
    all_operations<1>();
    all_operations<8>();
    all_operations<31>();
    all_operations<32>();
    all_operations<33>();
    all_operations<64>();
    all_operations<65>();
    all_operations<100>();
    {
        const std::string s = "xx0110yy";
        std::bitset<8> a(s, 2, 4), b(std::string("abba"), 0, std::string::npos, 'a', 'b');
        std::bitset<4> c("110100101"), d("1101", 2), e("..#", 3, '.', '#'), f(L"101"), g("");
        std::bitset<6> h(std::wstring(L"110"));
        std::printf("%s %s %s %s %s %s %s %s\n", a.to_string().c_str(), b.to_string().c_str(), c.to_string().c_str(),
                    d.to_string().c_str(), e.to_string().c_str(), f.to_string().c_str(), g.to_string().c_str(), h.to_string().c_str());
        std::printf("%s %s %d\n", a.to_string('.').c_str(), a.to_string('.', '#').c_str(), static_cast<int>(a.to_string<wchar_t>().size()));
        const auto w = a.to_string<char, std::char_traits<char>, std::allocator<char>>('n', 'y');
        std::printf("%s %s\n", w.c_str(), mask.to_string().c_str());
    }
    {
        std::bitset<40> b(0xf0f0f0f0f0ULL);
        std::bitset<40>::reference r = b[4], q = b[0];
        std::printf("%d %d %d ", static_cast<bool>(r), ~r, static_cast<bool>(q));
        q = r;
        r = false;
        b[39].flip();
        b[1] = b[2] = b[6];
        b[3] = ~b[1];
        std::printf("%s %d\n", b.to_string().c_str(), static_cast<int>(b.count()));
        std::bitset<0> none, other("");
        std::printf("%d %d %d %d [%s] %d %lu\n", none.any(), none.none(), none.all(), static_cast<int>(none.count()),
                    none.to_string().c_str(), (~none << 3) == other, none.to_ulong());
    }
    {
        std::printf("%u %u %u\n", static_cast<unsigned>(std::hash<std::bitset<20>>()(std::bitset<20>(77))),
                    static_cast<unsigned>(std::hash<std::bitset<50>>()(std::bitset<50>(77ULL << 30))),
                    static_cast<unsigned>(std::hash<std::bitset<90>>()(std::bitset<90>(77ULL << 30) << 20)));
        std::unordered_set<std::bitset<9>> seen{1, 2, 3, 1, 513};
        std::printf("%d\n", static_cast<int>(seen.size()));
    }
}
`,
    }),
    tut({
        id: "t_bitset_programs", stage: 12, status: "supported", title: "T243: programs that use std::bitset",
        code: c`/* Programs that use std::bitset: a sieve, subset sums, n queens, flags, Gray codes and a small set of letters. */
#include <algorithm>
#include <array>
#include <bitset>
#include <cstdio>
#include <string>
#include <vector>

template <std::size_t N>
static std::bitset<N> sieve() {
    std::bitset<N> prime;
    prime.set();
    prime[0] = prime[1] = false;
    for (std::size_t i = 2; i * i < N; ++i) {
        if (!prime[i]) continue;
        for (std::size_t k = i * i; k < N; k += i) prime.reset(k);
    }
    return prime;
}

static int queens(int n, int row, std::bitset<16> &columns, std::bitset<32> &up, std::bitset<32> &down) {
    if (row == n) return 1;
    int found = 0;
    for (int c = 0; c < n; ++c) {
        if (columns[c] || up[row + c] || down[row - c + n]) continue;
        columns[c] = up[row + c] = down[row - c + n] = true;
        found += queens(n, row + 1, columns, up, down);
        columns[c] = up[row + c] = down[row - c + n] = false;
    }
    return found;
}

enum Permission { read, write, run, permissions };
struct File {
    std::string name;
    std::bitset<permissions> allowed;
};

class Letters {
    std::bitset<26> in_;
public:
    explicit Letters(const std::string &text) {
        for (const char c : text) {
            if (c >= 'a' && c <= 'z') in_.set(static_cast<std::size_t>(c - 'a'));
        }
    }
    bool has_all() const { return in_.all(); }
    Letters missing() const { return Letters(~in_); }
    std::string text() const {
        std::string s;
        for (std::size_t i = 0; i < in_.size(); ++i) {
            if (in_[i]) s += static_cast<char>('a' + i);
        }
        return s;
    }
private:
    explicit Letters(const std::bitset<26> &in) : in_(in) {}
};

int main() {
    const auto prime = sieve<20000>();
    std::printf("%d %d %d\n", static_cast<int>(prime.count()), prime.test(19997), prime.test(19999));

    std::bitset<200> sums(1);
    for (const int coin : {7, 13, 29, 41, 64}) sums |= sums << static_cast<std::size_t>(coin);
    std::printf("%d %d %d %d\n", static_cast<int>(sums.count()), sums.test(154), sums.test(100), sums.test(20));

    std::bitset<16> columns;
    std::bitset<32> up, down;
    std::printf("%d %d\n", queens(6, 0, columns, up, down), queens(8, 0, columns, up, down));

    std::vector<File> files{{"a.txt", 0b011}, {"b.exe", 0b101}, {"c.log", 0b001}};
    files[2].allowed.set(write).reset(read);
    for (const File &f : files) {
        std::printf("%s %s%s%s, ", f.name.c_str(), f.allowed[read] ? "r" : "-", f.allowed[write] ? "w" : "-", f.allowed[run] ? "x" : "-");
    }
    std::printf("%d\n", static_cast<int>(std::count_if(files.begin(), files.end(), [](const File &f) { return f.allowed.test(write); })));

    for (unsigned i = 0; i < 8; ++i) {
        const std::bitset<3> b(i);
        std::printf("%s ", (b ^ b >> 1).to_string().c_str());
    }
    std::printf("\n%d %s\n", Letters("the quick brown fox jumps over the lazy dog").has_all(), Letters("hello world").missing().text().c_str());

    std::array<std::bitset<64>, 64> reach{};
    for (std::size_t i = 0; i < 64; ++i) reach[i].set((i * 5 + 3) % 64).set(i / 2);
    for (std::size_t k = 0; k < 64; ++k) {
        for (auto &row : reach) {
            if (row[k]) row |= reach[k];
        }
    }
    int all = 0;
    for (const auto &row : reach) all += static_cast<int>(row.count());
    std::printf("%d %016llx\n", all, reach[9].to_ullong());
}
`,
    }),
    tut({
        id: "t_optional_members", stage: 12, status: "supported", title: "T244: every member of std::optional with a type that reports its copies",
        code: c`/* Every member of std::optional, with a type that reports each construction, assignment and destruction. */
#include <cstdio>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

struct Noisy {
    int id;
    explicit Noisy(int i) : id(i) { std::printf("make%d ", id); }
    Noisy(int a, int b) : id(a * 10 + b) { std::printf("pair%d ", id); }
    Noisy(std::initializer_list<int> list, int extra) : id(extra) {
        for (const int v : list) id += v;
        std::printf("list%d ", id);
    }
    Noisy(const Noisy &o) : id(o.id) { std::printf("copy%d ", id); }
    Noisy(Noisy &&o) noexcept : id(o.id) { o.id = 0; std::printf("move%d ", id); }
    Noisy &operator=(const Noisy &o) { std::printf("%d=copy%d ", id, o.id); id = o.id; return *this; }
    Noisy &operator=(Noisy &&o) noexcept { std::printf("%d=move%d ", id, o.id); id = o.id; o.id = 0; return *this; }
    Noisy &operator=(int i) { std::printf("%d=int%d ", id, i); id = i; return *this; }
    ~Noisy() { std::printf("drop%d ", id); }
    int get() const & { return id; }
    int get() && { return -id; }
};

static void show(const char *what, const std::optional<Noisy> &o) {
    std::printf("[%s %d]\n", what, o ? o->id : -1);
}

static void construction() {
    std::optional<Noisy> none, null(std::nullopt), braces = {};
    std::printf("%d %d %d\n", none.has_value(), null.has_value(), braces.has_value());
    std::optional<Noisy> a(std::in_place, 1), b(std::in_place, 2, 3), c(std::in_place, {1, 2, 3}, 4), d(5);
    show("in place", b);
    std::optional<Noisy> e(a), f(std::move(b)), g(none), h(std::move(null)), i(Noisy(6));
    show("moved from", b);
    const std::optional<int> seven(7);
    std::optional<Noisy> j(seven), k(std::optional<int>(8)), l{std::optional<int>()};
    show("converted", j);
    std::printf("%d %d %d %d\n", g.has_value(), h.has_value(), l.has_value(), k->id);
    const Noisy n(9);
    const std::optional<Noisy> m = n;
    show("const", m);
}

static void assignment() {
    std::optional<Noisy> a, b(1), none;
    a = b;
    show("empty = full", a);
    b = Noisy(2);
    a = b;
    show("full = full", a);
    a = none;
    show("full = empty", a);
    a = none;
    show("empty = empty", a);
    a = std::move(b);
    show("move into empty", a);
    b = std::optional<Noisy>(3);
    a = std::move(b);
    show("move into full", a);
    a = 4;
    show("value into full", a);
    a.reset();
    a.reset();
    a = 5;
    show("value into empty", a);
    a = std::optional<int>(6);
    const std::optional<int> seven(7), no;
    a = seven;
    show("converted", a);
    a = no;
    show("converted empty", a);
    Noisy &r = a.emplace(8, 9);
    std::printf("%d ", &r == &*a);
    a.emplace({1, 1}, 2) = Noisy(12);
    show("emplace", a);
    a = std::nullopt;
    show("nullopt", a);
    a = {};
    a.emplace(3);
    a = a;
    show("self", a);
    a = {};
    show("braces", a);
}

static void access() {
    std::optional<Noisy> a(1);
    const std::optional<Noisy> c(2);
    a->id = 3;
    (*a).id += 1;
    std::printf("%d %d %d %d ", a->id, c->id, (*c).get(), a.value().get());
    std::printf("%d %d %d\n", (*std::move(a)).get(), std::move(a).value().get(), std::optional<Noisy>(5)->id);
    const std::optional<std::string> name("Ada"), none;
    std::printf("%s %s %s ", name.value_or("?").c_str(), none.value_or("?").c_str(), std::optional<std::string>("tmp").value_or("x").c_str());
    std::optional<std::string> text("long enough to be stored on the heap");
    const std::string taken = std::move(text).value_or("none");
    std::printf("%s [%s]\n", taken.c_str(), text->c_str());
    std::optional<std::unique_ptr<int>> p(std::make_unique<int>(7));
    std::unique_ptr<int> q = *std::move(p);
    std::printf("%d %d %d ", *q, p.has_value(), *p == nullptr);
    p = std::move(q);
    std::optional<std::unique_ptr<int>> r = std::move(p);
    std::printf("%d %d\n", **r, p.has_value());
}

static void swapping() {
    std::optional<Noisy> a(1), b(2), none;
    a.swap(b);
    show("both", a);
    a.swap(none);
    show("one", a);
    show("other", none);
    swap(a, none);
    show("back", a);
    std::optional<Noisy> empty;
    std::swap(none, empty);
    show("neither", none);
}

static void making() {
    const auto a = std::make_optional(5);
    auto b = std::make_optional<Noisy>(1, 2);
    auto c = std::make_optional<Noisy>({4, 5}, 6);
    const std::string s = "word";
    auto d = std::make_optional(s);
    std::optional e = 2.5;
    std::optional f = e;
    std::optional g("text");
    std::printf("%d %d %d %s %.1f %.1f %s\n", *a, b->id, c->id, d->c_str(), *e, *f, *g);
}

static void hashing() {
    const std::hash<std::optional<int>> h;
    std::printf("%u %u %d ", static_cast<unsigned>(h(std::nullopt)), static_cast<unsigned>(h(77)),
                std::hash<std::optional<std::string>>()("abc") == std::hash<std::string>()("abc"));
    std::unordered_set<std::optional<int>> seen{1, std::nullopt, 2, 1, std::nullopt};
    std::printf("%d %d\n", static_cast<int>(seen.size()), static_cast<int>(seen.count(std::nullopt)));
}

int main() {
    construction();
    std::printf("\n");
    assignment();
    std::printf("\n");
    access();
    std::printf("\n");
    swapping();
    std::printf("\n");
    making();
    std::printf("\n");
    hashing();
    std::vector<std::optional<Noisy>> v;
    v.reserve(4);
    v.emplace_back(1);
    v.emplace_back();
    v.push_back(v[0]);
    v.erase(v.begin());
    std::printf("| %d %d %d\n", static_cast<int>(v.size()), v[0].has_value(), v[1]->id);
}
`,
    }),
    tut({
        id: "t_optional_types", stage: 12, status: "supported", title: "T245: conversions, comparisons and compile-time use of std::optional",
        code: c`/* What std::optional can be made from, compared with and used for at compile time. */
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>

template <typename T>
using opt = std::optional<T>;

struct Fixed {
    Fixed() = default;
    Fixed(const Fixed &) = delete;
    Fixed &operator=(const Fixed &) = delete;
};
struct CopyOnly {
    CopyOnly(const CopyOnly &) {}
};
struct NoAssign {
    const int v;
};
struct Explicit {
    explicit Explicit(int) {}
};
struct Implicit {
    int v;
    constexpr Implicit(int i) : v(i) {}
};
struct Takes {
    int from;
    Takes(int) : from(1) {}
    Takes(const opt<int> &) : from(2) {}
};

/* What a type can do: copy, move, copy assign, move assign, and which of these are trivial. */
template <typename T>
static void traits(const char *name) {
    std::printf("%s %d%d%d%d %d%d%d%d%d\n", name, std::is_copy_constructible<T>::value, std::is_move_constructible<T>::value,
                std::is_copy_assignable<T>::value, std::is_move_assignable<T>::value, std::is_trivially_copy_constructible<T>::value,
                std::is_trivially_move_constructible<T>::value, std::is_trivially_copy_assignable<T>::value,
                std::is_trivially_move_assignable<T>::value, std::is_trivially_destructible<T>::value);
}

static_assert(std::is_same<opt<const int>::value_type, const int>::value, "");
static_assert(!std::is_default_constructible<std::nullopt_t>::value && std::is_empty<std::nullopt_t>::value, "");
static_assert(sizeof(opt<char>) == 2 && sizeof(opt<int>) == 8 && sizeof(opt<double>) == 16, "");

static_assert(std::is_convertible<int, opt<Implicit>>::value && !std::is_convertible<int, opt<Explicit>>::value, "");
static_assert(std::is_constructible<opt<Explicit>, int>::value && !std::is_constructible<opt<Explicit>, std::string>::value, "");
static_assert(std::is_convertible<opt<int>, opt<long>>::value && !std::is_convertible<opt<int>, opt<Explicit>>::value, "");
static_assert(std::is_constructible<opt<Explicit>, opt<int>>::value && !std::is_constructible<opt<int>, opt<std::string>>::value, "");
static_assert(std::is_assignable<opt<int> &, long>::value && !std::is_assignable<opt<int> &, std::string>::value, "");
static_assert(std::is_assignable<opt<long> &, opt<int>>::value && !std::is_assignable<opt<int> &, opt<std::string>>::value, "");
static_assert(!std::is_convertible<opt<int>, bool>::value && std::is_constructible<bool, opt<int>>::value, "");
static_assert(std::is_same<decltype(*std::declval<opt<int> &>()), int &>::value, "");
static_assert(std::is_same<decltype(*std::declval<const opt<int> &>()), const int &>::value, "");
static_assert(std::is_same<decltype(*std::declval<opt<int>>()), int &&>::value, "");
static_assert(std::is_same<decltype(std::declval<const opt<int>>().value()), const int &&>::value, "");
static_assert(std::is_same<decltype(std::make_optional(std::declval<const int &>())), opt<int>>::value, "");

constexpr opt<int> none, five(5), copied = five;
constexpr opt<Implicit> six = 6;
constexpr opt<int> placed(std::in_place, 7);
static_assert(!none && five && *five == 5 && copied.value() == 5 && six->v == 6 && placed == 7, "");
static_assert(none.value_or(3) == 3 && five.value_or(3) == 5 && std::make_optional(4) == 4, "");
static_assert(none == std::nullopt && five != std::nullopt && none < five && five > 4 && 5 >= five, "");
constexpr int total(opt<int> a, opt<int> b) { return (a ? *a : 0) + b.value_or(100); }
static_assert(total(five, none) == 105 && total({}, 1) == 1, "");

template <typename A, typename B>
static void compare(const A &a, const B &b) {
    std::printf("%d%d%d%d%d%d ", a == b, a != b, a < b, a <= b, a > b, a >= b);
}

int main() {
    traits<opt<int>>("int");
    traits<opt<const int>>("const int");
    traits<opt<std::string>>("string");
    traits<opt<std::unique_ptr<int>>>("unique_ptr");
    traits<opt<Fixed>>("Fixed");
    traits<opt<CopyOnly>>("CopyOnly");
    traits<opt<NoAssign>>("NoAssign");
    traits<opt<opt<int>>>("optional");

    const opt<int> one(1), two(2), empty;
    const opt<long> wide(2);
    compare(one, two);
    compare(two, wide);
    compare(one, empty);
    compare(empty, one);
    compare(empty, empty);
    std::printf("\n");
    compare(one, std::nullopt);
    compare(std::nullopt, one);
    compare(empty, std::nullopt);
    compare(std::nullopt, empty);
    std::printf("\n");
    compare(one, 1);
    compare(2L, one);
    compare(empty, 0);
    compare(0, empty);
    compare(opt<std::string>("b"), "a");
    std::printf("\n");

    const opt<int> source(3);
    opt<Takes> t(source), u;
    u = source;
    std::printf("%d %d ", t->from, u->from);
    opt<bool> flag(source), other = opt<int>();
    std::printf("%d %d %d ", flag.has_value(), *flag, other.has_value());
    opt<opt<int>> nested(empty), outer;
    outer = opt<int>();
    std::printf("%d %d %d\n", nested.has_value(), outer.has_value(), nested->has_value());

    opt<Fixed> fixed;
    fixed.emplace();
    opt<const std::string> word("fixed");
    word.emplace("changed");
    std::printf("%d %s ", fixed.has_value(), word->c_str());
    opt<int> i = 'a';
    i = 2.9;
    *i += 1;
    opt<int *> p = nullptr;
    opt<const char *> s = "text";
    std::printf("%d %d %d %s\n", *i, p.has_value(), *p == nullptr, *s);
    const auto maybe = [](bool yes) { return yes ? opt<std::string>("yes") : std::nullopt; };
    if (auto r = maybe(true); r && r->size() == 3) std::printf("%s ", r->c_str());
    if (!maybe(false)) std::printf("no\n");
}
`,
    }),
    tut({
        id: "t_optional_programs", stage: 12, status: "supported", title: "T246: programs that use std::optional",
        code: c`/* Programs that use std::optional: a parser, a lookup chain, a cache, a tree and a settings record. */
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

/* expression = term { (+|-) term }, term = factor { (*|/) factor }, factor = number | ( expression ) */
class Parser {
    std::string text_;
    std::size_t at_ = 0;

    std::optional<char> take(const char *any) {
        while (at_ < text_.size() && text_[at_] == ' ') ++at_;
        if (at_ == text_.size() || std::string(any).find(text_[at_]) == std::string::npos) return std::nullopt;
        return text_[at_++];
    }
    std::optional<double> factor() {
        if (take("(")) {
            auto inside = expression();
            return take(")") ? inside : std::nullopt;
        }
        std::optional<double> number;
        while (auto digit = take("0123456789")) number = number.value_or(0) * 10 + (*digit - '0');
        return number;
    }
    std::optional<double> term() {
        auto left = factor();
        while (left) {
            const auto op = take("*/");
            if (!op) break;
            const auto right = factor();
            if (!right || (*op == '/' && *right == 0)) return {};
            left = *op == '*' ? *left * *right : *left / *right;
        }
        return left;
    }
    std::optional<double> expression() {
        auto left = term();
        while (left) {
            const auto op = take("+-");
            if (!op) break;
            if (const auto right = term()) *left += *op == '+' ? *right : -*right;
            else return right;
        }
        return left;
    }
public:
    explicit Parser(std::string text) : text_(std::move(text)) {}
    std::optional<double> run() {
        const auto result = expression();
        return at_ == text_.size() ? result : std::nullopt;
    }
};

template <typename Map>
static std::optional<typename Map::mapped_type> find(const Map &m, const typename Map::key_type &key) {
    if (const auto it = m.find(key); it != m.end()) return it->second;
    return std::nullopt;
}

template <typename T, typename F>
static auto then(const std::optional<T> &o, F f) -> decltype(f(*o)) {
    if (o) return f(*o);
    return std::nullopt;
}

struct Settings {
    std::optional<int> width, height;
    std::optional<std::string> title;
    Settings over(const Settings &base) const {
        Settings s = *this;
        if (!s.width) s.width = base.width;
        if (!s.height) s.height = base.height;
        if (!s.title) s.title = base.title;
        return s;
    }
};

struct Node {
    int key;
    std::unique_ptr<Node> left, right;
};
static void insert(std::unique_ptr<Node> &at, int key) {
    if (!at) at.reset(new Node{key, nullptr, nullptr});
    else insert(key < at->key ? at->left : at->right, key);
}
static std::optional<int> smallest_above(const Node *n, int key) {
    std::optional<int> best;
    while (n) {
        if (n->key > key) best = n->key, n = n->left.get();
        else n = n->right.get();
    }
    return best;
}

class Squares {
    std::vector<std::optional<long long>> known_ = std::vector<std::optional<long long>>(10);
    int computed_ = 0;
public:
    long long get(std::size_t i) {
        auto &slot = known_.at(i);
        if (!slot) slot = static_cast<long long>(i) * static_cast<long long>(i), ++computed_;
        return *slot;
    }
    int computed() const { return computed_; }
};

int main() {
    for (const char *text : {"1 + 2 * 3", "(1 + 2) * 3", "10 / 4 - 1", "7 / 0", "2 +", "(3", "", "12 * (3 + 4) x"}) {
        if (const auto v = Parser(text).run()) std::printf("%g ", *v);
        else std::printf("bad ");
    }
    const std::map<std::string, std::string> boss{{"ann", "bob"}, {"bob", "cleo"}, {"cleo", "dan"}};
    const std::map<std::string, int> room{{"cleo", 12}, {"dan", 40}};
    std::printf("\n");
    for (const char *who : {"ann", "bob", "dan"}) {
        const auto r = then(then(find(boss, who), [&](const std::string &b) { return find(boss, b); }),
                            [&](const std::string &b) { return find(room, b); });
        std::printf("%s:%d ", who, r.value_or(-1));
    }
    const Settings base{800, 600, "Untitled"}, user{{}, 720, std::nullopt};
    const Settings s = user.over(base);
    std::printf("\n%dx%d %s\n", *s.width, *s.height, s.title->c_str());

    std::unique_ptr<Node> root;
    for (const int k : {50, 20, 70, 10, 30, 60, 90}) insert(root, k);
    for (const int k : {5, 30, 55, 89, 90}) std::printf("%d ", smallest_above(root.get(), k).value_or(0));

    Squares squares;
    long long sum = 0;
    for (std::size_t i = 0; i < 30; ++i) sum += squares.get(i * i % 10);
    std::printf("\n%lld %d\n", sum, squares.computed());

    std::vector<std::optional<int>> v{3, std::nullopt, 1, {}, 2};
    std::sort(v.begin(), v.end());
    for (const auto &o : v) std::printf("%s ", o ? std::to_string(*o).c_str() : "-");
    std::printf("%d\n", static_cast<int>(std::count(v.begin(), v.end(), std::nullopt)));
}
`,
    }),
    tut({
        id: "t_union_class_members", stage: 12, status: "supported", title: "T247: unions with members that have constructors and destructors",
        code: c`/* Unions with members that have constructors: the program says which member lives, and the compiler adds nothing. */
#include <cstdio>
#include <new>
#include <type_traits>
#include <utility>

struct Loud {
    int id;
    Loud() : id(100) { std::printf("+default "); }
    explicit Loud(int i) : id(i) { std::printf("+%d ", id); }
    Loud(const Loud &o) : id(o.id) { std::printf("copy%d ", id); }
    ~Loud() { std::printf("-%d ", id); }
};
struct NoDefault {
    int v;
    constexpr explicit NoDefault(int i) : v(i) {}
};

struct Slot {
    bool full;
    union {
        char none;
        Loud value;
    };
    Slot() : full(false), none() {}
    explicit Slot(int i) : full(true), value(i) {}
    Slot(const Slot &o) : full(o.full), none() {
        if (full) ::new (static_cast<void *>(&value)) Loud(o.value);
    }
    ~Slot() {
        if (full) value.~Loud();
    }
};

union Named {
    int number;
    Loud loud;
    Named() : number(7) {}
    explicit Named(int i) : loud(i) {}
    ~Named() {}
};
struct Holder {
    Loud before{1};
    Named inside;
    Loud after{3};
};

struct WithDefault {
    union {
        int a;
        int b = 5;
    };
    int c = 6;
};
struct Picks {
    union {
        int a = 1;
        float f;
    };
    Picks() {}
    explicit Picks(float x) : f(x) {}
};

struct Parts {
    struct {
        Loud first;
        int second;
    };
    Loud third{9};
};

struct Plain {
    union {
        int i;
        NoDefault n;
    };
    constexpr Plain() : i(4) {}
    constexpr explicit Plain(int, int) : n(8) {}
};

struct Bare {
    union {
        int i;
        Loud loud;
    };
};
union BareNamed {
    int i;
    Loud loud;
};
struct Trivial {
    union {
        int i;
        double d;
    };
};

int main() {
    {
        Slot empty, full(2), copy(full), other(empty);
        std::printf("| %d %d %d ", empty.full, copy.value.id, other.full);
    }
    std::printf("\n");
    {
        Holder h;
        std::printf("| %d ", h.inside.number);
        Named n(4);
        std::printf("%d ", n.loud.id);
        n.loud.~Loud();
        std::printf("| ");
    }
    std::printf("\n");
    WithDefault w;
    WithDefault *made = new WithDefault();
    std::printf("%d %d %d %d\n", w.b, w.c, made->a, made->c);
    delete made;
    std::printf("%d %.1f\n", Picks().a, Picks(2.5f).f);
    {
        Parts p;
        p.second = 2;
        std::printf("| %d %d %d ", p.first.id, p.second, p.third.id);
    }
    std::printf("\n");
    std::printf("%d %d\n", Plain().i, Plain(0, 0).n.v);
    std::printf("%d%d%d%d%d ", std::is_default_constructible<Bare>::value, std::is_copy_constructible<Bare>::value,
                std::is_move_constructible<Bare>::value, std::is_copy_assignable<Bare>::value, std::is_destructible<Bare>::value);
    std::printf("%d%d%d%d%d ", std::is_default_constructible<BareNamed>::value, std::is_copy_constructible<BareNamed>::value,
                std::is_move_constructible<BareNamed>::value, std::is_copy_assignable<BareNamed>::value, std::is_destructible<BareNamed>::value);
    std::printf("%d%d%d%d%d ", std::is_default_constructible<Named>::value, std::is_copy_constructible<Named>::value,
                std::is_move_constructible<Named>::value, std::is_copy_assignable<Named>::value, std::is_destructible<Named>::value);
    std::printf("%d%d%d%d%d\n", std::is_trivially_default_constructible<Trivial>::value, std::is_trivially_copy_constructible<Trivial>::value,
                std::is_trivially_move_constructible<Trivial>::value, std::is_trivially_copy_assignable<Trivial>::value,
                std::is_trivially_destructible<Trivial>::value);
    Trivial t;
    t.d = 2.5;
    Trivial u = t;
    t = std::move(u);
    std::printf("%.1f\n", t.d);
}
`,
    }),
    tut({
        id: "t_conversion_functions", stage: 12, status: "supported", title: "T248: explicit and constexpr conversion functions",
        code: c`/* Conversion functions: explicit ones give only their own type, and constexpr ones work at compile time. */
#include <cstdio>
#include <type_traits>

struct ToBool {
    bool v;
    constexpr explicit operator bool() const noexcept { return v; }
};
struct ToInt {
    int v;
    constexpr operator int() const { return v; }
};
struct ToRef {
    int v;
    explicit operator int &() { return v; }
};
template <typename T>
struct Box {
    T v;
    constexpr explicit operator bool() const { return v != T(); }
    constexpr operator T() const { return v; }
};
template <typename T>
struct Pointer {
    T *p;
    constexpr explicit operator bool() const { return p != nullptr; }
};

static_assert(std::is_constructible<bool, ToBool>::value && !std::is_constructible<int, ToBool>::value, "");
static_assert(!std::is_constructible<double, ToBool>::value && !std::is_convertible<ToBool, bool>::value, "");
static_assert(std::is_constructible<long, ToInt>::value && std::is_convertible<ToInt, double>::value, "");
static_assert(std::is_constructible<int, ToRef &>::value && !std::is_constructible<long, ToRef &>::value, "");
static_assert(!std::is_convertible<ToRef &, int>::value, "");

constexpr ToBool yes{true}, no{false};
constexpr Pointer<int> none{nullptr};
constexpr Box<int> five{5};
static_assert(yes && !no && (yes ? true : false) && static_cast<bool>(yes), "");
static_assert(!none && (none ? 1 : 2) == 2, "");
static_assert(five + 1 == 6, "");
constexpr int pick(Pointer<const char> p) { return p ? 1 : 2; }
static_assert(pick({"x"}) == 1 && pick({nullptr}) == 2, "");
constexpr int count(Box<int> b) {
    int n = 0;
    for (; static_cast<bool>(b); --b.v) ++n;
    return n;
}
static_assert(count(five) == 5, "");

int main() {
    ToRef r{3};
    static_cast<int &>(r) = 4;
    int i(r);
    int n = 7;
    Pointer<int> p{&n};
    if (p) std::printf("%d %d ", *p.p, i);
    std::printf("%d %.1f\n", pick({nullptr}), 0.5 + ToInt{2});
}
`,
    }),
    tut({
        id: "t_variant_members", stage: 12, status: "supported", title: "T249: every member of std::variant with a type that reports its copies",
        code: c`/* Every member of std::variant with a type that reports its copies. */
#include <cstdio>
#include <initializer_list>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

struct Loud {
    int id;
    explicit Loud(int i) : id(i) { std::printf("+%d ", id); }
    Loud(std::initializer_list<int> l, int more) : id(more) {
        for (int i : l) id += i;
        std::printf("+list%d ", id);
    }
    Loud(const Loud &o) : id(o.id) { std::printf("c%d ", id); }
    Loud(Loud &&o) : id(o.id) { o.id = -o.id; std::printf("m%d ", id); }
    Loud &operator=(const Loud &o) { id = o.id; std::printf("=c%d ", id); return *this; }
    Loud &operator=(Loud &&o) { id = o.id; o.id = -o.id; std::printf("=m%d ", id); return *this; }
    ~Loud() { std::printf("~%d ", id); }
};
struct Quiet {
    Loud inner;
    Quiet(int i) : inner(i) { std::printf("Q "); }
    Quiet &operator=(int i) { inner.id = i; std::printf("Q=%d ", i); return *this; }
};
void swap(Loud &a, Loud &b) { std::printf("swap%d,%d ", a.id, b.id); std::swap(a.id, b.id); }

using V = std::variant<int, Loud, std::string>;

static void show(const char *name, const V &v) {
    std::printf("| %s: %d ", name, (int)v.index());
    if (const int *i = std::get_if<int>(&v)) std::printf("int %d", *i);
    else if (const Loud *l = std::get_if<Loud>(&v)) std::printf("loud %d", l->id);
    else std::printf("text %s", std::get<std::string>(v).c_str());
    std::printf("\n");
}

struct Report {
    int operator()(int &i) const { std::printf("int&%d ", i); return 1; }
    int operator()(const int &i) const { std::printf("const int&%d ", i); return 2; }
    int operator()(int &&i) const { std::printf("int&&%d ", i); return 3; }
    int operator()(Loud &l) const { std::printf("Loud&%d ", l.id); return 4; }
    int operator()(const Loud &l) const { std::printf("const Loud&%d ", l.id); return 5; }
    int operator()(Loud &&l) const { std::printf("Loud&&%d ", l.id); return 6; }
    template <typename T> int operator()(T &&) const { std::printf("other "); return 7; }
};

int main() {
    {
        V a;
        show("default", a);
        V b(std::in_place_index<1>, 5);
        show("in place index", b);
        V c(std::in_place_type<Loud>, {1, 2, 3}, 4);
        show("in place list", c);
        V d(std::in_place_index<2>, 3, 'x');
        show("text", d);
        V e("words");
        show("from chars", e);
        V f(b);
        show("copy", f);
        V g(std::move(b));
        show("move", g);
        show("moved from", b);
        a = g;
        show("copy assign to int", a);
        a = c;
        show("copy assign same", a);
        a = std::move(g);
        show("move assign same", a);
        d = std::move(a);
        show("move assign to text", d);
        d = 12;
        show("assign int", d);
        d = "again";
        show("assign chars", d);
        d = Loud(7);
        show("assign loud", d);
        d = Loud(8);
        show("assign loud again", d);
        std::printf("%d ", d.emplace<Loud>(9).id);
        show("emplace type", d);
        std::printf("%d ", d.emplace<1>({4, 5}, 6).id);
        show("emplace list", d);
        std::printf("%s ", d.emplace<2>("abcdef", 3).c_str());
        show("emplace text", d);
        std::printf("%s ", d.emplace<std::string>({'h', 'i'}).c_str());
        show("emplace letters", d);
        std::printf("%d ", d.emplace<int>());
        show("emplace int", d);
        std::printf("%d %d\n", d.valueless_by_exception(), (int)V().index());
    }
    std::printf("| end\n");
    {
        V a(std::in_place_index<1>, 20), b(std::in_place_index<1>, 21), c(3), d(4);
        a.swap(b);
        show("swap same", a);
        swap(a, c);
        show("swap other", a);
        show("swap other", c);
        std::swap(c, d);
        show("swap back", c);
        a.swap(a);
        c = c;
        show("self", c);
    }
    std::printf("| end\n");
    {
        std::variant<Quiet, int *> q(30);
        q = 31;
        q = nullptr;
        q = 32;
        std::printf("%d ", std::get<0>(q).inner.id);
    }
    std::printf("| end\n");
    {
        V a(std::in_place_index<1>, 40);
        const V b(41);
        V c(42);
        int sum = std::visit(Report(), a);
        sum = sum * 10 + std::visit(Report(), std::as_const(a));
        sum = sum * 10 + std::visit(Report(), std::move(a));
        sum = sum * 10 + std::visit(Report(), b);
        sum = sum * 10 + std::visit(Report(), std::move(b));
        sum = sum * 10 + std::visit(Report(), c);
        sum = sum * 10 + std::visit(Report(), V(43));
        c = "x";
        sum = sum * 10 + std::visit(Report(), c);
        std::printf("%d\n", sum);
        Loud taken(std::get<1>(std::move(a)));
        Loud kept(std::get<Loud>(a));
        std::visit([](auto &x) { if constexpr (std::is_default_constructible<std::decay_t<decltype(x)>>::value) x = {}; }, c);
        show("cleared", c);
    }
    std::printf("| end\n");
    {
        std::vector<V> list;
        list.reserve(4);
        list.emplace_back(std::in_place_index<1>, 50);
        list.push_back(51);
        list.emplace_back("fifty");
        list.insert(list.begin(), V(std::in_place_type<Loud>, 52));
        for (const V &v : list) show("item", v);
        list.erase(list.begin() + 1);
        for (const V &v : list) show("left", v);
    }
    std::printf("| end\n");
    return 0;
}
`,
    }),
    tut({
        id: "t_variant_types", stage: 12, status: "supported", title: "T250: conversions, comparisons and compile-time use of std::variant",
        code: c`/* Types, conversions, comparisons and compile-time use of std::variant. */
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

struct Plain { int a; char b; };
struct NoDefault { constexpr explicit NoDefault(int v) : v(v) {} int v; };
struct NoCopy { NoCopy() = default; NoCopy(NoCopy &&) = default; NoCopy &operator=(NoCopy &&) = default; };
struct NoMove { NoMove() = default; NoMove(NoMove &&) = delete; };
struct NoAssign { const int x = 1; };
struct Dtor { ~Dtor() {} };
struct ToInt { operator int() const { return 9; } };
enum Color { red, green };

template <typename T> constexpr int ops() {
    return std::is_default_constructible<T>::value * 100000 + std::is_copy_constructible<T>::value * 10000 +
           std::is_move_constructible<T>::value * 1000 + std::is_copy_assignable<T>::value * 100 +
           std::is_move_assignable<T>::value * 10 + std::is_swappable<T>::value;
}
template <typename T> constexpr int trivial() {
    return std::is_trivially_destructible<T>::value * 10000 + std::is_trivially_copy_constructible<T>::value * 1000 +
           std::is_trivially_move_constructible<T>::value * 100 + std::is_trivially_copy_assignable<T>::value * 10 +
           std::is_trivially_move_assignable<T>::value;
}
template <typename V> void traits(const char *name) {
    std::printf("%s: %06d %05d size %d\n", name, ops<V>(), trivial<V>(), (int)sizeof(V));
}

/* The alternative that a value of type U picks, or -1. */
template <typename U> U make() { return U(); }
template <> const char *make<const char *>() { return "text"; }
template <typename V, typename U> int picks() {
    if constexpr (std::is_constructible<V, U>::value) return (int)V(make<U>()).index();
    else return -1;
}
template <typename V> void row() {
    std::printf("%d %d %d %d %d %d %d %d %d %d %d %d %d\n", picks<V, bool>(), picks<V, char>(), picks<V, short>(),
                picks<V, int>(), picks<V, unsigned>(), picks<V, long>(), picks<V, long long>(), picks<V, float>(),
                picks<V, double>(), picks<V, const char *>(), picks<V, std::string>(), picks<V, ToInt>(), picks<V, Color>());
}

/* ---------- Compile time ---------- */

using Num = std::variant<int, double, NoDefault>;
constexpr Num one(1), half(0.5), nine(std::in_place_index<2>, 9), zero;
static_assert(one.index() == 0 && half.index() == 1 && nine.index() == 2 && zero.index() == 0, "");
static_assert(std::get<0>(one) == 1 && std::get<double>(half) == 0.5 && std::get<2>(nine).v == 9, "");
static_assert(std::get_if<int>(&half) == nullptr && *std::get_if<1>(&half) == 0.5, "");
static_assert(std::holds_alternative<NoDefault>(nine) && !nine.valueless_by_exception(), "");
struct Twice {
    constexpr double operator()(int i) const { return i * 2; }
    constexpr double operator()(double d) const { return d * 2; }
    constexpr double operator()(const NoDefault &n) const { return n.v * 2; }
};
static_assert(std::visit(Twice(), one) == 2 && std::visit(Twice(), half) == 1 && std::visit(Twice(), nine) == 18, "");
struct Both {
    template <typename A, typename B>
    constexpr int operator()(const A &, const B &) const { return (int)(sizeof(A) * 100 + sizeof(B)); }
};
using Two = std::variant<char, short, double>;
using Pick = std::variant<int, char>;
constexpr Two small('a'), large(2.0);
constexpr Pick letter('b'), number(7);
static_assert(std::visit(Both(), small, letter) == 101 && std::visit(Both(), large, number) == 804, "");
static_assert(std::visit([] { return 5; }) == 5, "");
static_assert(small < large && large > small && small != large && small <= small && !(small >= large) && small == Two('a'), "");
static_assert(std::monostate() == std::monostate() && !(std::monostate() < std::monostate()) && std::monostate() <= std::monostate(), "");

static_assert(std::variant_size<Num>::value == 3 && std::variant_size_v<const Num> == 3 && std::variant_npos == (std::size_t)-1, "");
static_assert(std::is_same<std::variant_alternative_t<1, Num>, double>::value, "");
static_assert(std::is_same<std::variant_alternative_t<1, const Num>, const double>::value, "");
static_assert(std::is_same<std::variant_alternative<0, volatile Num>::type, volatile int>::value, "");
static_assert(std::is_same<decltype(std::get<0>(std::declval<Num &>())), int &>::value, "");
static_assert(std::is_same<decltype(std::get<0>(std::declval<const Num &>())), const int &>::value, "");
static_assert(std::is_same<decltype(std::get<int>(std::declval<Num>())), int &&>::value, "");
static_assert(std::is_same<decltype(std::get<int>(std::declval<const Num>())), const int &&>::value, "");
static_assert(std::is_same<decltype(std::get_if<0>(std::declval<const Num *>())), const int *>::value, "");
static_assert(!std::is_constructible<Num, std::in_place_index_t<3>, int>::value, "");
static_assert(!std::is_constructible<Num, std::in_place_type_t<char>, int>::value, "");
static_assert(!std::is_convertible<std::in_place_index_t<0>, Num>::value, "");
static_assert(!std::is_constructible<std::variant<int, int>, int>::value, "");
static_assert(std::is_constructible<std::variant<int, int>, std::in_place_index_t<1>, int>::value, "");
static_assert(!std::is_constructible<std::variant<int, int>, std::in_place_type_t<int>, int>::value, "");
static_assert(!std::is_assignable<std::variant<int, int> &, int>::value && std::is_assignable<Num &, float>::value, "");
static_assert(!std::is_default_constructible<std::hash<std::variant<int, Plain>>>::value, "");
static_assert(std::is_default_constructible<std::hash<std::variant<int, std::string>>>::value, "");

struct Derived : std::variant<int, std::string> {
    using variant::variant;
};

int main() {
    traits<std::variant<int>>("int");
    traits<std::variant<char, Plain>>("plain");
    traits<std::variant<std::string, int>>("string");
    traits<std::variant<NoDefault, int>>("no default");
    traits<std::variant<int, NoDefault>>("no default second");
    traits<std::variant<int, NoCopy>>("no copy");
    traits<std::variant<int, NoMove>>("no move");
    traits<std::variant<int, NoAssign>>("no assign");
    traits<std::variant<int, Dtor>>("destructor");
    traits<std::variant<std::unique_ptr<int>, long long>>("unique_ptr");
    traits<std::variant<std::monostate>>("monostate");
    traits<std::variant<const int, char>>("const");

    row<std::variant<std::string, bool>>();
    row<std::variant<int, std::string>>();
    row<std::variant<float, long long>>();
    row<std::variant<char, short, int, long long>>();
    row<std::variant<double, int, std::string>>();
    row<std::variant<unsigned, float, std::string>>();
    row<std::variant<bool, int, double>>();
    row<std::variant<std::vector<int>, Color, std::string>>();
    std::printf("%d %d\n", (int)std::variant<std::string, void const *>("abc").index(), (int)std::variant<bool, std::string>("abc").index());

    std::variant<int, std::string> a(3), b("text"), c(4), d("more");
    std::printf("%d%d%d%d%d%d ", a == b, a != b, a < b, a > b, a <= b, a >= b);
    std::printf("%d%d%d%d%d%d ", a == c, a != c, a < c, a > c, a <= c, a >= c);
    std::printf("%d%d%d%d%d%d\n", b == d, b != d, b < d, b > d, b <= d, b >= d);

    std::unordered_set<std::variant<int, std::string, std::monostate>> seen;
    for (int i = 0; i < 6; ++i) {
        seen.insert(i * 37);
        seen.insert(std::string((std::size_t)i, 'q'));
        seen.insert(std::monostate());
    }
    for (const auto &v : seen) {
        std::visit([](const auto &x) {
            using T = std::decay_t<decltype(x)>;
            if constexpr (std::is_same<T, int>::value) std::printf("%d ", x);
            else if constexpr (std::is_same<T, std::string>::value) std::printf("'%s' ", x.c_str());
            else std::printf("none ");
        }, v);
    }
    std::printf("%d\n", (int)seen.size());

    Derived e("derived"), f(12);
    std::printf("%d ", std::visit([](const auto &x) { return (int)sizeof(x); }, e) == (int)sizeof(std::string));
    int n = 5;
    std::variant<int, char> r(n);
    int &same = std::visit([&n](auto &) -> int & { return n; }, r);
    same = 6;
    std::visit([](auto &x, auto &y) { x = 1; (void)y; }, r, a);
    std::printf("%d %d %d %d\n", n, std::get<0>(r), std::get<int>(f), (int)e.index());
    std::visit([](auto &&x, auto &&y, auto &&z) {
        std::printf("%d %d %d\n", (int)sizeof(x), std::is_rvalue_reference<decltype(y)>::value,
                    std::is_const<std::remove_reference_t<decltype(z)>>::value);
    }, r, std::move(r), std::as_const(b));
    std::variant<std::unique_ptr<int>, int> own(std::make_unique<int>(8));
    auto moved = std::move(own);
    std::printf("%d %d\n", *std::get<0>(moved), std::get<0>(own) == nullptr);
    std::printf("%d\n", std::visit(&Plain::a, std::variant<Plain>(Plain{44, 'c'})));
    return 0;
}
`,
    }),
    tut({
        id: "t_variant_programs", stage: 12, status: "supported", title: "T251: programs that use std::variant",
        code: c`/* Programs that use std::variant: a JSON-like value, a state machine and a small stack machine. */
#include <algorithm>
#include <cstdio>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

/* ---------- A value that can hold lists of itself ---------- */

struct Value;
using List = std::vector<Value>;
using Table = std::map<std::string, Value>;
struct Value {
    std::variant<std::monostate, bool, double, std::string, List, Table> data;
    template <typename T> Value(T v) : data(std::move(v)) {}
    Value(const char *s) : data(std::string(s)) {}
    Value(int i) : data((double)i) {}
    Value() = default;
};

static std::string text(const Value &v) {
    struct Writer {
        std::string operator()(std::monostate) const { return "null"; }
        std::string operator()(bool b) const { return b ? "true" : "false"; }
        std::string operator()(double d) const {
            char buf[32];
            std::snprintf(buf, sizeof buf, "%g", d);
            return buf;
        }
        std::string operator()(const std::string &s) const { return '"' + s + '"'; }
        std::string operator()(const List &l) const {
            std::string out = "[";
            for (const Value &v : l) out += (out.size() > 1 ? "," : "") + text(v);
            return out + "]";
        }
        std::string operator()(const Table &t) const {
            std::string out = "{";
            for (const auto &[key, v] : t) out += (out.size() > 1 ? "," : "") + key + ":" + text(v);
            return out + "}";
        }
    };
    return std::visit(Writer(), v.data);
}

static int depth(const Value &v) {
    int most = 0;
    if (auto *l = std::get_if<List>(&v.data)) {
        for (const Value &x : *l) most = std::max(most, depth(x));
        return most + 1;
    }
    if (auto *t = std::get_if<Table>(&v.data)) {
        for (const auto &entry : *t) most = std::max(most, depth(entry.second));
        return most + 1;
    }
    return 0;
}

/* ---------- A door whose states and events are types ---------- */

struct Open {};
struct Closed { int times; };
struct Locked { int code; };
struct Push {};
struct Pull {};
struct Key { int code; };
using State = std::variant<Open, Closed, Locked>;
using Event = std::variant<Push, Pull, Key>;

struct Rules {
    std::optional<State> operator()(Open, Push) const { return Closed{1}; }
    std::optional<State> operator()(Closed, Pull) const { return Open{}; }
    std::optional<State> operator()(Closed, Key k) const { return Locked{k.code}; }
    std::optional<State> operator()(Locked l, Key k) const {
        if (l.code == k.code) return Closed{0};
        return std::nullopt;
    }
    template <typename S, typename E> std::optional<State> operator()(S, E) const { return std::nullopt; }
};

/* ---------- A stack machine ---------- */

struct Number { long long v; };
struct Add {};
struct Mul {};
struct Dup {};
struct JumpIfLess { long long limit; std::size_t to; };
using Op = std::variant<Number, Add, Mul, Dup, JumpIfLess>;

static long long run(const std::vector<Op> &code) {
    std::vector<long long> st;
    auto pop = [&st] { long long v = st.back(); st.pop_back(); return v; };
    for (std::size_t pc = 0; pc < code.size();) {
        pc = std::visit([&](const auto &op) -> std::size_t {
            using T = std::decay_t<decltype(op)>;
            if constexpr (std::is_same_v<T, Number>) st.push_back(op.v);
            else if constexpr (std::is_same_v<T, Dup>) st.push_back(st.back());
            else if constexpr (std::is_same_v<T, JumpIfLess>) return st.back() < op.limit ? op.to : pc + 1;
            else {
                long long b = pop(), a = pop();
                if constexpr (std::is_same_v<T, Add>) st.push_back(a + b);
                else st.push_back(a * b);
            }
            return pc + 1;
        }, code[pc]);
    }
    return st.back();
}

int main() {
    Value v(Table{{"name", "door"}, {"size", 2.5}, {"tags", List{1, "two", true, Value(), List{List{}}}}, {"empty", Table{}}});
    std::printf("%s %d\n", text(v).c_str(), depth(v));
    Value copy = v;
    std::get<Table>(copy.data)["name"] = List{3, 4};
    std::get<List>(std::get<Table>(copy.data)["tags"].data).pop_back();
    std::printf("%s\n%s\n", text(copy).c_str(), text(std::get<Table>(v.data).at("name")).c_str());

    State state = Open{};
    const Event events[] = {Push{}, Key{7}, Pull{}, Key{8}, Key{7}, Pull{}, Pull{}};
    for (const Event &e : events) {
        if (auto next = std::visit(Rules(), state, e)) state = *next;
        else std::printf("no ");
        std::printf("%d ", (int)state.index());
    }
    std::printf("\n");

    std::vector<Op> code{Number{1}, Number{3}, Mul{}, Number{1}, Add{}, JumpIfLess{100000, 1}, Dup{}, Add{}};
    std::printf("%lld\n", run(code));
    long long total = 0;
    for (int i = 0; i < 2000; ++i) {
        std::get<Number>(code[3]).v = i % 7;
        total += run(code);
    }
    std::printf("%lld\n", total);
    return 0;
}
`,
    }),
    tut({
        id: "t_braces_fit", stage: 12, status: "supported", title: "T252: which conversions braces accept",
        code: c`/* Conversions that lose values are not allowed in braces, and templates can ask about them. */
#include <cstdio>
#include <type_traits>
#include <utility>

template <typename T> struct Array { T x[1]; };
template <typename T, typename U, typename = void> struct Fits : std::false_type {};
template <typename T, typename U>
struct Fits<T, U, std::void_t<decltype(Array<T>{{std::declval<U>()}})>> : std::true_type {};
template <typename T, typename U, typename = void> struct Braces : std::false_type {};
template <typename T, typename U>
struct Braces<T, U, std::void_t<decltype(T{std::declval<U>()})>> : std::true_type {};

template <typename T> std::true_type takes(T (&&)[1]);
template <typename T, typename U, typename = void> struct Binds : std::false_type {};
template <typename T, typename U>
struct Binds<T, U, std::void_t<decltype(takes<T>({std::declval<U>()}))>> : std::true_type {};

enum Color { red, green };
enum class Level : char { low };
struct ToInt { operator int() const { return 1; } };
struct ToBool { explicit operator bool() const { return true; } };

template <typename T, typename U> void show() {
    std::printf("%d%d%d ", Fits<T, U>::value, Braces<T, U>::value, Binds<T, U>::value);
}
template <typename T> void row() {
    show<T, bool>(); show<T, char>(); show<T, signed char>(); show<T, unsigned char>(); show<T, short>();
    show<T, unsigned short>(); show<T, int>(); show<T, unsigned>(); show<T, long>(); show<T, unsigned long>();
    show<T, long long>(); show<T, unsigned long long>(); show<T, float>(); show<T, double>();
    show<T, wchar_t>(); show<T, char16_t>(); show<T, char32_t>();
    show<T, Color>(); show<T, Level>(); show<T, ToInt>(); show<T, ToBool>(); show<T, const char *>();
    show<T, std::nullptr_t>();
    std::printf("\n");
}

int main() {
    row<bool>(); row<char>(); row<signed char>(); row<unsigned char>(); row<short>(); row<unsigned short>();
    row<int>(); row<unsigned>(); row<long>(); row<unsigned long>(); row<long long>(); row<unsigned long long>();
    row<float>(); row<double>(); row<wchar_t>(); row<char16_t>(); row<char32_t>(); row<Color>();
    const int small = 5;
    constexpr double half = 0.5;
    char a{small}, b[] = {'x', 65, small + 1};
    float f{half}, g{16777216}, h{1e10};
    unsigned u{7};
    signed char low{-128};
    double d{3};
    bool yes{1}, no{0};
    std::printf("%d %c%c%d %g %g %g %u %d %g %d%d\n", a, b[0], b[1], b[2], f, g, h, u, low, d, yes, no);
}
`,
    }),
    tut({
        id: "t_braces_choice", stage: 12, status: "supported", title: "T253: what a list in braces selects, and static members made on first use",
        code: c`/* Which constructor or function a list in braces selects, and when static members of templates are made. */
#include <cstdio>
#include <initializer_list>
#include <string>
#include <vector>

struct Node {
    std::vector<Node> kids;
    Node() {}
    Node(std::vector<Node> k) : kids(std::move(k)) {}
    int count() const { int n = 1; for (const Node &k : kids) n += k.count(); return n; }
};
struct Text {
    std::string s;
    Text(const char *t) : s(t) {}
    Text(std::initializer_list<Text> l) : s("(") { for (const Text &t : l) s += t.s; s += ")"; }
};
static const char *which(int) { return "int"; }
static const char *which(std::initializer_list<int>) { return "list"; }
static const char *kind(const char *) { return "pointer"; }
static const char *kind(std::initializer_list<char>) { return "list"; }
static const char *kind(const std::string &) { return "string"; }
static Text give(Text t) { return {t}; }

/* ---------- Static members of templates ---------- */

struct Loud {
    int v;
    Loud(int n) : v(n) { std::printf("made %d\n", n); }
};
template <typename T, int N> struct Info {
    static constexpr int twice(int n) { return n * 2 + shift; }
    static constexpr int size = twice(N), next = size + 1;
    static constexpr int shift = 1;
    static constexpr bool small = twice(N) < 10;
    int room[size];
    static inline Loud loud{N};
    static inline Loud never{N + 100};
    static constexpr T bad = T::missing;
    static constexpr const char *names[2] = {"a", "b"};
    static int later;
    enum { third = next + 1 };
};
template <typename T, int N> int Info<T, N>::later = twice(N) + 5;
template <typename T> struct Traits { static const int id = sizeof(T) * 10; };
template <typename T> const int Traits<T>::id;
static_assert(Info<int, 3>::size == 7 && Info<int, 3>::next == 8 && Info<int, 3>::small && !Info<int, 9>::small, "");
static_assert(sizeof(Info<int, 3>) == 28 && Info<int, 3>::third == 9, "");

int main() {
    std::vector<Node> two(2);
    std::printf("%d %d %d\n", Node(two).count(), (int)std::vector<Node>{two}.size(), (int)std::vector<Node>{std::vector<Node>{}}.size());
    std::vector<Node> copy{two}, same(two);
    std::printf("%d %d\n", (int)copy.size(), (int)same.size());
    Text a{"x"}, b{a}, c(a), d = {a, "y"};
    std::printf("%s %s %s %s %s\n", a.s.c_str(), b.s.c_str(), c.s.c_str(), d.s.c_str(), give(a).s.c_str());
    std::printf("%s %s %s %s\n", which(1), which({1}), which({}), which({1, 2}));
    std::printf("%s %s %s\n", kind({}), kind("a"), kind({'a', 'b'}));
    std::string s("abc");
    s = {};
    std::printf("[%s]\n", s.c_str());
    std::vector<std::string> words{std::string("one")}, from{words.begin(), words.end()};
    std::printf("%d %d\n", (int)words.size(), (int)from.size());

    const int *p = &Traits<char>::id;
    std::printf("%d %d %d\n", Info<int, 4>::later, Info<int, 4>::loud.v, *p + Traits<double>::id);
    std::printf("%s%s\n", Info<int, 4>::names[0], Info<int, 5>::names[1]);
}
`,
    }),
    tut({
        id: "t_template_choices", stage: 12, status: "supported", title: "T254: overloads, function tables and unions made from packs",
        code: c`#include <cstdio>
#include <type_traits>
#include <utility>
#include <tuple>
using size = std::size_t;
constexpr size npos = (size)-1;

/* 1: a list of tests in a constexpr function */
template <typename T, typename... U>
constexpr size only() {
    const bool same[] = {std::is_same<T, U>::value...};
    size found = npos;
    for (size i = 0; i < sizeof...(U); ++i) {
        if (same[i] && found != npos) return npos;
        if (same[i]) found = i;
    }
    return found;
}
static_assert(only<int, char, int>() == 1, "1a");
static_assert(only<int, char>() == npos, "1b");
static_assert(only<int, int, int>() == npos, "1c");

/* 2: default argument that needs a function of packs */
template <typename... T>
struct Two {
    template <typename A, typename... Args, size I = only<A, T...>(), std::enable_if_t<I != npos, int> = 0>
    constexpr Two(std::in_place_type_t<A>, Args &&...) : i(I) {}
    size i;
};
static_assert(Two<char, int>(std::in_place_type<int>, 5, 6).i == 1, "2");

/* 3: overloads through using, one for each type */
template <typename T> void listed(T (&&)[1]);
template <typename T, typename U, bool = std::is_arithmetic<T>::value, typename = void>
struct keeps : std::bool_constant<!std::is_arithmetic<T>::value> {};
template <typename T, typename U>
struct keeps<T, U, true, std::void_t<decltype(listed<T>({std::declval<U>()}))>> : std::true_type {};
static_assert(keeps<int, int>::value, "3a");
static_assert(!keeps<int, double>::value, "3b");
static_assert(keeps<long long, int &>::value, "3c");
template <typename U, size I, typename... T> struct picks { static void pick(); };
template <bool, typename U, size I, typename T, typename... Rest> struct pick1 : picks<U, I + 1, Rest...> {};
template <typename U, size I, typename T, typename... Rest>
struct pick1<true, U, I, T, Rest...> : picks<U, I + 1, Rest...> {
    using picks<U, I + 1, Rest...>::pick;
    static std::integral_constant<size, I> pick(T);
};
template <typename U, size I, typename T, typename... Rest>
struct picks<U, I, T, Rest...> : pick1<keeps<T, U>::value, U, I, T, Rest...> {};
static_assert(decltype(picks<int, 0, char, int, double>::pick(std::declval<int>()))::value == 1, "3d");
template <typename... T> struct list {};
template <typename L, typename U, typename = void> struct choice : std::integral_constant<size, npos> {};
template <typename... T, typename U>
struct choice<list<T...>, U, std::void_t<decltype(picks<U, 0, T...>::pick(std::declval<U>()))>>
    : decltype(picks<U, 0, T...>::pick(std::declval<U>())) {};
static_assert(choice<list<char, int, double>, int>::value == 1, "3e");
static_assert(choice<list<char, int, double>, double &&>::value == 2, "3f");
static_assert(choice<list<char, int *>, double &&>::value == npos, "3g");
template <typename U, typename... T>
constexpr size takes() {
    constexpr size at = choice<list<T...>, U>::value;
    if constexpr (at == npos) return at;
    else return at + 10;
}
static_assert(takes<int &&, char, int>() == 11, "3h");

/* 4: a table of functions */
template <typename Sizes, typename F, typename... V> struct calls;
template <size... Size, typename F, typename... V>
struct calls<std::index_sequence<Size...>, F, V...> {
    template <size Cell> static constexpr decltype(auto) call(F f, V... v) { return static_cast<F>(f)(static_cast<V>(v)..., Cell); }
    using result = decltype(call<0>(std::declval<F>(), std::declval<V>()...));
    using function = result (*)(F, V...);
    template <typename Cells> struct table;
    template <size... Cell>
    struct table<std::index_sequence<Cell...>> {
        static constexpr function cells[] = {&calls::template call<Cell>...};
    };
    using all = table<std::make_index_sequence<(Size * ... * 1)>>;
};
struct Sum { constexpr int operator()(const int &a, size n) const { return a + (int)n; } };
static_assert(calls<std::index_sequence<2, 3>, const Sum &, const int &>::all::cells[4](Sum(), 10) == 14, "4a");

/* 5: a delegating constructor and a union in a constant */
struct tag {};
template <typename... T> union U5 {};
template <typename T, typename... R>
union U5<T, R...> {
    char none;
    T head;
    U5<R...> tail;
    constexpr explicit U5(tag) : none() {}
    template <typename... A> constexpr explicit U5(std::in_place_index_t<0>, A &&...a) : head(std::forward<A>(a)...) {}
    template <size I, typename... A> constexpr explicit U5(std::in_place_index_t<I>, A &&...a) : tail(std::in_place_index<I - 1>, std::forward<A>(a)...) {}
};
template <typename... T>
struct S5 {
    U5<T...> values;
    unsigned index;
    constexpr S5() : S5(tag()) {}
    constexpr explicit S5(tag t) : values(t), index(9) {}
    template <size I, typename... A> constexpr explicit S5(std::in_place_index_t<I> at, A &&...a) : values(at, std::forward<A>(a)...), index(I) {}
};
constexpr S5<char, int, double> five(std::in_place_index<1>, 5), none5;
static_assert(five.index == 1 && none5.index == 9, "5a");
static_assert(five.values.tail.head == 5, "5b");
constexpr S5<char, int, double> dbl(std::in_place_index<2>, 0.5);
static_assert(dbl.values.tail.tail.head == 0.5, "5c");

int main() { std::printf("ok\n"); }
`,
    }),
    tut({
        id: "t_static_member_functions", stage: 12, status: "supported", title: "T255: static members set by functions of their own template class",
        code: c`#include <cstdio>
#include <functional>
#include <memory>
#include <tuple>
#include <type_traits>
#include <utility>
using size = std::size_t;
constexpr size npos = (size)-1;
template <typename... T> struct list {};
template <size I, typename... T> struct at { static_assert(I != I, "range"); };
template <typename T, typename... R> struct at<0, T, R...> { using type = T; };
template <size I, typename T, typename... R> struct at<I, T, R...> : at<I - 1, R...> {};

/* 1: a static member whose value comes from a member function */
template <typename L, size I, typename... A> struct builds;
template <typename... T, size I, typename... A>
struct builds<list<T...>, I, A...> {
    static constexpr bool test() {
        if constexpr (I < sizeof...(T)) return std::is_constructible<typename at<I, T...>::type, A...>::value;
        else return false;
    }
    static constexpr bool value = test();
};
static_assert(builds<list<int, char>, 1, int>::value, "1a");
static_assert(!builds<list<int, char>, 2, int>::value, "1b");
static_assert(!builds<list<int, int *>, 1, double>::value, "1c");

/* 2: functions that choose at compile time and call each other */
template <typename U, typename... T>
constexpr size takes() {
    constexpr size where = std::is_same<U, int>::value ? 0 : 1;
    if constexpr (where == npos) return where;
    else if constexpr (sizeof(typename at<where, T...>::type) == 100) return npos;
    else return builds<list<T...>, where, U>::value ? where : npos;
}
template <typename U, typename... T>
constexpr size assigns() {
    constexpr size where = takes<U, T...>();
    if constexpr (where == npos) return where;
    else return std::is_assignable<typename at<where, T...>::type &, U>::value ? where : npos;
}
static_assert(takes<int, int, char>() == 0, "2a");
static_assert(assigns<int, int, char>() == 0, "2b");
static_assert(assigns<double, int, char>() == 1, "2c");

/* 3: the function table with a digit function and two packs */
template <size... Size>
constexpr size digit(size cell, size place) {
    const size sizes[] = {Size...};
    for (size i = sizeof...(Size) - 1; i > place; --i) cell /= sizes[i];
    return cell % sizes[place];
}
struct access {
    template <size I, typename V> static constexpr auto &&at(V &&v) noexcept { return std::get<I>(std::forward<V>(v)); }
};
template <typename Places, typename Sizes, typename F, typename... V> struct calls;
template <size... Place, size... Size, typename F, typename... V>
struct calls<std::index_sequence<Place...>, std::index_sequence<Size...>, F, V...> {
    template <size Cell>
    static constexpr decltype(auto) call(F f, V... v) {
        return static_cast<F>(f)(access::at<digit<Size...>(Cell, Place)>(static_cast<V>(v))...);
    }
    using result = decltype(call<0>(std::declval<F>(), std::declval<V>()...));
    using function = result (*)(F, V...);
    template <typename Cells> struct table;
    template <size... Cell>
    struct table<std::index_sequence<Cell...>> {
        static_assert((std::is_same<result, decltype(call<Cell>(std::declval<F>(), std::declval<V>()...))>::value && ...), "same");
        static constexpr function cells[] = {&calls::template call<Cell>...};
    };
    using all = table<std::make_index_sequence<(Size * ... * 1)>>;
};
struct Add {
    template <typename A, typename B> constexpr int operator()(const A &a, const B &b) const { return (int)a * 10 + (int)b; }
};
template <typename F, typename... V>
constexpr decltype(auto) visit(size cell, F &&f, V &&...v) {
    using c = calls<std::index_sequence_for<V...>, std::index_sequence<std::tuple_size<std::remove_cv_t<std::remove_reference_t<V>>>::value...>, F &&, V &&...>;
    return c::all::cells[cell](std::forward<F>(f), std::forward<V>(v)...);
}
constexpr std::tuple<int, char> t2(1, 2);
constexpr std::tuple<int, char, long> t3(3, 4, 5);
static_assert(visit(0, Add(), t2, t3) == 13, "3a");
static_assert(visit(5, Add(), t2, t3) == 25, "3b");

int main() {
    std::printf("%d\n", visit(4, Add(), t2, t3));
}
`,
    }),
    tut({
        id: "t_template_addresses", stage: 12, status: "supported", title: "T256: addresses of function templates with a deduced result",
        code: c`#include <type_traits>
#include <utility>
template <typename T> struct Box { T v; };
template <int I> struct pick { template <typename V> static constexpr auto &&at(V &&v) noexcept { return v.v; } };
template <typename F, typename... V> struct A {
    template <int N> static constexpr decltype(auto) call(F f, V... v) { return static_cast<F>(f)(static_cast<V>(v)...); }
    template <int N> static constexpr double plain(F f, V... v) { return N; }
    template <int N> static constexpr decltype(auto) mid(F f, V... v) { return static_cast<F>(f)(pick<N>::at(static_cast<V>(v))...); }
};
struct One { constexpr double operator()(double) const { return 1; } constexpr double operator()(const Box<int> &) const { return 1; } };
constexpr double (*a)(One &&, double) = A<One &&, double>::call<0>;
constexpr double (*b)(One &&, const Box<int> &) = A<One &&, const Box<int> &>::plain<0>;
constexpr double (*c)(One &&, const Box<int> &) = A<One &&, const Box<int> &>::call<0>;
constexpr double (*d)(One &&, const Box<int> &) = A<One &&, const Box<int> &>::mid<0>;
using X = A<One &&, const Box<double> &>;
constexpr double (*f)(One &&, const Box<double> &) = X::mid<0>;
constexpr double (*g)(One &&, const Box<double> &) = &X::mid<0>;
static_assert(std::is_same<decltype(X::mid<1>(std::declval<One>(), std::declval<const Box<double> &>())), double>::value, "call");
constexpr double (*h)(One &&, const Box<double> &) = X::mid<1>;

template <typename F> struct H {
    template <int N> static constexpr int call(F f) { return f + N; }
    template <int N> static constexpr decltype(auto) any(F f) { return f + N; }
    using fn = int (*)(F);
    static constexpr fn one = &H::template call<1>;
    static constexpr fn two = &H::template any<2>;
    static constexpr fn list[] = {&H::template call<3>, &H::template any<4>};
    template <int... N> struct In { static constexpr fn list[] = {&H::template call<N>...}; };
    template <int... N> struct In2 { static constexpr fn list[] = {H::template call<N>...}; };
};
using P = int (*)(int);
constexpr P direct = &H<int>::call<5>;
constexpr P direct2[] = {&H<int>::call<5>, H<int>::any<6>};
static_assert(direct(1) == 6 && direct2[1](1) == 7, "0");
static_assert(H<int>::one(1) == 2, "1");
static_assert(H<int>::two(1) == 3, "2");
static_assert(H<int>::list[1](1) == 5, "3");
static_assert(H<int>::In2<1, 2>::list[1](1) == 3, "5");
static_assert(H<int>::In<1, 2>::list[1](1) == 3, "4");
int main() {}
`,
    }),
    tut({
        id: "t_any_members", stage: 12, status: "supported", title: "T257: every member of std::any with a type that reports its copies",
        code: c`/* Every member of std::any with a type that reports its copies. */
#include <any>
#include <cstdio>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

struct Loud {
    int id;
    explicit Loud(int i) : id(i) { std::printf("+%d ", id); }
    Loud(std::initializer_list<int> l, int more) : id(more) {
        for (int i : l) id += i;
        std::printf("+list%d ", id);
    }
    Loud(const Loud &o) : id(o.id) { std::printf("c%d ", id); }
    Loud(Loud &&o) : id(o.id) { o.id = -o.id; std::printf("m%d ", id); }
    ~Loud() { std::printf("~%d ", id); }
};
struct Counted {
    static int alive;
    std::string text;
    Counted(const char *t) : text(t) { ++alive; }
    Counted(const Counted &o) : text(o.text) { ++alive; }
    ~Counted() { --alive; }
};
int Counted::alive = 0;

static void show(const char *name, const std::any &a) {
    std::printf("| %s: %d ", name, a.has_value());
    if (const int *i = std::any_cast<int>(&a)) std::printf("int %d", *i);
    else if (const Loud *l = std::any_cast<Loud>(&a)) std::printf("loud %d", l->id);
    else if (const std::string *s = std::any_cast<std::string>(&a)) std::printf("text %s", s->c_str());
    std::printf("\n");
}

int main() {
    {
        std::any a;
        show("empty", a);
        std::any b(5), c(std::string("words"));
        show("int", b);
        show("text", c);
        Loud loud(1);
        std::any d(loud);
        show("copied", d);
        std::any e(std::move(loud));
        show("moved", e);
        std::any f(std::in_place_type<Loud>, 7);
        show("in place", f);
        std::any g(std::in_place_type<Loud>, {1, 2, 3}, 4);
        show("in place list", g);
        std::any h(f);
        show("copy", h);
        std::any i(std::move(h));
        show("move", i);
        show("moved from", h);
    }
    std::printf("| end\n");
    {
        std::any a(std::in_place_type<Loud>, 10), b(std::in_place_type<Loud>, 20), c(3), none;
        a = b;
        show("copy assigned", a);
        a = std::move(b);
        show("move assigned", a);
        show("source", b);
        b = Loud(30);
        show("value", b);
        const Loud fixed(40);
        b = fixed;
        show("const value", b);
        std::any &same = b;
        b = same;
        show("itself", b);
        b = std::move(same);
        show("moved to itself", b);
        a.swap(c);
        show("swap a", a);
        show("swap c", c);
        swap(a, none);
        show("swap empty a", a);
        show("swap empty none", none);
        c.swap(c);
        show("swap itself", c);
        c = none;
        show("other type", c);
        c = std::any();
        show("assigned empty", c);
    }
    std::printf("| end\n");
    {
        std::any a(1);
        Loud &l = a.emplace<Loud>(50);
        l.id += 5;
        show("emplace", a);
        std::printf("%d ", a.emplace<Loud>({1, 2}, 3).id);
        show("emplace list", a);
        a.emplace<std::string>(3, 'z') += "!";
        show("emplace text", a);
        a.reset();
        show("reset", a);
        a.reset();
        a = std::make_any<Loud>(60);
        show("make", a);
        a = std::make_any<Loud>({4, 5}, 6);
        show("make list", a);
        Loud out = std::any_cast<Loud>(a);
        std::printf("| %d\n", out.id);
        Loud taken = std::any_cast<Loud>(std::move(a));
        std::printf("| %d\n", taken.id);
        show("after taking", a);
        std::any_cast<Loud &>(a).id = 70;
        const Loud &seen = std::any_cast<const Loud &>(a);
        std::printf("| %d %d\n", seen.id, std::any_cast<Loud &>(a).id);
        Loud &&last = std::any_cast<Loud &&>(std::move(a));
        std::printf("| %d\n", last.id);
        show("temporary", std::any(std::in_place_type<Loud>, 80));
    }
    std::printf("| end\n");
    {
        std::vector<std::any> many;
        for (int i = 0; i < 20; ++i) {
            if (i % 2 == 0) many.push_back(Counted("a text that is too long to be kept inside"));
            else many.emplace_back(i);
        }
        std::vector<std::any> more = many;
        std::printf("%d ", Counted::alive);
        many.erase(many.begin(), many.begin() + 10);
        std::printf("%d ", Counted::alive);
        more = std::move(many);
        std::printf("%d ", Counted::alive);
    }
    std::printf("%d\n", Counted::alive);
}
`,
    }),
    tut({
        id: "t_any_types", stage: 12, status: "supported", title: "T258: types, constraints and casts of std::any",
        code: c`/* Types, constraints and casts of std::any. */
#include <any>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>

struct NoCopy { NoCopy() = default; NoCopy(NoCopy &&) = default; };
struct Pair { int a, b; };
struct Explicit { explicit Explicit(const std::any &) {} };
struct Wide { double d[4]; };
struct alignas(16) Aligned { char c; };
template <typename T> struct Tag { int n; };
enum class Color { red, green };

using std::any;
template <typename T, typename... A> constexpr bool makes = std::is_constructible<T, A...>::value;
static_assert(makes<any> && makes<any, any> && makes<any, any &> && makes<any, const any &> && makes<any, const any>, "");
static_assert(makes<any, int> && makes<any, std::string &> && !makes<any, NoCopy> && !makes<any, std::unique_ptr<int>>, "");
static_assert(makes<any, std::in_place_type_t<Pair>> && !makes<any, std::in_place_type_t<int>, int, int>, "");
static_assert(makes<any, std::in_place_type_t<std::string>, int, char> && !makes<any, std::in_place_type_t<NoCopy>>, "");
static_assert(std::is_convertible<int, any>::value && std::is_convertible<const char *, any>::value, "");
static_assert(!std::is_convertible<std::in_place_type_t<int>, any>::value, "");
static_assert(std::is_assignable<any &, int>::value && !std::is_assignable<any &, NoCopy>::value && !std::is_assignable<const any &, int>::value, "");
static_assert(std::is_copy_constructible<any>::value && std::is_move_constructible<any>::value && std::is_swappable<any>::value, "");
static_assert(!std::is_trivially_destructible<any>::value && std::is_class<any>::value && !std::is_polymorphic<any>::value, "");
static_assert(std::is_same<decltype(std::any_cast<int>(std::declval<any &>())), int>::value, "");
static_assert(std::is_same<decltype(std::any_cast<int &>(std::declval<any &>())), int &>::value, "");
static_assert(std::is_same<decltype(std::any_cast<const int &>(std::declval<const any &>())), const int &>::value, "");
static_assert(std::is_same<decltype(std::any_cast<int &&>(std::declval<any>())), int &&>::value, "");
static_assert(std::is_same<decltype(std::any_cast<int>(std::declval<any *>())), int *>::value, "");
static_assert(std::is_same<decltype(std::any_cast<int>(std::declval<const any *>())), const int *>::value, "");
static_assert(std::is_same<decltype(std::any_cast<const int>(std::declval<any *>())), const int *>::value, "");
static_assert(std::is_same<decltype(std::declval<any &>().emplace<const char (&)[3]>("ab")), const char *&>::value, "");
static_assert(std::is_same<decltype(std::declval<any &>() = 5), any &>::value, "");
static_assert(std::is_same<decltype(std::declval<const any &>().has_value()), bool>::value, "");

static int twice(int n) { return n * 2; }
any global;
any ready(12);

template <typename T> void keep(const char *name, T value) {
    any a(value), b(a), c;
    c = std::move(a);
    std::printf("%s %d%d%d ", name, a.has_value(), b.has_value(), c.has_value());
    std::printf("%d%d%d\n", std::any_cast<T>(&b) != nullptr, std::any_cast<const T>(&c) != nullptr, std::any_cast<any>(&b) == nullptr);
}

int main() {
    std::printf("%d %d\n", global.has_value(), std::any_cast<int>(ready));
    keep("char", 'x');
    keep("long long", 5LL);
    keep("double", 2.5);
    keep("pointer", &global);
    keep("wide", Wide{{1, 2, 3, 4}});
    keep("aligned", Aligned{'a'});
    keep("enum", Color::green);
    keep("string", std::string("s"));
    keep("shared", std::make_shared<int>(3));
    keep("function", std::function<int(int)>(twice));

    any a = "text";
    std::printf("%s %d %d\n", std::any_cast<const char *>(a), std::any_cast<char *>(&a) == nullptr, std::any_cast<std::string>(&a) == nullptr);
    a = twice;
    std::printf("%d %d\n", std::any_cast<int (*)(int)>(a)(21), std::any_cast<int(int)>(&a) == nullptr);
    int numbers[3] = {1, 2, 3};
    a = numbers;
    std::printf("%d\n", std::any_cast<int *>(a)[2]);
    a = [n = 4](int x) { return n * x; };
    std::printf("%d\n", a.has_value());
    a = 7;
    std::printf("%d%d%d%d%d\n", std::any_cast<unsigned>(&a) == nullptr, std::any_cast<long>(&a) == nullptr, std::any_cast<const int>(&a) != nullptr,
                std::any_cast<volatile int>(&a) != nullptr, std::any_cast<NoCopy>(&a) == nullptr);
    std::printf("%g %ld\n", (double)std::any_cast<int>(a), (long)std::any_cast<const int>(a));
    a = Tag<int>{1};
    std::printf("%d%d\n", std::any_cast<Tag<int>>(&a) != nullptr, std::any_cast<Tag<long>>(&a) != nullptr);
    any *none = nullptr;
    const any *none2 = nullptr;
    std::printf("%d%d\n", std::any_cast<int>(none) == nullptr, std::any_cast<int>(none2) == nullptr);

    any inner(5), copied(inner), nested(std::in_place_type<any>, inner);
    std::printf("%d %d %d\n", std::any_cast<int>(copied), std::any_cast<any>(&nested) != nullptr, std::any_cast<int>(std::any_cast<any &>(nested)));
    any big = Wide{{1, 2, 3, 4}}, al = Aligned{'q'};
    std::printf("%g %c %d %d\n", std::any_cast<Wide &>(big).d[3], std::any_cast<Aligned>(al).c,
                (int)(reinterpret_cast<std::size_t>(std::any_cast<Aligned>(&al)) % 16), (int)(reinterpret_cast<std::size_t>(std::any_cast<Wide>(&big)) % 8));
    Explicit ex(a);
    (void)ex;
}
`,
    }),
    tut({
        id: "t_any_programs", stage: 12, status: "supported", title: "T259: programs that use std::any",
        code: c`/* Programs that use std::any: settings, a table of handlers and a message queue. */
#include <any>
#include <cstdio>
#include <functional>
#include <map>
#include <queue>
#include <string>
#include <utility>
#include <vector>

/* ---------- Settings of any type, with a default ---------- */

class Settings {
    std::map<std::string, std::any> values_;
public:
    template <typename T> Settings &set(const std::string &name, T &&value) {
        values_[name] = std::forward<T>(value);
        return *this;
    }
    template <typename T> T get(const std::string &name, T other) const {
        auto it = values_.find(name);
        if (it == values_.end()) return other;
        const T *found = std::any_cast<T>(&it->second);
        return found != nullptr ? *found : other;
    }
    std::size_t size() const { return values_.size(); }
};

/* ---------- One handler for each type ---------- */

class Printer {
    std::vector<std::function<bool(const std::any &, std::string &)>> handlers_;
public:
    template <typename T, typename F> void add(F f) {
        handlers_.push_back([f](const std::any &a, std::string &out) {
            const T *v = std::any_cast<T>(&a);
            if (v != nullptr) out += f(*v);
            return v != nullptr;
        });
    }
    std::string text(const std::any &a) const {
        std::string out;
        if (!a.has_value()) return "nothing";
        for (const auto &h : handlers_) if (h(a, out)) return out;
        return "?";
    }
};

/* ---------- Messages with different contents ---------- */

struct Move { int dx, dy; };
struct Say { std::string words; };
struct Message { std::string to; std::any body; };

struct Robot {
    std::string name;
    int x = 0, y = 0;
    std::vector<std::string> said;
    bool take(const std::any &body) {
        if (auto *m = std::any_cast<Move>(&body)) { x += m->dx; y += m->dy; return true; }
        if (auto *s = std::any_cast<Say>(&body)) { said.push_back(s->words); return true; }
        return false;
    }
};

int main() {
    Settings s;
    s.set("width", 80).set("title", std::string("main window")).set("scale", 1.5).set("tags", std::vector<int>{1, 2, 3});
    std::printf("%d %s %g %d\n", s.get("width", 0), s.get<std::string>("title", "none").c_str(), s.get("scale", 1.0),
                (int)s.get("tags", std::vector<int>()).size());
    s.set("width", 100L);
    std::printf("%d %ld %s %d\n", s.get("width", -1), s.get("width", -1L), s.get<std::string>("missing", "default").c_str(), (int)s.size());

    Printer p;
    p.add<int>([](int i) { return std::to_string(i); });
    p.add<std::string>([](const std::string &t) { return "\"" + t + "\""; });
    p.add<std::vector<std::any>>([&p](const std::vector<std::any> &l) {
        std::string out = "[";
        for (std::size_t i = 0; i < l.size(); ++i) out += (i != 0 ? ", " : "") + p.text(l[i]);
        return out + "]";
    });
    std::vector<std::any> inner{std::string("deep"), std::any()};
    std::vector<std::any> list{1, std::string("two"), 3.0, inner};
    std::printf("%s\n", p.text(list).c_str());

    Robot robots[] = {{"ann"}, {"bob"}};
    std::queue<Message> queue;
    queue.push({"ann", Move{2, 3}});
    queue.push({"bob", Say{"a sentence that does not fit into a short string"}});
    queue.push({"ann", Move{-1, 4}});
    queue.push({"ann", 42});
    queue.push({"bob", Say{"bye"}});
    int refused = 0;
    while (!queue.empty()) {
        Message m = std::move(queue.front());
        queue.pop();
        for (Robot &r : robots) if (r.name == m.to && !r.take(m.body)) ++refused;
    }
    std::printf("%d,%d %d %s / %s %d\n", robots[0].x, robots[0].y, (int)robots[1].said.size(), robots[1].said[0].c_str(), robots[1].said[1].c_str(), refused);
}
`,
    }),
    tut({
        id: "t_bind_arguments", stage: 12, status: "supported", title: "T260: how std::bind keeps and passes its arguments",
        code: c`/* How std::bind keeps and passes its arguments, shown by a type that reports its copies. */
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <utility>

struct Loud {
    int id;
    explicit Loud(int i) : id(i) { std::printf("+%d ", id); }
    Loud(const Loud &o) : id(o.id) { std::printf("c%d ", id); }
    Loud(Loud &&o) : id(o.id) { o.id = -o.id; std::printf("m%d ", id); }
    ~Loud() { std::printf("~%d ", id); }
};
struct Which {
    int operator()(Loud &l) { std::printf("&%d ", l.id); return 1; }
    int operator()(const Loud &l) const { std::printf("const &%d ", l.id); return 2; }
    int operator()(Loud &&l) { std::printf("&&%d ", l.id); return 3; }
};
struct Calls {
    int n = 0;
    int operator()() { return ++n; }
    int operator()() const { return -n; }
};
static int by_value(Loud l, int k) { return l.id * k; }
static void bump(int &a, int &b, int by) { a += by; b += by; }
static std::string join(const std::string &a, const std::string &b, char c) { return a + c + b; }
static int count(std::unique_ptr<int> p, int more) { return *p + more; }

int main() {
    using namespace std::placeholders;
    {
        Loud a(1);
        auto copy = std::bind(Which(), a);
        std::printf("= %d\n", copy());
        auto moved = std::bind(Which(), std::move(a));
        std::printf("= %d\n", moved());
        const auto fixed = moved;
        std::printf("= %d\n", fixed());
        auto pass = std::bind(Which(), _1);
        Loud b(2);
        std::printf("= %d\n", pass(b));
        std::printf("= %d\n", pass(std::move(b)));
        std::printf("= %d\n", pass(Loud(3)));
        const Loud c(4);
        std::printf("= %d\n", pass(c));
        auto linked = std::bind(Which(), std::ref(b));
        auto seen = std::bind(Which(), std::cref(b));
        std::printf("= %d %d\n", linked(), seen());
        std::printf("= %d\n", std::bind(by_value, _1, _2)(b, 10));
        std::printf("= %d\n", std::bind(by_value, b, 5)());
    }
    std::printf("| end\n");

    Calls start;
    auto own = std::bind(start);
    auto shared = std::bind(std::ref(start));
    own();
    own();
    shared();
    const auto still = own;
    std::printf("%d %d %d %d\n", own(), shared(), start.n, still());

    int x = 0, y = 0;
    auto both = std::bind(bump, std::ref(x), y, _1);
    both(3);
    both(4);
    auto same = std::bind(bump, _1, _1, 5);
    same(y);
    std::printf("%d %d\n", x, y);

    auto swapped = std::bind(join, _2, _1, '-');
    std::printf("%s %s\n", swapped("a", "b").c_str(), swapped(std::string("left"), "right").c_str());
    auto extra = std::bind(join, _3, _1, '+');
    std::printf("%s\n", extra("one", 2, "three", 4.0).c_str());
    auto take = std::bind(count, _1, 2);
    std::printf("%d\n", take(std::make_unique<int>(40)));
    auto ten = std::bind([](auto... v) { return (v + ...); }, _10, _9, _8, _7, _6, _5, _4, _3, _2, _1);
    std::printf("%d\n", ten(1, 2, 3, 4, 5, 6, 7, 8, 9, 10));
}
`,
    }),
    tut({
        id: "t_bind_types", stage: 12, status: "supported", title: "T261: types, traits and nesting of std::bind",
        code: c`/* Types, traits and nesting of std::bind. */
#include <cstdio>
#include <functional>
#include <string>
#include <type_traits>
#include <utility>

using namespace std::placeholders;

static int sub(int a, int b) { return a - b; }
static double half(double d) { return d / 2; }
static int &pick(int *v, int i) { return v[i]; }
struct Point {
    int x, y;
    int sum() const { return x + y; }
    int add(int n) { return x += n; }
    int only() && { return 9; }
};
struct Mutable { int operator()(int a) { return a; } };
struct Fixed { long operator()(int a) const { return a * 3L; } };
struct Mine {};
template <> struct std::is_placeholder<Mine> : std::integral_constant<int, 2> {};

template <typename F, typename... A> constexpr bool can = std::is_invocable<F, A...>::value;
template <typename T, typename U> constexpr bool same = std::is_same<T, U>::value;

static_assert(std::is_placeholder<decltype(_1)>::value == 1 && std::is_placeholder<decltype(_10)>::value == 10, "");
static_assert(std::is_placeholder_v<std::decay_t<decltype(_3)>> == 3 && std::is_placeholder_v<int> == 0, "");
using Sub = decltype(std::bind(sub, _1, 1));
static_assert(std::is_bind_expression<Sub>::value && std::is_bind_expression_v<const Sub> && !std::is_bind_expression_v<int>, "");
static_assert(!std::is_bind_expression_v<decltype(std::mem_fn(&Point::sum))>, "");
static_assert(can<Sub, int> && can<const Sub &, int> && can<Sub &, int, double> && !can<Sub> && !can<Sub, std::string>, "");
static_assert(same<std::invoke_result_t<Sub, int>, int>, "");
static_assert(same<std::invoke_result_t<decltype(std::bind(pick, _1, 0)), int *>, int &>, "");
static_assert(can<decltype(std::bind(Mutable(), 1)) &> && !can<const decltype(std::bind(Mutable(), 1)) &>, "");
static_assert(!can<decltype(std::bind(sub, std::bind(half, _2), 1)), int> && can<decltype(std::bind(sub, std::bind(half, _2), 1)), int, int>, "");
static_assert(same<decltype(std::bind<long>(sub, 1, 2)()), long> && same<decltype(std::bind<void>(sub, 1, 2)()), void>, "");
static_assert(same<decltype(std::bind<double>(sub, 1, 2))::result_type, double>, "");
static_assert(!can<decltype(std::bind<std::string>(half, _1)), double>, "");
static_assert(std::is_copy_constructible<Sub>::value && std::is_move_constructible<Sub>::value && !std::is_default_constructible<Mutable &>::value, "");

int main() {
    std::printf("%d %d\n", std::bind(sub, _1, _2)(5, 3), std::bind(&sub, _2, _1)(5, 3));
    Point p{3, 4};
    std::printf("%d %d %d\n", std::bind(&Point::sum, _1)(p), std::bind(&Point::sum, _1)(&p), std::bind(&Point::sum, p)());
    auto grow = std::bind(&Point::add, &p, _1);
    grow(10);
    auto grow_copy = std::bind(&Point::add, p, 5);
    std::printf("%d %d %d\n", grow_copy(), grow_copy(), p.x);
    auto grow_ref = std::bind(&Point::add, std::ref(p), 5);
    grow_ref();
    std::printf("%d\n", p.x);
    std::bind(&Point::y, _1)(p) = 50;
    auto field = std::bind(&Point::y, &p);
    field() += 1;
    std::printf("%d %d\n", p.y, std::bind(&Point::only, _1)(Point{0, 0}));

    int v[] = {1, 2, 3};
    auto at = std::bind(pick, v, _1);
    at(1) = 20;
    std::printf("%d\n", v[1]);

    auto inner = std::bind(sub, _2, _1);
    auto outer = std::bind(sub, inner, std::bind(sub, _1, 1));
    std::printf("%d\n", outer(3, 10));
    auto deep = std::bind(sub, std::bind(sub, std::bind(sub, _1, 1), 1), std::bind(half, _2));
    std::printf("%d\n", deep(10, 8.0));
    std::function<int(int)> kept = std::bind(sub, _1, 1);
    auto not_nested = std::bind(sub, std::bind(kept, _1), 1);
    std::printf("%d %d\n", kept(5), not_nested(5));

    std::printf("%d\n", std::bind(sub, Mine(), 1)(100, 8));
    std::printf("%ld %g\n", std::bind(Fixed(), _1)(5), std::bind<double>(sub, 7, _1)(2));
    std::bind<void>(&Point::add, &p, 1)();
    std::printf("%d\n", p.x);
    const auto fixed = std::bind(Fixed(), 2);
    std::printf("%ld\n", fixed());
    auto from = std::bind(sub, _1, 1), to = std::bind(sub, _1, 1);
    auto moved = std::move(from);
    std::printf("%d %d\n", to(1), moved(2));
}
`,
    }),
    tut({
        id: "t_bind_programs", stage: 12, status: "supported", title: "T262: programs that use std::bind",
        code: c`/* Programs that use std::bind: buttons, a list of tasks and searches with bound conditions. */
#include <algorithm>
#include <cstdio>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <numeric>
#include <string>
#include <vector>

using namespace std::placeholders;

class Button {
    std::vector<std::function<void(const std::string &, int)>> actions_;
    std::string name_;
public:
    explicit Button(std::string name) : name_(std::move(name)) {}
    template <typename F> void on_click(F f) { actions_.push_back(f); }
    void click(int times) const { for (const auto &a : actions_) a(name_, times); }
};
struct Log {
    std::vector<std::string> lines;
    void note(const std::string &prefix, const std::string &who, int n) { lines.push_back(prefix + who + "*" + std::to_string(n)); }
    void total(int n) { sum += n; }
    int sum = 0;
};

struct Account {
    std::string owner;
    int money;
    bool richer(int than) const { return money > than; }
    void pay(int n) { money -= n; }
};

static int clamp(int low, int high, int v) { return v < low ? low : v > high ? high : v; }
static bool between(int low, int high, int v) { return low <= v && v < high; }

int main() {
    Log log;
    Button ok("ok"), cancel("cancel");
    ok.on_click(std::bind(&Log::note, &log, "first ", _1, _2));
    ok.on_click(std::bind(&Log::total, &log, _2));
    cancel.on_click(std::bind(&Log::note, std::ref(log), "second ", _1, _2));
    cancel.on_click(std::bind(&Log::total, &log, std::bind(std::multiplies<int>(), _2, 100)));
    ok.click(1);
    cancel.click(2);
    ok.click(3);
    for (const std::string &l : log.lines) std::printf("%s; ", l.c_str());
    std::printf("%d\n", log.sum);

    std::vector<int> v(12);
    std::iota(v.begin(), v.end(), -3);
    std::vector<int> out;
    std::transform(v.begin(), v.end(), std::back_inserter(out), std::bind(clamp, 0, 5, _1));
    for (int i : out) std::printf("%d ", i);
    std::printf("| %d", (int)std::count_if(v.begin(), v.end(), std::bind(between, 2, 6, _1)));
    std::printf(" %d", (int)std::count_if(v.begin(), v.end(), std::bind(std::logical_and<bool>(),
        std::bind(std::greater<int>(), _1, 0), std::bind(std::less<int>(), _1, 5))));
    v.erase(std::remove_if(v.begin(), v.end(), std::not_fn(std::bind(between, 0, 3, _1))), v.end());
    std::printf(" %d\n", (int)v.size());

    std::vector<Account> all{{"ann", 50}, {"bob", 500}, {"cy", 120}};
    std::printf("%s ", std::find_if(all.begin(), all.end(), std::bind(&Account::richer, _1, 100))->owner.c_str());
    std::for_each(all.begin(), all.end(), std::bind(&Account::pay, _1, 20));
    std::sort(all.begin(), all.end(), std::bind(std::less<int>(), std::bind(&Account::money, _1), std::bind(&Account::money, _2)));
    for (const Account &a : all) std::printf("%s %d ", a.owner.c_str(), a.money);
    std::printf("\n");

    std::map<std::string, std::function<double(double, double)>> ops;
    ops["add"] = std::bind(std::plus<>(), _1, _2);
    ops["from"] = std::bind(std::minus<>(), _2, _1);
    ops["double"] = std::bind(std::multiplies<>(), _1, 2);
    for (const auto &[name, op] : ops) std::printf("%s %g ", name.c_str(), op(3, 10));
    std::printf("\n");

    auto owner = std::make_shared<Account>(Account{"dee", 5});
    std::function<void()> later = std::bind(&Account::pay, owner, 2);
    std::printf("%ld ", owner.use_count());
    later();
    later = nullptr;
    std::printf("%ld %d\n", owner.use_count(), owner->money);
}
`,
    }),
    tut({
        id: "t_enum_constants", stage: 12, status: "supported", title: "T263: enum constants as template arguments and case labels",
        code: c`/* Constants of enum type as template arguments, case labels and conditions. */
#include <cstdio>
#include <type_traits>

enum class Shape : unsigned char { dot, line, box };
enum Size { small = 3, large = 7 };

template <typename T> inline constexpr Shape shape_of = sizeof(T) == 1 ? Shape::dot : sizeof(T) == 4 ? Shape::line : Shape::box;
template <typename T> inline constexpr Size size_of = sizeof(T) > 4 ? large : small;
constexpr Shape best = Shape::box;
const Size usual = large;
constexpr Shape turn(Shape s) { return s == Shape::dot ? Shape::line : Shape::dot; }
constexpr Shape turned = turn(best);

template <Shape S> struct Draw { static const char *name() { return "dot"; } };
template <> struct Draw<Shape::line> { static const char *name() { return "line"; } };
template <> struct Draw<Shape::box> { static const char *name() { return "box"; } };
template <typename T> using draw_for = Draw<shape_of<std::remove_cv_t<T>>>;
template <Shape S, typename T, typename = void> struct Pick {};
template <typename T> struct Pick<Shape::line, T> { using type = T *; };
template <typename T> struct Pick<Shape::box, T, std::enable_if_t<(sizeof(T) > 4)>> { using type = T &; };
template <typename T> using pick_t = typename Pick<shape_of<T>, T>::type;
template <Size N> struct Room { int v[N]; };
struct Holder {
    static constexpr Shape kind = Shape::line;
    static constexpr Size room = small;
};

static_assert(std::is_same<pick_t<int>, int *>::value && std::is_same<pick_t<double>, double &>::value, "");
static_assert(std::is_same<Draw<turned>, Draw<Shape::dot>>::value && !std::is_same<Draw<best>, Draw<turned>>::value, "");
static_assert(sizeof(Room<usual>) == 28 && sizeof(Room<Holder::room>) == 12 && sizeof(Room<size_of<double>>) == 28, "");

static int code(Shape s) {
    switch (s) {
    case turned: return 1;
    case Holder::kind: return 2;
    case best: return 3;
    }
    return 0;
}

int main() {
    std::printf("%s %s %s\n", draw_for<const char>::name(), draw_for<int>::name(), draw_for<double>::name());
    std::printf("%s %s\n", Draw<best>::name(), Draw<Holder::kind>::name());
    std::printf("%d %d %d\n", code(Shape::dot), code(Shape::line), code(Shape::box));
    int numbers[size_of<char>] = {1, 2, 3};
    std::printf("%d %d\n", (int)(sizeof(numbers) / sizeof(int)), numbers[2]);
    if constexpr (shape_of<int> == Shape::line) std::printf("line\n");
}
`,
    }),

    tut({
        id: "cpp_constexpr_limits",
        stage: 15,
        status: "supported",
        title: "T352: long and deep constant evaluations",
        code: c`#include <cstdio>

struct Matrix { unsigned v[8][8]; };
struct Buffer { char text[50000]; };

constexpr Matrix times(const Matrix &a, const Matrix &b) {
    Matrix r{};
    for (int i = 0; i < 8; ++i)
        for (int j = 0; j < 8; ++j)
            for (int k = 0; k < 8; ++k) r.v[i][j] += a.v[i][k] * b.v[k][j];
    return r;
}
constexpr Matrix power(Matrix m, int n) {
    Matrix r{};
    for (int i = 0; i < 8; ++i) r.v[i][i] = 1;
    while (n > 0) {
        if (n & 1) r = times(r, m);
        m = times(m, m);
        n /= 2;
    }
    return r;
}
constexpr Matrix start() {
    Matrix m{};
    for (int i = 0; i < 64; ++i) m.v[i / 8][i % 8] = i * 7 % 11;
    return m;
}
constexpr int depth(int n) { return n == 0 ? 0 : 1 + depth(n - 1); }
constexpr int primes(int limit) {
    int count = 0;
    for (int n = 2; n < limit; ++n) {
        bool is_prime = true;
        for (int d = 2; d * d <= n; ++d) {
            if (n % d == 0) { is_prime = false; break; }
        }
        count += is_prime;
    }
    return count;
}
constexpr int last_of(char c, int at) {
    Buffer b{};
    b.text[at] = c;
    int i = 49999;
    do {
        const char &now = b.text[i];
        if (now == c) return i;
    } while (i-- > 49990);
    return -1;
}
constexpr int many_buffers() {
    int sum = 0;
    for (int i = 0; i < 2000; ++i) sum += last_of('x', 49995 + i % 5);
    return sum;
}

constexpr Matrix big = power(start(), 1000);
constexpr int deep = depth(500);
constexpr int found = primes(10000);
constexpr int buffers = many_buffers();
static_assert(deep == 500 && found == 1229, "");

int main() {
    volatile int limit = 1000;
    std::printf("%u %u %u\n", big.v[0][0], big.v[3][4], big.v[7][7]);
    std::printf("%d %d %d %d\n", deep, found, buffers, primes(limit));
    Matrix again = power(start(), limit);
    std::printf("%d\n", again.v[5][6] == big.v[5][6]);
}
`,
    }),
    tut({
        id: "t353_many_exit_functions",
        stage: 16,
        status: "supported",
        title: "T353: many objects are destroyed at exit, in the right order",
        code: c`
#include <cstdio>
#include <cstdlib>
struct Loud {
    int id;
    Loud(int i) : id(i) {}
    ~Loud() { std::printf("%d ", id); }
};
template <int N> struct Chain {
    static void make() { static Loud object(N); Chain<N - 1>::make(); }
};
template <> struct Chain<0> { static void make() {} };

Loud first(1000), second(1001);
void late() { std::printf("late "); }
void plain() { std::printf("plain "); std::atexit(late); static Loud last(3000); }
void line() { std::printf("\n"); }

int main() {
    std::printf("%d ", std::atexit(line));
    Chain<40>::make();
    std::printf("%d ", std::atexit(plain));
    static Loud after(2000);
    int ok = 0;
    for (int i = 0; i < 100; ++i) ok += ::atexit(line) == 0;
    std::printf("%d\n", ok);
}
`,
    }),
    tut({
        id: "t354_thread_local",
        stage: 16,
        status: "supported",
        title: "T354: thread_local variables",
        code: c`
#include <array>
#include <cstdio>

int start() { return 20; }
thread_local int counter = 5;
static thread_local std::array<int, 3> values = {start(), 2, 3};
extern thread_local int later;
thread_local int later = 7;
namespace deep { inline thread_local const double half = 0.5; }

struct Noisy {
    int id;
    Noisy(int i) : id(i) { std::printf("made %d\n", i); }
    static thread_local int alive;
    thread_local static int seen;
};
thread_local int Noisy::alive = 3;
thread_local int Noisy::seen = 4;

int next() {
    thread_local int value = 10;
    static thread_local Noisy noisy(value);
    thread_local auto step = 2;
    return value += step;
}
template <class T> T &store() {
    thread_local T value{};
    return value;
}

int main() {
    std::printf("%d %d %d\n", ++counter, later, next());
    std::printf("%d %d\n", next(), next() + 0);
    values[1] += 5;
    store<int>() += 4;
    store<long>() += 5;
    store<int>() += 4;
    std::printf("%d %d %d %ld %.1f %d %d\n", values[0], values[1], store<int>(), store<long>(), deep::half, Noisy::alive, Noisy::seen);
    for (int i = 0; i < 3; ++i) { thread_local int total; total += i; std::printf("%d ", total); }
    std::printf("\n");
}
`,
    }),
];
