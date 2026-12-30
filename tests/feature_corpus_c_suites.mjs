// C programs for the mistakes that the public GCC test suite found; each must print the same as with Clang.
const c = String.raw;

const C99 = "C99 language";
const GNU = "GNU and common extensions";
const PP = "Preprocessor";
const LIBC = "C library";

export const C_SUITE_FEATURES = [
    {
        id: "c99_bitfield_promotion", area: C99, title: "Bit-fields narrower than int promote to int in every operation", status: "supported",
        code: c`#include <stdio.h>
#define KIND(x) _Generic((x), int: "int", unsigned: "unsigned", long long: "long long", unsigned long long: "unsigned long long", default: "other")
struct S { unsigned a : 3; unsigned full : 32; signed b : 5; unsigned long long wide : 40; unsigned long long small : 7; };
static int add(struct S *s, int v) { return s->a + v < 0; }
int main(void) {
    struct S s = { 7, 4000000000u, -9, 0xffffffffffull, 100 };
    volatile int minus = -1;
    printf("%d %d %d\n", s.a > minus, s.full > (unsigned)minus, s.small > minus);
    printf("%s %s %s %s\n", KIND(s.a + 0), KIND(s.full + 0), KIND(s.b + 0), KIND(s.small + 0));
    printf("%d %d %d\n", s.a - 8, -s.a, ~s.a);
    printf("%d %d %d\n", add(&s, -9), (s.a << 29) < 0, (minus < 0 ? s.a : 2) > minus);
    printf("%d ", s.a = 9);
    printf("%d ", s.a++);
    printf("%d\n", --s.a);
    s.b = 20;
    s.a += 7;
    printf("%d %d %d\n", s.b, s.a, (int)(s.wide >> 36));
    printf("%d\n", (s.a = 3, s.a) - 4 < 0);
    return 0;
}
`,
    },
    {
        id: "c99_small_steps", area: C99, title: "++, -- and assignments give the stored value of small integers and bit-fields", status: "supported",
        code: c`#include <stdio.h>
int main(void) {
    unsigned char u = 255;
    signed char s = 127;
    unsigned short h = 0;
    short k = -32768;
    _Bool b = 0;
    struct { unsigned a : 3; signed b : 3; } f = { 0, 0 };
    int v = ++u, w = s++, x = --h, y = k--;
    printf("%d %d %d %d %d %d %d %d\n", v, u, w, s, x, h, y, k);
    v = (f.a = 9);
    w = (f.b = 5);
    x = (f.a += 20);
    printf("%d %d %d\n", v, w, x);
    f.a = 7;
    v = ++f.a;
    printf("%d %d\n", v, f.a);
    b++;
    b++;
    u = 250;
    v = (u += 251);
    printf("%d %d %d\n", b, v, u);
    return 0;
}
`,
    },
    {
        id: "c99_typed_constants", area: C99, title: "Constant expressions use the type of each part", status: "supported",
        code: c`#include <stdio.h>
#include <float.h>
#include <limits.h>
static unsigned wrapped = 0u - 1u > 0 ? 1 : 2;
static long long shifted = (long long)(1u << 31) * 2, divided = 4294967295u / 2 + (-7 / 2);
static unsigned char cut = (unsigned char)300;
static int from_double = (int)3.99 + (int)-3.99, is_less = -1 < 1u, both = 0 && 1 / 1;
static double sum = 1.0f / 3.0f, big = (float)16777217, u64 = (double)18446744073709551615ull;
static float third = 1.0 / 3.0;
static int arr[(int)(2.5 * 2) + (sizeof(char) << 2)];
static int *p = &arr[2] + 3, dist = (char *)&((struct { int a; char b; double d; } *)0)->d - (char *)0;
enum { MOD = -7 % 3, SHIFT = -16 >> 2, UMOD = (int)(-7 % 3u), BIG = 0x7fffffff };
int main(void) {
    printf("%u %lld %lld %d\n", wrapped, shifted, divided, cut);
    printf("%d %d %d\n", from_double, is_less, both);
    printf("%.17g %.17g %.17g %.17g\n", sum, big, u64, (double)third);
    printf("%d %d %d\n", (int)(sizeof arr / sizeof *arr), (int)(p - arr), dist);
    printf("%d %d %d %d\n", MOD, SHIFT, UMOD, BIG);
    switch (3000000000u) { case (unsigned)-1294967296: printf("case\n"); break; default: printf("default\n"); }
    static const float inf = 1e300 * 1e300, tiny = (float)1e-46;
    printf("%d %d %d\n", inf > FLT_MAX, tiny == 0.0f, INT_MIN / 2 - 1 < 0);
    return 0;
}
`,
    },
    {
        id: "c99_literal_types", area: C99, title: "The type of an integer literal follows from its value and suffix", status: "supported",
        code: c`#include <stdio.h>
#define KIND(x) _Generic((x), int: "int", unsigned: "unsigned", long: "long", unsigned long: "unsigned long", long long: "long long", unsigned long long: "unsigned long long")
int main(void) {
    printf("%s, %s, %s, %s\n", KIND(12345678901UL), KIND(4294967296u), KIND(0x1ffffffffUL), KIND(12345678901L));
    printf("%s, %s, %s\n", KIND(2147483648), KIND(0x80000000), KIND(0x80000000L));
    printf("%s, %s\n", KIND(4294967295UL), KIND(0xffffffffffffffff));
    printf("%llu %llu\n", 12345678901UL, (unsigned long long)4294967296u);
    return 0;
}
`,
    },
    {
        id: "c99_enum_types", area: C99, title: "Enums without negative values are unsigned", status: "supported",
        code: c`#include <stdio.h>
#define KIND(x) _Generic((x), int: "int", unsigned: "unsigned", long long: "long long", default: "other")
enum Plain { A, B };
enum Signed { C = -1, D };
enum Top { E = 0x7fffffff };
int main(void) {
    enum Plain a = A;
    enum Signed s = C;
    enum Top t = E;
    printf("%s %s %s %s\n", KIND(a), KIND(s), KIND(t), KIND(A));
    printf("%d %d\n", a - 1 > 0, s - 1 > 0);
    printf("%d %d %d\n", (int)sizeof a, (int)sizeof s, (enum Plain)-1 > 0);
    {
        enum Plain { X = 5 };
        enum Plain inner = X;
        printf("%d\n", inner);
    }
    return 0;
}
`,
    },
    {
        id: "c99_64bit_layout", area: C99, title: "Alignment of 64-bit members and of bit-fields between them", status: "supported",
        code: c`#include <stdio.h>
#include <stddef.h>
struct A { char c; long long v; char d; };
struct B { char c; double v; };
struct F { long long a : 33; int b : 20; long long c : 12; char d; };
struct G { char x; unsigned long long y : 60; unsigned z : 4; };
struct H { short s; int : 0; char t; };
union U { char c[9]; long long v; };
int main(void) {
    struct F f = { -1, 1000, -5, 'x' };
    printf("%d %d %d\n", (int)sizeof(struct A), (int)offsetof(struct A, v), (int)offsetof(struct A, d));
    printf("%d %d %d\n", (int)sizeof(struct B), (int)_Alignof(struct B), (int)offsetof(struct B, v));
    printf("%d %d\n", (int)sizeof(struct F), (int)offsetof(struct F, d));
    printf("%d %d %d\n", (int)sizeof(struct G), (int)sizeof(struct H), (int)sizeof(union U));
    printf("%lld %d %lld %c\n", (long long)f.a, f.b, (long long)f.c, f.d);
    return 0;
}
`,
    },
    {
        id: "c99_vla_lifetime", area: C99, title: "Variable length arrays in loops, left by jumps, and lengths with effects", status: "supported",
        code: c`#include <stdio.h>
#include <string.h>
static int calls;
static int next(void) { return ++calls; }
static int sum(int n, int a[next()], int m) { return a[n - 1] + m; }
static int fill(int n) {
    int total = 0;
    for (int i = 1; i <= n; ++i) {
        char big[i * 100];
        memset(big, i, sizeof big);
        total += big[i * 100 - 1];
        if (i % 3 == 0) continue;
        if (i == 5000) break;
        total += (int)(sizeof big % 7);
    }
    return total;
}
static int again(int n) {
    int count = 0;
again:
    {
        int v[n + 200];
        v[n + 199] = count;
        if (++count < 4000) goto again;
        return v[n + 199];
    }
}
int main(void) {
    int data[3] = { 1, 2, 3 };
    int n = 4;
    int row[n];
    printf("%d %d\n", sum(3, data, 10), calls);
    printf("%d\n", fill(100));
    printf("%d\n", again(50));
    n = 9;
    printf("%d\n", (int)sizeof row);
    printf("%d\n", calls);
    return 0;
}
`,
    },
    {
        id: "c99_init_details", area: C99, title: "Initializers with nested designators, unions, strings and struct values", status: "supported",
        code: c`#include <stdio.h>
struct P { int x, y; };
struct Q { struct P p[2]; char name[6]; union { int i; char c[8]; } u; };
static struct Q q = { .p[1].y = 7, .p[0] = { 1, 2 }, .name = { "abc" }, .u.c = "hello" };
static int sparse[] = { [5] = 1, 2, [1] = 9, 8 };
int main(void) {
    struct P one = { 3, 4 };
    struct Q r = { one, 5, 6, "x", { .c = { 'o', 'k' } } };
    struct P list[] = { one, { 1 }, one };
    printf("%d %d %d %d %s %s\n", q.p[0].x, q.p[0].y, q.p[1].x, q.p[1].y, q.name, q.u.c);
    printf("%d %d %d %d %s %s\n", r.p[0].x, r.p[0].y, r.p[1].x, r.p[1].y, r.name, r.u.c);
    printf("%d:", (int)(sizeof sparse / sizeof *sparse));
    for (int i = 0; i < 7; ++i) printf(" %d", sparse[i]);
    printf("\n%d %d %d\n", (int)(sizeof list / sizeof *list), list[1].y, list[2].y);
    return 0;
}
`,
    },
    {
        id: "gnu_layout_attributes", area: GNU, title: "The attributes packed, aligned and constructor", status: "supported",
        code: c`#include <stdio.h>
#include <stddef.h>
struct __attribute__((packed)) P { char c; int i; short s; };
struct Q { char c; int i __attribute__((packed)); long long v; };
struct R { char c; } __attribute__((aligned(16)));
struct T { char c; int v __attribute__((__aligned__(8))); };
static char room[3] __attribute__((aligned(64)));
static int started;
static void __attribute__((constructor)) start(void) { started = 42; }
static int __attribute__((noinline, unused)) twice(int v __attribute__((unused))) { return v * 2; }
int main(void) {
    struct P p = { 1, 0x12345678, 9 };
    printf("%d %d %d\n", (int)sizeof(struct P), (int)offsetof(struct P, i), (int)offsetof(struct P, s));
    printf("%d %d\n", (int)sizeof(struct Q), (int)offsetof(struct Q, i));
    printf("%d %d\n", (int)sizeof(struct R), (int)_Alignof(struct R));
    printf("%d %d\n", (int)sizeof(struct T), (int)offsetof(struct T, v));
    printf("%d %d %x %d\n", (int)((size_t)room % 64), started, p.i, twice(p.s));
    return 0;
}
`,
    },
    {
        id: "pp_pragma_pack", area: PP, title: "#pragma pack with push, pop and names", status: "supported",
        code: c`#include <stdio.h>
#define SHOW(t) printf(#t " %d %d\n", (int)sizeof(struct t), (int)_Alignof(struct t))
#pragma pack(push, 1)
struct A { char c; int i; double d; };
#pragma pack(2)
struct B { char c; int i; double d; };
#pragma pack(pop)
struct C { char c; int i; double d; };
#pragma pack(push, outer, 4)
#pragma pack(push, 1)
struct D { char c; short s; };
#pragma pack(pop, outer)
struct E { char c; double d; };
_Pragma("pack(4)")
struct F { char c; double d; };
#pragma pack()
struct G { char c; double d; };
int main(void) {
    SHOW(A); SHOW(B); SHOW(C); SHOW(D); SHOW(E); SHOW(F); SHOW(G);
    return 0;
}
`,
    },
    {
        id: "pp_push_macro", area: PP, title: "#pragma push_macro and pop_macro, digraphs, and named variable arguments", status: "supported",
        code: c`#include <stdio.h>
#define SIZE 1
#pragma push_macro("SIZE")
#undef SIZE
#define SIZE 2
static int second = SIZE;
_Pragma("pop_macro(\"SIZE\")")
static int first = SIZE;
#pragma push_macro("NONE")
#define NONE 5
#pragma pop_macro("NONE")
#ifdef NONE
#error "NONE is still defined"
#endif
#define LOG(format, args...) printf(format, ## args)
#define TELL(format, ...) printf(format, ## __VA_ARGS__)
%:define GLUE(a, b) a %:%: b
%:define TEXT(a) %:a
int main(void) <%
    int GLUE(va, lue)<:2:> = <% 3, 4 %>;
    LOG("none\n");
    LOG("%d %d\n", first, second);
    TELL("none\n");
    TELL("%d %s\n", value<:1:>, TEXT(a <: b));
    return 0;
%>
`,
    },
    {
        id: "libc_math_edges", area: LIBC, title: "Math functions at zero, infinity, subnormal and very large values", status: "supported",
        code: c`#include <stdio.h>
#include <math.h>
#include <float.h>
static void show(const char *name, double v) {
    if (isnan(v)) printf("%s nan\n", name);
    else printf("%s %.10g%s\n", name, v, v == 0 && signbit(v) ? " below" : "");
}
int main(void) {
    volatile double inf = INFINITY, zero = 0.0, tiny = 5e-324, most = DBL_MAX;
    volatile float small = 1e-40f;
    printf("%d %d %d %d\n", fpclassify(small) == FP_SUBNORMAL, isnormal(small), isnormal(tiny), fpclassify((float)zero) == FP_ZERO);
    show("sinh(inf)", sinh(inf)); show("sinh(-0)", sinh(-zero)); show("cosh(710)", cosh(710.4)); show("sinh(-710)", sinh(-710.4));
    show("sin(1e22)", sin(1e22)); show("cos(1e300)", cos(1e300)); show("tan(1e15)", tan(1e15)); show("sin(max)", sin(most));
    show("expm1(-0)", expm1(-zero)); show("erf(-0)", erf(-zero)); show("log1p(inf)", log1p(inf)); show("log1p(1e-300)", log1p(1e-300));
    show("cbrt(max)", cbrt(most)); show("erfc(0.9)", erfc(0.9)); show("tgamma(170)", tgamma(170.5)); show("lgamma(inf)", lgamma(inf));
    show("pow(-inf,-3)", pow(-inf, -3)); show("pow(-inf,.5)", pow(-inf, 0.5)); show("pow(inf,-.5)", pow(inf, -0.5));
    show("pow(-0,3)", pow(-zero, 3)); show("pow(-0,-3)", pow(-zero, -3)); show("pow(0,.5)", pow(zero, 0.5)); show("pow(-1,inf)", pow(-1, inf));
    show("remainder(5,3)", remainder(5, 3)); show("remainder(tiny)", remainder(tiny, tiny)); show("remainder(3t,2t)", remainder(3 * tiny, 2 * tiny));
    return 0;
}
`,
    },
];
