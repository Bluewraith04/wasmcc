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

    // ---------------------------------------------------------------- Stage 11: library foundations
    ex({
        id: "e_average_vector", stage: 11, title: "E13: Average of numbers read from input",
        note: "compiles to invalid WebAssembly",
        stdin: "5\n12.5 7.25 9 3.75 20\n",
        code: c`#include <cstdio>
#include <vector>
int main() {
    int n = 0;
    std::scanf("%d", &n);
    std::vector<double> v(n);
    double sum = 0.0;
    for (double &x : v) { std::scanf("%lf", &x); sum += x; }
    std::printf("n=%d sum=%.2f avg=%.3f\n", n, sum, sum / n);
    return 0;
}
`,
    }),
    ex({
        id: "e_count_chars_string", stage: 11, status: "supported", title: "E14: Count vowels, consonants, digits and spaces",
        note: "does not compile yet (expected ')')",
        code: c`#include <cctype>
#include <cstdio>
#include <string>
int main() {
    std::string line = "In 2026 the 3 quick foxes jumped over 12 dogs";
    int vowels = 0, consonants = 0, digits = 0, spaces = 0;
    for (char raw : line) {
        char ch = (char)std::tolower((unsigned char)raw);
        if (std::string("aeiou").find(ch) != std::string::npos) ++vowels;
        else if (std::isalpha((unsigned char)ch)) ++consonants;
        else if (std::isdigit((unsigned char)ch)) ++digits;
        else if (ch == ' ') ++spaces;
    }
    std::printf("%d %d %d %d\n", vowels, consonants, digits, spaces);
    return 0;
}
`,
    }),
    ex({
        id: "e_sort_words", stage: 11, title: "E15: Sort words in dictionary order",
        note: "does not compile yet (use of undeclared identifier)",
        code: c`#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>
int main() {
    std::vector<std::string> words = { "pear", "fig", "a considerably longer fruit name", "apple", "banana", "app" };
    for (std::size_t i = 0; i + 1 < words.size(); ++i)
        for (std::size_t j = 0; j + 1 < words.size() - i; ++j)
            if (words[j] > words[j + 1]) std::swap(words[j], words[j + 1]);
    for (const std::string &w : words) std::printf("%s\n", w.c_str());
    std::stable_sort(words.begin(), words.end(), [](const std::string &a, const std::string &b) { return a.size() < b.size(); });
    std::printf("%s %s\n", words.front().c_str(), words.back().c_str());
    return 0;
}
`,
    }),
    ex({
        id: "e_keep_letters", stage: 11, status: "supported", title: "E16: Remove everything but letters from a string",
        note: "does not compile yet (no matching function for call)",
        code: c`#include <cctype>
#include <cstdio>
#include <string>
int main() {
    std::string s = "p2'r\"o@gram84iz./", kept;
    for (std::size_t i = 0; i < s.size(); ++i)
        if (std::isalpha((unsigned char)s[i])) kept += s[i];
    for (std::size_t i = 0; i < s.size();) {
        if (std::isalpha((unsigned char)s[i])) ++i;
        else s.erase(i, 1);
    }
    std::printf("%s %d\n", kept.c_str(), kept == s);
    return 0;
}
`,
    }),
    ex({
        id: "e_largest_second", stage: 11, title: "E17: Largest and second largest element",
        note: "does not compile yet (use of undeclared identifier)",
        code: c`#include <algorithm>
#include <cstdio>
#include <limits>
#include <utility>
#include <vector>
static std::pair<int, int> top_two(const std::vector<int> &v) {
    int a = std::numeric_limits<int>::min(), b = a;
    for (int x : v) {
        if (x > a) { b = a; a = x; }
        else if (x > b && x != a) b = x;
    }
    return std::make_pair(a, b);
}
int main() {
    std::vector<int> v = { 34, -2, 91, 17, 91, 88 };
    std::pair<int, int> t = top_two(v);
    std::printf("%d %d %d\n", t.first, t.second, *std::max_element(v.begin(), v.end()));
    return 0;
}
`,
    }),
    ex({
        id: "e_matrix_transpose_add", stage: 11, status: "supported", title: "E18: Matrix addition and transpose with vectors",
        note: "does not compile yet (expected ')')",
        code: c`#include <cstddef>
#include <cstdio>
#include <vector>
using Matrix = std::vector<std::vector<double>>;
static Matrix add(const Matrix &a, const Matrix &b) {
    Matrix r = a;
    for (std::size_t i = 0; i < r.size(); ++i)
        for (std::size_t j = 0; j < r[i].size(); ++j) r[i][j] += b[i][j];
    return r;
}
static Matrix transpose(const Matrix &m) {
    Matrix t(m[0].size(), std::vector<double>(m.size()));
    for (std::size_t i = 0; i < m.size(); ++i)
        for (std::size_t j = 0; j < m[i].size(); ++j) t[j][i] = m[i][j];
    return t;
}
static void print(const Matrix &m) {
    for (const std::vector<double> &row : m) {
        for (double x : row) std::printf("%6.2f", x);
        std::printf("\n");
    }
}
int main() {
    Matrix a{ { 1, 2, 3 }, { 4, 5, 6 } }, b{ { 0.5, 0.5, 0.5 }, { 1, 1, 1 } };
    print(add(a, b));
    print(transpose(a));
    return 0;
}
`,
    }),
    ex({
        id: "e_base_convert", stage: 11, status: "supported", title: "E19: Convert between binary, octal, decimal and hexadecimal",
        code: c`#include <algorithm>
#include <cstdio>
#include <string>
static std::string to_base(unsigned n, unsigned base) {
    if (n == 0) return "0";
    std::string s;
    while (n > 0) { s.push_back("0123456789abcdef"[n % base]); n /= base; }
    std::reverse(s.begin(), s.end());
    return s;
}
static unsigned from_base(const std::string &s, unsigned base) {
    unsigned n = 0;
    for (char ch : s) n = n * base + (ch <= '9' ? ch - '0' : ch - 'a' + 10);
    return n;
}
int main() {
    int nums[] = { 0, 10, 255, 4096 };
    for (int n : nums) std::printf("%d %s %s %s\n", n, to_base(n, 2).c_str(), to_base(n, 8).c_str(), to_base(n, 16).c_str());
    std::printf("%u %u %u\n", from_base("101101", 2), from_base("777", 8), from_base("beef", 16));
    return 0;
}
`,
    }),
    ex({
        id: "e_reverse_words", stage: 11, status: "supported", title: "E20: Reverse a sentence word by word",
        note: "does not compile yet (no matching function for call)",
        code: c`#include <cstdio>
#include <string>
#include <vector>
static std::vector<std::string> split(const std::string &s) {
    std::vector<std::string> out;
    std::string cur;
    for (char ch : s) {
        if (ch != ' ') { cur += ch; continue; }
        if (!cur.empty()) out.push_back(cur);
        cur.clear();
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}
int main() {
    std::vector<std::string> w = split("compilers  turn source into programs");
    std::string line;
    for (std::size_t i = w.size(); i-- > 0;) {
        line += w[i];
        if (i > 0) line += " ";
    }
    std::printf("%s (%d words)\n", line.c_str(), (int)w.size());
    return 0;
}
`,
    }),
    ex({
        id: "e_student_records", stage: 11, title: "E21: Store, rank and grade student records",
        note: "does not compile yet (no matching function for call)",
        code: c`#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>
struct Student { std::string name; int roll; double marks; };
static char grade(double m) { return m >= 70 ? 'A' : m >= 60 ? 'B' : m >= 50 ? 'C' : 'F'; }
int main() {
    std::vector<Student> all;
    all.push_back({ "Ada", 3, 91.5 });
    all.push_back({ "Bola", 1, 64.0 });
    all.push_back(Student{ "Chidi", 2, 48.25 });
    all.push_back({ "Dayo", 4, 64.0 });
    std::sort(all.begin(), all.end(), [](const Student &a, const Student &b) {
        if (a.marks != b.marks) return a.marks > b.marks;
        return a.name < b.name;
    });
    int rank = 1;
    for (const auto &s : all) std::printf("%d. %-6s #%d %6.2f %c\n", rank++, s.name.c_str(), s.roll, s.marks, grade(s.marks));
    auto it = std::find_if(all.begin(), all.end(), [](const Student &s) { return s.roll == 2; });
    std::printf("%s\n", it == all.end() ? "none" : it->name.c_str());
    return 0;
}
`,
    }),
    ex({
        id: "e_std_deviation", stage: 11, status: "supported", title: "E22: Mean, variance and standard deviation",
        note: "compiles to invalid WebAssembly",
        code: c`#include <cmath>
#include <cstdio>
#include <numeric>
#include <vector>
int main() {
    const std::vector<double> v = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 };
    double mean = std::accumulate(v.begin(), v.end(), 0.0) / v.size();
    double sq = std::accumulate(v.begin(), v.end(), 0.0, [mean](double acc, double x) { return acc + (x - mean) * (x - mean); });
    std::printf("%.3f %.3f %.6f\n", mean, sq / v.size(), std::sqrt(sq / v.size()));
    return 0;
}
`,
    }),
    ex({
        id: "e_calculator_table", stage: 11, status: "supported", title: "E23: Calculator with a table of operations",
        note: "does not compile yet (use of undeclared identifier)",
        stdin: "6 * 7\n10 - 14\n9 / 4\n2 ^ 10\n5 ? 1\n",
        code: c`#include <cmath>
#include <cstdio>
#include <functional>
#include <vector>
struct Op { char sym; std::function<double(double, double)> fn; };
static double divide(double a, double b) { return a / b; }
int main() {
    std::vector<Op> ops = {
        { '+', std::plus<double>() }, { '-', [](double a, double b) { return a - b; } },
        { '*', std::multiplies<double>() }, { '/', divide },
        { '^', [](double a, double b) { return std::pow(a, b); } },
    };
    double a, b;
    char sym;
    while (std::scanf("%lf %c %lf", &a, &sym, &b) == 3) {
        bool known = false;
        for (const Op &op : ops) {
            if (op.sym != sym) continue;
            std::printf("%g %c %g = %g\n", a, sym, b, op.fn(a, b));
            known = true;
        }
        if (!known) std::printf("unknown operator %c\n", sym);
    }
    return 0;
}
`,
    }),
    ex({
        id: "e_armstrong_list", stage: 11, status: "supported", title: "E24: List Armstrong numbers",
        note: "does not compile yet (use of undeclared identifier)",
        code: c`#include <cstdio>
#include <string>
#include <vector>
static bool is_armstrong(int n) {
    std::string digits = std::to_string(n);
    int sum = 0;
    for (char ch : digits) {
        int p = 1;
        for (std::size_t i = 0; i < digits.length(); ++i) p *= ch - '0';
        sum += p;
    }
    return sum == n;
}
int main() {
    std::vector<int> found;
    for (int i = 1; i < 10000; ++i) if (is_armstrong(i)) found.push_back(i);
    for (int x : found) std::printf("%d ", x);
    std::printf("(%d)\n", (int)found.size());
    return 0;
}
`,
    }),
    ex({
        id: "e_anagram", stage: 11, title: "E25: Anagram check",
        note: "does not compile yet (no member with that name)",
        code: c`#include <algorithm>
#include <cctype>
#include <cstdio>
#include <string>
static std::string key(std::string s) {
    s.erase(std::remove(s.begin(), s.end(), ' '), s.end());
    for (char &ch : s) ch = (char)std::tolower((unsigned char)ch);
    std::sort(s.begin(), s.end());
    return s;
}
int main() {
    const char *pairs[][2] = { { "listen", "Silent" }, { "dormitory", "dirty room" }, { "hello", "world" } };
    for (auto &p : pairs) std::printf("%s / %s: %s\n", p[0], p[1], key(p[0]) == key(p[1]) ? "yes" : "no");
    std::printf("%s\n", key("wasm icc").c_str());
    return 0;
}
`,
    }),
    ex({
        id: "e_caesar_cipher", stage: 11, title: "E26: Caesar cipher encryption and decryption",
        note: "does not compile yet (use of undeclared identifier)",
        code: c`#include <algorithm>
#include <cstdio>
#include <iterator>
#include <string>
static std::string shift(const std::string &text, int k) {
    std::string out;
    std::transform(text.begin(), text.end(), std::back_inserter(out), [k](char ch) {
        if (ch >= 'a' && ch <= 'z') return (char)('a' + (ch - 'a' + k + 26) % 26);
        if (ch >= 'A' && ch <= 'Z') return (char)('A' + (ch - 'A' + k + 26) % 26);
        return ch;
    });
    return out;
}
int main() {
    std::string msg = "Meet at Noon, by the Zoo!";
    std::string enc = shift(msg, 3);
    std::printf("%s\n%s\n", enc.c_str(), shift(enc, -3).c_str());
    return 0;
}
`,
    }),
    ex({
        id: "e_roman_numerals", stage: 11, status: "supported", title: "E27: Roman numerals",
        code: c`#include <array>
#include <cstdio>
#include <string>
#include <utility>
static std::string roman(int n) {
    static const std::array<std::pair<int, const char *>, 13> table = { {
        { 1000, "M" }, { 900, "CM" }, { 500, "D" }, { 400, "CD" }, { 100, "C" }, { 90, "XC" }, { 50, "L" },
        { 40, "XL" }, { 10, "X" }, { 9, "IX" }, { 5, "V" }, { 4, "IV" }, { 1, "I" } } };
    std::string s;
    for (const auto &[value, sym] : table)
        for (; n >= value; n -= value) s += sym;
    return s;
}
int main() {
    for (int n : { 4, 9, 14, 40, 1994, 2026, 3999 }) std::printf("%d=%s ", n, roman(n).c_str());
    std::printf("\n");
    return 0;
}
`,
    }),
    ex({
        id: "e_pascal_triangle", stage: 11, status: "supported", title: "E28: Pascal's triangle",
        code: c`#include <cstdio>
#include <vector>
int main() {
    std::vector<int> row(1, 1);
    for (int i = 0; i < 7; ++i) {
        std::printf("%*s", (6 - i) * 2, "");
        for (int x : row) std::printf("%4d", x);
        std::printf("\n");
        std::vector<int> next(row.size() + 1, 1);
        for (std::size_t j = 1; j < row.size(); ++j) next[j] = row[j - 1] + row[j];
        row = next;
    }
    return 0;
}
`,
    }),
    ex({
        id: "e_sieve_vector_bool", stage: 11, status: "supported", title: "E29: Sieve of Eratosthenes with vector<bool>",
        note: "does not compile yet (no member with that name)",
        code: c`#include <cstdio>
#include <vector>
int main() {
    const int n = 200;
    std::vector<bool> prime(n + 1, true);
    prime[0] = prime[1] = false;
    for (int i = 2; i * i <= n; ++i)
        if (prime[i]) for (int j = i * i; j <= n; j += i) prime[j] = false;
    int count = 0, last = 0;
    for (int i = 0; i <= n; ++i) if (prime[i]) { ++count; last = i; }
    std::printf("%d primes, last %d\n", count, last);
    for (int i = 0; i < 30; ++i) if (prime[i]) std::printf("%d ", i);
    prime.push_back(true);
    prime[2].flip();
    std::printf("%d %d %d\n", (int)prime.size(), (bool)prime.back(), (bool)prime[2]);
    return 0;
}
`,
    }),
    ex({
        id: "e_fib_memo", stage: 11, status: "supported", title: "E30: Fibonacci with a table of known results",
        note: "compiles to invalid WebAssembly",
        code: c`#include <cstdio>
#include <vector>
class Fib {
    std::vector<long long> memo_;
public:
    Fib() : memo_{ 0, 1 } {}
    long long operator()(std::size_t n) {
        while (memo_.size() <= n) memo_.push_back(memo_[memo_.size() - 1] + memo_[memo_.size() - 2]);
        return memo_[n];
    }
    std::size_t known() const { return memo_.size(); }
};
int main() {
    Fib f;
    std::printf("%lld %lld %lld %d\n", f(10), f(90), f(50), (int)f.known());
    return 0;
}
`,
    }),
    ex({
        id: "e_bank_accounts", stage: 11, status: "supported", title: "E31: Bank accounts with inheritance and unique_ptr",
        note: "does not compile yet (call to deleted function)",
        code: c`#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>
class Account {
    std::string owner_;
protected:
    double balance_;
public:
    Account(std::string owner, double b) : owner_(std::move(owner)), balance_(b) {}
    virtual ~Account() = default;
    virtual bool withdraw(double x) { if (x > balance_) return false; balance_ -= x; return true; }
    virtual void month_end() {}
    void deposit(double x) { balance_ += x; }
    const std::string &owner() const { return owner_; }
    double balance() const { return balance_; }
};
class Savings : public Account {
    double rate_;
public:
    Savings(std::string o, double b, double r) : Account(std::move(o), b), rate_(r) {}
    void month_end() override { balance_ += balance_ * rate_ / 12; }
};
class Current : public Account {
    double limit_;
public:
    Current(std::string o, double b, double lim) : Account(std::move(o), b), limit_(lim) {}
    bool withdraw(double x) override { if (x > balance_ + limit_) return false; balance_ -= x; return true; }
};
int main() {
    std::vector<std::unique_ptr<Account>> bank;
    bank.push_back(std::make_unique<Savings>("Ngozi", 1200, 0.05));
    bank.push_back(std::make_unique<Current>("Emeka", 100, 50));
    bank.emplace_back(new Account("A customer with a long name", 10));
    for (auto &a : bank) {
        bool ok = a->withdraw(140);
        a->deposit(5);
        a->month_end();
        std::printf("%s %d %.2f\n", a->owner().c_str(), ok, a->balance());
    }
    return 0;
}
`,
    }),
    ex({
        id: "e_linear_binary_search", stage: 11, status: "supported", title: "E32: Linear and binary search compared",
        note: "does not compile yet (expected expression)",
        code: c`#include <cstdio>
#include <vector>
template <typename T> static int linear(const std::vector<T> &v, const T &key, int &steps) {
    steps = 0;
    for (std::size_t i = 0; i < v.size(); ++i) { ++steps; if (v[i] == key) return (int)i; }
    return -1;
}
template <typename T> static int binary(const std::vector<T> &v, const T &key, int &steps) {
    int lo = 0, hi = (int)v.size() - 1;
    steps = 0;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        ++steps;
        if (v[mid] == key) return mid;
        if (v[mid] < key) lo = mid + 1; else hi = mid - 1;
    }
    return -1;
}
int main() {
    std::vector<int> v;
    for (int i = 0; i < 1000; ++i) v.push_back(i * 3);
    for (int key : { 0, 1500, 2997, 4 }) {
        int s1, s2;
        int a = linear(v, key, s1), b = binary(v, key, s2);
        std::printf("%d: %d in %d, %d in %d\n", key, a, s1, b, s2);
    }
    return 0;
}
`,
    }),
    ex({
        id: "e_time_difference", stage: 11, status: "supported", title: "E33: Difference between two times",
        note: "does not compile yet (use of undeclared identifier)",
        code: c`#include <cstdio>
#include <string>
struct Time {
    int h, m, s;
    int total() const { return h * 3600 + m * 60 + s; }
    std::string str() const {
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%02d:%02d:%02d", h, m, s);
        return buf;
    }
};
static Time operator-(const Time &a, const Time &b) {
    int d = a.total() - b.total();
    if (d < 0) d += 24 * 3600;
    return Time{ d / 3600, d / 60 % 60, d % 60 };
}
static Time parse(const std::string &t) {
    return Time{ std::stoi(t.substr(0, 2)), std::stoi(t.substr(3, 2)), std::stoi(t.substr(6, 2)) };
}
int main() {
    Time a = parse("08:34:55"), b = parse("21:12:08");
    std::printf("%s %s %s\n", (b - a).str().c_str(), (a - b).str().c_str(), a.str().c_str());
    return 0;
}
`,
    }),
    ex({
        id: "e_big_factorial", stage: 11, title: "E34: Large factorials digit by digit",
        note: "does not compile yet (use of undeclared identifier)",
        code: c`#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>
static std::string factorial(int n) {
    std::vector<int> digits(1, 1);
    for (int k = 2; k <= n; ++k) {
        int carry = 0;
        for (int &d : digits) { int x = d * k + carry; d = x % 10; carry = x / 10; }
        for (; carry > 0; carry /= 10) digits.push_back(carry % 10);
    }
    std::string s(digits.size(), '0');
    std::transform(digits.rbegin(), digits.rend(), s.begin(), [](int d) { return (char)('0' + d); });
    return s;
}
int main() {
    std::printf("%s\n%s\n%d\n", factorial(20).c_str(), factorial(50).c_str(), (int)factorial(200).size());
    return 0;
}
`,
    }),
];
