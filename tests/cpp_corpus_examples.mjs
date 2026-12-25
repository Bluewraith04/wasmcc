// E series: C++ example programs (Stages 2-4 use printf/scanf; later stages add streams/STL).
const c = String.raw;
const AREA = "C++ examples (E series)";
const ex = (o) => ({
    lang: "cpp", area: AREA,
    status: (o.stage >= 2 && o.stage <= 8) ? "supported" : "limitation",
    ...o,
});

export const CPP_EXAMPLES = [
    // ---------------------------------------------------------------- Stage 2
    ex({
        id: "e_primes_range", stage: 2, title: "E01: Primes up to 50",
        note: "not parsed yet",
        code: c`#include <stdio.h>
static bool is_prime(int n) {
    if (n < 2) return false;
    for (int d = 2; d * d <= n; d++) {
        if (n % d == 0) return false;
    }
    return true;
}
int main() {
    for (int i = 2; i <= 50; i++) {
        if (is_prime(i)) printf("%d ", i);
    }
    printf("\n");
    return 0;
}
`,
    }),
    ex({
        id: "e_gcd_lcm", stage: 2, title: "E02: GCD and LCM",
        note: "not parsed yet",
        code: c`#include <stdio.h>
static int gcd(int a, int b) {
    while (b != 0) { int t = a % b; a = b; b = t; }
    return a;
}
int main() {
    int a = 36, b = 48;
    int g = gcd(a, b);
    printf("%d %d\n", g, (a / g) * b);
    return 0;
}
`,
    }),
    ex({
        id: "e_matrix_mul", stage: 2, title: "E03: 2x2 matrix multiplication",
        note: "not parsed yet",
        code: c`#include <stdio.h>
int main() {
    int a[2][2] = { { 1, 2 }, { 3, 4 } };
    int b[2][2] = { { 5, 6 }, { 7, 8 } };
    int c[2][2] = { { 0, 0 }, { 0, 0 } };
    for (int i = 0; i < 2; i++)
        for (int j = 0; j < 2; j++)
            for (int k = 0; k < 2; k++)
                c[i][j] += a[i][k] * b[k][j];
    printf("%d %d %d %d\n", c[0][0], c[0][1], c[1][0], c[1][1]);
    return 0;
}
`,
    }),
    ex({
        id: "e_calc_stdin", stage: 2, title: "E04: Switch calculator reading stdin",
        note: "not parsed yet",
        stdin: "+ 14 28\n",
        code: c`#include <stdio.h>
int main() {
    char op = 0;
    int a = 0, b = 0;
    if (scanf(" %c %d %d", &op, &a, &b) != 3) return 1;
    switch (op) {
    case '+': printf("%d\n", a + b); break;
    case '-': printf("%d\n", a - b); break;
    case '*': printf("%d\n", a * b); break;
    default: printf("err\n"); break;
    }
    return 0;
}
`,
    }),
    ex({
        id: "e_palindrome_cstr", stage: 2, title: "E05: C-string palindrome check",
        note: "not parsed yet",
        code: c`#include <stdio.h>
#include <string.h>
static bool is_pal(const char *s) {
    size_t n = strlen(s);
    for (size_t i = 0; i < n / 2; i++) {
        if (s[i] != s[n - 1 - i]) return false;
    }
    return true;
}
int main() {
    printf("%d %d\n", (int)is_pal("racecar"), (int)is_pal("hello"));
    return 0;
}
`,
    }),
    ex({
        id: "e_fib_rec", stage: 2, title: "E06: Recursive Fibonacci",
        note: "not parsed yet",
        code: c`#include <stdio.h>
static int fib(int n) { return n <= 1 ? n : fib(n - 1) + fib(n - 2); }
int main() {
    for (int i = 0; i < 10; i++) printf("%d ", fib(i));
    printf("\n");
    return 0;
}
`,
    }),

    // ---------------------------------------------------------------- Stage 4
    ex({
        id: "e_class_complex_printf", stage: 4, title: "E07: Complex struct with methods",
        code: c`#include <stdio.h>
struct Complex {
    double re;
    double im;
    Complex(double r, double i) : re(r), im(i) {}
    Complex add(const Complex &o) const { return Complex(re + o.re, im + o.im); }
};
int main() {
    Complex a(1.5, 2.0), b(2.5, -0.5);
    Complex s = a.add(b);
    printf("%.1f %.1f\n", s.re, s.im);
    return 0;
}
`,
    }),
    ex({
        id: "e_raii_buffer", stage: 4, title: "E08: RAII int buffer with new[]/delete[]",
        code: c`#include <stdio.h>
class IntBuf {
    int *p_;
    int n_;
public:
    IntBuf(int n) : p_(new int[n]), n_(n) {
        for (int i = 0; i < n_; i++) p_[i] = i * 3;
    }
    ~IntBuf() { delete[] p_; }
    int sum() const {
        int s = 0;
        for (int i = 0; i < n_; i++) s += p_[i];
        return s;
    }
};
int main() {
    IntBuf b(5);
    printf("%d\n", b.sum());
    return 0;
}
`,
    }),

    // ---------------------------------------------------------------- Stage 5
    ex({
        id: "e_vec2_operators_adl", stage: 5, title: "E09: 2D vector arithmetic with member/ADL operators",
        code: c`#include <stdio.h>
namespace vec {
    struct Vec2 {
        int x, y;
        Vec2 &operator+=(const Vec2 &o) { x += o.x; y += o.y; return *this; }
        bool operator==(const Vec2 &o) const { return x == o.x && y == o.y; }
    };
    Vec2 operator+(Vec2 a, Vec2 b) { return { a.x + b.x, a.y + b.y }; }
    int dot(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }
}
int main() {
    vec::Vec2 a{ 2, 3 }, b{ 4, -1 };
    vec::Vec2 s = a + b;
    s += vec::Vec2{ 1, 1 };
    printf("%d %d %d %d\n", s.x, s.y, dot(a, b), (int)(s == vec::Vec2{ 7, 3 }));
    return 0;
}
`,
    }),
    ex({
        id: "e_mini_stream", stage: 5, title: "E10: Stream-like writer and callable filter",
        code: c`#include <stdio.h>
struct Writer {
    int count = 0;
    Writer &operator<<(int v) { printf("%s%d", count++ ? " " : "", v); return *this; }
    Writer &operator<<(const char *s) { printf("%s%s", count++ ? " " : "", s); return *this; }
    explicit operator bool() const { return count > 0; }
};
struct Threshold {
    int lo;
    bool operator()(int x) const { return x >= lo; }
};
int main() {
    Writer w;
    Threshold ok{ 5 };
    int vals[4] = { 2, 6, 4, 9 };
    for (int i = 0; i < 4; i++) {
        if (ok(vals[i])) w << vals[i];
    }
    w << (w ? "done" : "empty");
    printf("\n");
    return 0;
}
`,
    }),
    ex({
        id: "e_expr_ast_virtual", stage: 6, title: "E11: Polymorphic arithmetic expression AST evaluator",
        code: c`#include <stdio.h>
struct Expr {
    virtual int eval() const = 0;
    virtual Expr *clone() const = 0;
    virtual ~Expr() {}
};
struct Num : Expr {
    int v;
    explicit Num(int x) : v(x) {}
    int eval() const override { return v; }
    Num *clone() const override { return new Num(v); }
};
struct Add : Expr {
    Expr *lhs;
    Expr *rhs;
    Add(Expr *l, Expr *r) : lhs(l), rhs(r) {}
    ~Add() override { delete lhs; delete rhs; }
    int eval() const override { return lhs->eval() + rhs->eval(); }
    Add *clone() const override { return new Add(lhs->clone(), rhs->clone()); }
};
struct Mul : Expr {
    Expr *lhs;
    Expr *rhs;
    Mul(Expr *l, Expr *r) : lhs(l), rhs(r) {}
    ~Mul() override { delete lhs; delete rhs; }
    int eval() const override { return lhs->eval() * rhs->eval(); }
    Mul *clone() const override { return new Mul(lhs->clone(), rhs->clone()); }
};
int main() {
    Expr *e = new Mul(new Add(new Num(2), new Num(3)), new Num(4));
    Expr *copy = e->clone();
    delete e;
    printf("%d\n", copy->eval());
    delete copy;
    return 0;
}
`,
    }),
    // ---------------------------------------------------------------- Stage 7
    ex({
        id: "e_raii_move_buffer", stage: 7, title: "E12: Move-only RAII dynamic int buffer",
        code: c`#include <stdio.h>
struct IntBuf {
    int *data;
    int len;
    explicit IntBuf(int n, int seed) : data(n > 0 ? new int[n] : nullptr), len(n) {
        for (int i = 0; i < len; ++i) data[i] = seed + i * 2;
    }
    ~IntBuf() { delete[] data; }
    IntBuf(const IntBuf &) = delete;
    IntBuf &operator=(const IntBuf &) = delete;
    IntBuf(IntBuf &&o) : data(o.data), len(o.len) { o.data = nullptr; o.len = 0; }
    IntBuf &operator=(IntBuf &&o) {
        if (this != &o) {
            delete[] data;
            data = o.data; len = o.len;
            o.data = nullptr; o.len = 0;
        }
        return *this;
    }
    int sum() const { int s = 0; for (int i = 0; i < len; ++i) s += data[i]; return s; }
};
static IntBuf make_buf(int n) { IntBuf b(n, 10); return b; }
int main() {
    IntBuf a = make_buf(4);
    IntBuf b(2, 100);
    b = static_cast<IntBuf &&>(a);
    printf("%d %d %d\n", a.len, b.len, b.sum());
    return 0;
}
`,
    }),
    // ---------------------------------------------------------------- Stage 8: Hand-written D (templated data structures)
    ex({
        id: "d_linked_node_template", stage: 8, title: "D01: Templated singly-linked Node<T> list",
        code: c`#include <stdio.h>
template <typename T> struct Node {
    T val;
    Node<T> *next;
};
template <typename T> static Node<T> *push_front(Node<T> *head, T v) {
    Node<T> *n = new Node<T>;
    n->val = v;
    n->next = head;
    return n;
}
template <typename T> static T sum_list(const Node<T> *head) {
    T acc = 0;
    for (const Node<T> *p = head; p != nullptr; p = p->next) acc += p->val;
    return acc;
}
template <typename T> static void free_list(Node<T> *head) {
    while (head != nullptr) {
        Node<T> *nxt = head->next;
        delete head;
        head = nxt;
    }
}
int main() {
    Node<int> *ints = nullptr;
    ints = push_front(ints, 10);
    ints = push_front(ints, 20);
    ints = push_front(ints, 30);
    Node<double> *dbls = nullptr;
    dbls = push_front(dbls, 1.5);
    dbls = push_front(dbls, 2.5);
    printf("%d %.1f\n", sum_list(ints), sum_list(dbls));
    free_list(ints);
    free_list(dbls);
    return 0;
}
`,
    }),
    ex({
        id: "d_stack_template", stage: 8, title: "D02: Templated fixed-capacity Stack<T, Cap>",
        code: c`#include <stdio.h>
template <typename T, int Cap = 8> struct Stack {
    T buf[Cap];
    int top;
    Stack() : top(0) {}
    bool push(T v) {
        if (top >= Cap) return false;
        buf[top++] = v;
        return true;
    }
    bool pop(T &out) {
        if (top <= 0) return false;
        out = buf[--top];
        return true;
    }
    int size() const { return top; }
};
int main() {
    Stack<int, 4> s;
    for (int i = 1; i <= 5; ++i) printf("%d ", (int)s.push(i * 10));
    int x = 0;
    while (s.pop(x)) printf("%d ", x);
    printf("| %d\n", s.size());
    return 0;
}
`,
    }),
];
