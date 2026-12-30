// C++ programs for the mistakes that the public GCC and libc++ test suites found; each must print the same as with Clang.
const c = String.raw;
const AREA = "C++ tutorial (T series)";
const tut = (o) => ({ lang: "cpp", area: AREA, stage: 15, status: "supported", ...o });

export const CPP_SUITES = [
    tut({
        id: "t_initializer_list_statics",
        title: "T355: std::initializer_list objects that live as long as the program",
        code: c`#include <cstdio>
#include <initializer_list>
#include <string>

int seven() { return 7; }
static std::initializer_list<int> plain = {1, 2, 3};
static constexpr std::initializer_list<int> fixed = {4, 5, 6};
static std::initializer_list<int> computed = {seven(), 8, 9};
static std::initializer_list<std::string> words = {"one", "two"};
static std::initializer_list<std::initializer_list<int>> nested = {{42, 2}, {3, 4, 5}};
struct Holder { std::initializer_list<int> values; int n; };
static Holder holder = {{10, 11}, 2};

int join(std::initializer_list<int> l) {
    int s = 0;
    for (int x : l) s = s * 100 + x;
    return s;
}
int local() {
    static std::initializer_list<int> kept = {seven(), 1};
    return join(kept);
}
void overwrite_stack() {
    volatile char big[2000];
    for (int i = 0; i < 2000; ++i) big[i] = 99;
}

int main() {
    overwrite_stack();
    local();
    overwrite_stack();
    std::printf("%d %d %d %d %d\n", join(plain), join(fixed), join(computed), join(holder.values), local());
    for (auto &s : words) std::printf("%s\n", s.c_str());
    for (auto &l : nested) std::printf("%d\n", join(l));
}
`,
    }),
    tut({
        id: "t_virtual_conversions",
        title: "T356: virtual conversion functions, lifetime extension by a member, and member pointers to templates",
        code: c`#include <cstdio>

struct Base { virtual operator int() { return 0; } };
typedef int Number;
struct ByAlias : Base { operator Number() { return 1; } };
struct ByName : Base { operator int() { return 2; } };
int cast(Base *b) { return int(*b); }
int implicit(Base *b) { return *b; }
int named(Base *b) { return b->operator int(); }

int dead;
struct Part { int i = 5; ~Part() { ++dead; } };

struct Item { void tell(int a) { std::printf("a=%d\n", a); } };
struct Caller {
    Item item;
    template <typename F, typename T> void on_item(F f, int a) { (item.*f)(a); }
    template <typename T> void show(T a) { std::printf("show %d\n", (int)a); }
};
template <class M, class A, class B> void forward(Caller *obj, M m, A a, B b) { (obj->*m)(a, b); }

int main() {
    ByAlias x;
    ByName y;
    std::printf("%d %d %d %d %d\n", cast(&x), implicit(&x), named(&x), cast(&y), (int)x);
    {
        const int &r = Part().i;
        std::printf("%d %d\n", r, dead);
        int &&moved = Part().i;
        std::printf("%d %d\n", moved, dead);
    }
    std::printf("%d\n", dead);
    typedef void (Item::*ItemCall)(int);
    Caller t;
    void (Caller::*show)(int) = &Caller::show<int>;
    (t.*show)(3);
    void (Caller::*call)(ItemCall, int) = &Caller::on_item<ItemCall, int>;
    (t.*call)(&Item::tell, 2);
    forward(&t, call, &Item::tell, 1);
}
`,
    }),
    tut({
        id: "t_assignment_from_derived",
        title: "T357: assignment operators that take a derived class or another type leave the copy assignment alone",
        code: c`#include <cstdio>

struct Leaf;
struct Root { virtual Leaf &operator=(const Leaf &); virtual int id() { return 1; } };
struct Leaf : Root {
    Leaf(int i) : i(i) {}
    int i;
    int id() { return 2; }
};
Leaf &Root::operator=(const Leaf &) { return static_cast<Leaf &>(*this); }

struct Second;
struct First { int k = 1; Second &operator=(const Second &); };
struct Second : First { Second(int i) : i(i) {} int i; };
Second &First::operator=(const Second &) { std::printf("first = second\n"); return static_cast<Second &>(*this); }

struct Long {
    int v;
    Long(int v) : v(v) {}
    Long &operator=(long x) { v = 1000 + x; return *this; }
    operator long() const { return v; }
};

int main() {
    Leaf a(123), b(7);
    Root &r = a;
    r = b;
    std::printf("%d %d\n", a.i, r.id());
    a = b;
    std::printf("%d\n", a.i);

    First f, g;
    g.k = 5;
    f = g;
    std::printf("%d\n", f.k);
    Second s(123), t(7);
    t.k = 9;
    s = t;
    std::printf("%d %d\n", s.i, s.k);
    f = s;
    std::printf("%d\n", f.k);

    Long l(1), m(2);
    l = m;
    std::printf("%d\n", l.v);
    l = 5L;
    std::printf("%d\n", l.v);
}
`,
    }),
    tut({
        id: "t_const_base_ranking",
        title: "T358: overloads on a base class prefer the one that does not add const",
        code: c`#include <cstdio>

struct B { int v; };
struct D : B {};
template <typename T> struct TB { T v; };
struct TD : TB<int> {};

const char *f(B &) { return "plain"; }
const char *f(const B &) { return "const"; }
const char *r(B &&) { return "plain"; }
const char *r(const B &&) { return "const"; }
template <typename T> const char *g(TB<T> &) { return "plain"; }
template <typename T> const char *g(const TB<T> &) { return "const"; }
template <typename T> const char *h(TB<T> *) { return "plain"; }
template <typename T> const char *h(const TB<T> *) { return "const"; }

template <int I, typename Before, typename T> struct Level : Before { T value; };
struct Start {};
template <int I, typename Before, typename T> constexpr T &at(Level<I, Before, T> &l) { return l.value; }
template <int I, typename Before, typename T> constexpr const T &at(const Level<I, Before, T> &l) { return l.value; }
template <typename T> const char *kind(T &) { return "plain"; }
template <typename T> const char *kind(const T &) { return "const"; }

int main() {
    D d{};
    const D cd{};
    TD t{};
    const TD ct{};
    std::printf("%s %s %s\n", f(d), f(cd), r(D()));
    std::printf("%s %s %s %s\n", g(t), g(ct), h(&t), h(&ct));
    Level<1, Level<0, Start, int>, long> two{};
    const auto fixed = two;
    at<0>(two) = 4;
    std::printf("%d %s %s %s\n", at<0>(two), kind(at<0>(two)), kind(at<0>(fixed)), kind(at<1>(two)));
}
`,
    }),
    tut({
        id: "t_explicit_and_braces",
        title: "T359: a braced list avoids explicit constructors when another conversion exists",
        code: c`#include <cstdio>
#include <type_traits>

struct Pair { int b; };
template <typename T> struct Maybe {
    int from = 0;
    Maybe() {}
    template <typename U> explicit Maybe(U) { from = 1; }
    template <typename U = T> void operator=(U u) { from = 10 + u.b; }
};
template <typename T> struct Slot {
    int from = 0;
    Slot() {}
    explicit Slot(int) {}
    template <typename U = T> void set(U u) { from = 10 + u.b; }
    void set(const Slot &) { from = 3; }
};

template <typename To, typename From>
constexpr auto narrows(From a) -> decltype(To{a}, std::false_type()) { return {}; }
template <typename To>
constexpr auto narrows(...) -> std::true_type { return {}; }

int main() {
    Maybe<Pair> m;
    m = {5};
    Slot<Pair> s;
    s.set({6});
    std::printf("%d %d\n", m.from, s.from);
    int i = 5;
    long long l = 7;
    char c = 1;
    double d = 2;
    std::printf("%d %d %d %d %d %d\n", (int)narrows<signed char>(i).value, (int)narrows<int>(l).value, (int)narrows<int>(c).value,
                (int)narrows<unsigned>(c).value, (int)narrows<long>(i).value, (int)narrows<float>(d).value);
}
`,
    }),
    tut({
        id: "t_attributes_everywhere",
        title: "T360: attributes before declarations and on templates, and constant pointers among static members",
        code: c`#include <cstddef>
#include <cstdio>

template <typename T> struct alignas(16) Wide { T v; };
template <typename T> struct __attribute__((packed)) Tight { char c; T v; };
__attribute__((noinline)) int twice(int v) { return 2 * v; }
[[nodiscard]] static int thrice(int v) { return 3 * v; }
struct __attribute__((aligned(8))) Eight { char c; };

int cell[4] = {1, 2, 3, 4};
struct Table {
    int a, b;
    static constexpr const int *second = &cell[1];
    static constexpr int Table::*member = &Table::b;
};
constexpr const int *Table::second;
constexpr int Table::*Table::member;

int main() {
    std::printf("%d %d %d\n", (int)alignof(Wide<char>), (int)sizeof(Wide<int>), (int)sizeof(Tight<int>));
    std::printf("%d %d %d\n", twice(4), thrice(4), (int)sizeof(Eight));
    std::printf("%d %d\n", (int)__alignof__(double), (int)__alignof(Wide<int>));
    Table t = {5, 6};
    std::printf("%d %d\n", *Table::second, t.*Table::member);
}
`,
    }),
    tut({
        id: "t_member_pointers_inside",
        title: "T365: pointers to members used inside a class that is not complete yet",
        code: c`#include <cstdio>
struct Table {
    int a, b;
    static constexpr int Table::*member = &Table::b;
    static constexpr int Table::*const list[2] = {&Table::b, &Table::a};
    int read() { return this->*member; }
    static int later(Table &t, int Table::*m = &Table::b) { return t.*m; }
    int c;
};
template <typename T> struct Tab {
    T a, b;
    static constexpr T Tab::*member = &Tab::b;
    T read() { return this->*member; }
    virtual ~Tab() {}
};
struct Outer {
    int x = 1, y = 2;
    struct In { static constexpr int Outer::*m = &Outer::y; };
    virtual int f() { return 0; }
};
struct Au { int a, b; static constexpr auto m = &Au::b; struct N { int Au::*d = &Au::b; } n; int q = 3; virtual void f() {} };
constexpr int Table::*outside = &Table::b;
int main() {
    Table t = {5, 6, 7};
    printf("%d %d %d %d\n", t.*Table::member, t.read(), Table::later(t), t.*outside);
    printf("%d %d\n", t.*Table::list[0], t.*Table::list[1]);
    Tab<long> u; u.a = 8; u.b = 9;
    printf("%ld %ld\n", u.*Tab<long>::member, u.read());
    Au w; w.b = 11; printf("%d %d\n", w.*Au::m, w.*(w.n.d));
    Outer o;
    printf("%d\n", o.*Outer::In::m);
}
`,
    }),
    tut({
        id: "t_wasm_memory",
        title: "T366: the size of the memory, and growing it",
        code: c`#include <cstdio>
#include <type_traits>
template <typename T> T grow(T pages) { return __builtin_wasm_memory_grow(0, pages); }
int main() {
    auto before = __builtin_wasm_memory_size(0);
    static_assert(std::is_same<decltype(before), unsigned long>::value, "");
    std::printf("%d", grow(2) == (int)before);
    std::printf(" %d", grow<short>(1) == (short)(before + 2));
    std::printf(" %d", (int)(__builtin_wasm_memory_size(0) - before));
    char *page = (char *)((before + 1) * 65536);
    page[65535] = 7;
    std::printf(" %d\\n", page[0] + page[65535]);
}
`,
    }),
    tut({
        id: "t_two_phase_names",
        title: "T361: names in templates are looked up where the template stands; jumps unwind objects",
        code: c`#include <cstdio>

int pick(double) { return 1; }
template <typename T> int choose(T) { return pick(3); }
int pick(int) { return 2; }
template <typename T> int choose_late(T v) { return tell(v); }
namespace n { struct Own {}; int tell(Own) { return 7; } }

struct Noisy {
    int id;
    explicit Noisy(int i) : id(i) { std::printf("+%d ", id); }
    ~Noisy() { std::printf("-%d ", id); }
};
void jumps() {
    int turn = 0;
again:
    Noisy a(turn);
    {
        Noisy b(turn + 10);
        if (++turn < 3) goto again;
        goto done;
    }
done:
    std::printf("done ");
}

int main() {
    std::printf("%d %d\n", choose(1), choose_late(n::Own()));
    jumps();
    std::printf("\n");
}
`,
    }),
    tut({
        id: "t_large_tuples",
        title: "T362: std::apply and std::get on a tuple of 100 elements",
        code: c`#include <array>
#include <cstdio>
#include <tuple>
#include <utility>

template <std::size_t... I> auto numbers(std::index_sequence<I...>) { return std::make_tuple(static_cast<int>(I)...); }
struct Sum {
    template <typename... T> int operator()(T... v) const { return (0 + ... + v); }
};
template <typename Tuple, std::size_t... I> long weigh(const Tuple &t, std::index_sequence<I...>) {
    return (0L + ... + (static_cast<long>(I) * std::get<I>(t)));
}

int main() {
    auto t = numbers(std::make_index_sequence<100>());
    std::get<99>(t) = 1000;
    std::printf("%d %ld %d\n", std::apply(Sum(), t), weigh(t, std::make_index_sequence<100>()), (int)std::tuple_size<decltype(t)>::value);
    std::array<long, 40> a{};
    a[39] = 5;
    std::printf("%ld\n", weigh(a, std::make_index_sequence<40>()));
    std::tuple<int, const char *, double> mixed(1, "two", 3.5);
    std::printf("%d %s %.1f\n", std::get<int>(mixed), std::get<1>(mixed), std::get<double>(mixed));
}
`,
    }),
    tut({
        id: "t_complex_edges",
        title: "T363: complex functions at zero, infinity and NaN",
        code: c`#include <cmath>
#include <complex>
#include <cstdio>
#include <limits>

using C = std::complex<double>;
void part(double v) {
    if (std::isnan(v)) std::printf(" nan");
    else std::printf(" %.10g%s", v, v == 0 && std::signbit(v) ? "(-)" : "");
}
void show(const char *name, C z) {
    std::printf("%s", name);
    part(z.real());
    part(z.imag());
    std::printf("\n");
}

int main() {
    const double inf = std::numeric_limits<double>::infinity(), nan = std::numeric_limits<double>::quiet_NaN();
    show("sqrt(16)", std::sqrt(C(16, 0)));
    show("sqrt(3,4)", std::sqrt(C(3, 4)));
    show("sqrt(inf,1)", std::sqrt(C(inf, 1)));
    show("sqrt(-inf,1)", std::sqrt(C(-inf, 1)));
    show("sqrt(nan)", std::sqrt(C(nan, 0)));
    show("tanh(inf,1)", std::tanh(C(inf, 1)));
    show("tanh(1,1)", std::tanh(C(1, 1)));
    show("tanh(400,1)", std::tanh(C(400, 1)));
    show("sinh(1,-0)", std::sinh(C(1, -0.0)));
    show("cosh(0,0)", std::cosh(C(0, 0)));
    std::printf("%d %d\n", std::fpclassify(1e-40f) == FP_SUBNORMAL, std::isnormal(1e-40f));
}
`,
    }),
    tut({
        id: "t_library_details",
        title: "T364: details of searchers, minmax_element, valarray, allocators, streams and error categories",
        code: c`#include <algorithm>
#include <cstdio>
#include <functional>
#include <memory>
#include <sstream>
#include <string>
#include <system_error>
#include <valarray>
#include <vector>

int compared;
struct Same {
    template <typename T> bool operator()(const T &a, const T &b) const { ++compared; return a == b; }
};
int copied, moved;
template <typename T> struct Counted {
    using value_type = T;
    Counted() = default;
    Counted(const Counted &) { ++copied; }
    Counted(Counted &&) { ++moved; }
    template <typename U> Counted(const Counted<U> &) {}
    T *allocate(std::size_t n) { return std::allocator<T>().allocate(n); }
    void deallocate(T *p, std::size_t n) { std::allocator<T>().deallocate(p, n); }
    friend bool operator==(const Counted &, const Counted &) { return true; }
    friend bool operator!=(const Counted &, const Counted &) { return false; }
};
template <typename Box> void move_box(Box box) {
    copied = moved = 0;
    Box other = std::move(box);
    std::printf("%d %d %d\n", copied, moved, (int)other.size());
}

int main() {
    std::vector<int> text = {0, 1, 2, 0, 1, 2, 3, 0, 1, 2, 3, 4}, wanted = {1, 2, 3, 4};
    std::boyer_moore_searcher<std::vector<int>::iterator, std::hash<int>, Same> searcher(wanted.begin(), wanted.end());
    compared = 0;
    std::printf("%d ", (int)(std::search(text.begin(), text.end(), searcher) - text.begin()));
    std::printf("%d\n", compared <= (int)(text.size() * wanted.size()));

    compared = 0;
    auto ends = std::minmax_element(text.begin(), text.end(), [](int a, int b) { ++compared; return a < b; });
    std::printf("%d %d %d\n", (int)(ends.first - text.begin()), (int)(ends.second - text.begin()), compared <= 3 * 12 / 2);

    std::valarray<std::string> names(std::string("a"), 2);
    std::valarray<std::string> more(std::string("b"), 5);
    names = more;
    names[1] += "c";
    std::printf("%d %s\n", (int)names.size(), names[1].c_str());

    move_box(std::vector<bool, Counted<bool>>(3));
    move_box(std::vector<int, Counted<int>>(4));
    move_box(std::basic_string<char, std::char_traits<char>, Counted<char>>("hello"));

    std::istringstream in("abc:def");
    in.ignore(10, ':');
    std::string rest;
    in >> rest;
    std::printf("%s\n", rest.c_str());
    std::printf("%s %s %s\n", std::generic_category().name(), std::system_category().name(), std::iostream_category().name());
}
`,
    }),
];
