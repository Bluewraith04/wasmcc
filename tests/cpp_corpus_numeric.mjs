// N series: numerical methods, with fixed inputs and results printed through the streams.
import { fileURLToPath } from "node:url";

// Zig builds libc++ for WASI without file streams; these arguments give them to the Clang reference.
export const REF_FILE_STREAMS = ["-D_LIBCPP_HAS_FILESYSTEM=1", fileURLToPath(new URL("./reference_fstream.cpp", import.meta.url))];

const c = String.raw;
const AREA = "C++ numerical methods (N series)";
const LATER = { status: "limitation", note: "needs the finished stream and number headers" };
const num = (o) => ({ lang: "cpp", area: AREA, stage: 13, status: "supported", ...o });

export const CPP_NUMERIC = [
    // ---------------------------------------------------------------- Roots of equations
    num({
        id: "n_bisection", title: "N01: Bisection method with a table of steps",
        code: c`#include <cmath>
#include <iomanip>
#include <iostream>
static double f(double x) { return x * x * x - x - 2.0; }
int main() {
    double low = 1.0, high = 2.0, mid = low;
    std::cout << std::fixed << std::setprecision(6);
    std::cout << std::setw(4) << "step" << std::setw(12) << "low" << std::setw(12) << "high" << std::setw(14) << "f(mid)" << '\n';
    for (int step = 1; high - low > 1e-5; ++step) {
        mid = (low + high) / 2.0;
        std::cout << std::setw(4) << step << std::setw(12) << low << std::setw(12) << high << std::setw(14) << f(mid) << '\n';
        if (f(low) * f(mid) <= 0.0) high = mid;
        else low = mid;
    }
    std::cout << "root " << mid << std::endl;
    return 0;
}
`,
    }),
    num({
        id: "n_false_position", title: "N02: False position method reading its interval",
        stdin: "0 1 1e-8\n",
        code: c`#include <cmath>
#include <iomanip>
#include <iostream>
static double f(double x) { return std::cos(x) - x * std::exp(x); }
int main() {
    double a, b, limit;
    if (!(std::cin >> a >> b >> limit)) { std::cout << "bad input\n"; return 1; }
    if (f(a) * f(b) > 0) { std::cout << "no change of sign\n"; return 2; }
    double x = a, before;
    int steps = 0;
    do {
        before = x;
        x = (a * f(b) - b * f(a)) / (f(b) - f(a));
        (f(a) * f(x) < 0 ? b : a) = x;
        ++steps;
    } while (std::fabs(x - before) > limit);
    std::cout << "steps " << steps << "\nroot " << std::setprecision(8) << x << "\nsmall " << std::boolalpha << (std::fabs(f(x)) < 1e-6) << '\n';
    return 0;
}
`,
    }),
    num({
        id: "n_newton_raphson", title: "N03: Newton-Raphson method for several functions",
        code: c`#include <cmath>
#include <functional>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>
struct Problem {
    std::string name;
    std::function<double(double)> f, slope;
    double start;
};
int main() {
    const std::vector<Problem> problems = {
        { "x^2-2", [](double x) { return x * x - 2; }, [](double x) { return 2 * x; }, 1.0 },
        { "x-cos(x)", [](double x) { return x - std::cos(x); }, [](double x) { return 1 + std::sin(x); }, 0.5 },
        { "e^x-3x^2", [](double x) { return std::exp(x) - 3 * x * x; }, [](double x) { return std::exp(x) - 6 * x; }, 4.0 },
        { "x^2+1", [](double x) { return x * x + 1; }, [](double x) { return 2 * x; }, 1.0 },
    };
    for (const Problem &p : problems) {
        double x = p.start;
        int steps = 0;
        bool found = false;
        while (steps < 50 && !found) {
            const double slope = p.slope(x);
            if (slope == 0.0) break;
            const double next = x - p.f(x) / slope;
            found = std::fabs(next - x) < 1e-12;
            x = next;
            ++steps;
        }
        std::cout << std::left << std::setw(10) << p.name << std::right;
        if (found) std::cout << std::setw(3) << steps << std::setw(16) << std::setprecision(10) << x << '\n';
        else std::cout << " no root\n";
    }
    return 0;
}
`,
    }),
    num({
        id: "n_secant", title: "N04: Secant method as a function template",
        code: c`#include <cmath>
#include <iomanip>
#include <iostream>
template <typename T, typename F>
T secant(F f, T x0, T x1, T limit, int &steps) {
    for (steps = 0; steps < 100; ++steps) {
        const T f0 = f(x0), f1 = f(x1);
        if (f1 == f0) break;
        const T x2 = x1 - f1 * (x1 - x0) / (f1 - f0);
        x0 = x1;
        x1 = x2;
        if (std::fabs(x1 - x0) < limit) break;
    }
    return x1;
}
int main() {
    int steps = 0;
    const double d = secant([](double x) { return x * x * x - 5 * x + 1; }, 0.0, 1.0, 1e-10, steps);
    std::cout << std::setprecision(9) << d << " in " << steps << " steps\n";
    const float f = secant([](float x) { return x * x - 10.0f; }, 3.0f, 4.0f, 1e-4f, steps);
    std::cout << std::setprecision(4) << f << '\n';
    const double s = secant([](double x) { return std::sin(x); }, 3.0, 3.5, 1e-12, steps);
    std::cout << std::scientific << std::setprecision(7) << s << std::endl;
    return 0;
}
`,
    }),
    num({
        id: "n_fixed_point", title: "N05: Fixed-point iteration, with and without Aitken's speed-up",
        code: c`#include <cmath>
#include <iomanip>
#include <iostream>
static double g(double x) { return std::sqrt(10.0 / (x + 4.0)); }
int main() {
    std::cout << std::fixed << std::setprecision(9);
    double x = 1.5;
    int plain = 0;
    for (double next = g(x); std::fabs(next - x) > 1e-10; next = g(x)) { x = next; ++plain; }
    std::cout << "plain  " << x << ' ' << plain << '\n';
    double y = 1.5;
    int fast = 0;
    for (;; ++fast) {
        const double a = g(y), b = g(a), bottom = b - 2 * a + y;
        if (std::fabs(bottom) < 1e-14) break;
        const double next = y - (a - y) * (a - y) / bottom;
        const bool done = std::fabs(next - y) < 1e-10;
        y = next;
        if (done) break;
    }
    std::cout << "aitken " << y << ' ' << (fast < plain ? "fewer" : "not fewer") << " steps\n";
    return 0;
}
`,
    }),
    num({
        ...LATER, id: "n_all_roots", title: "N06: All roots of a polynomial at once, with std::complex",
        code: c`#include <cmath>
#include <complex>
#include <iomanip>
#include <iostream>
#include <vector>
using Complex = std::complex<double>;
static Complex value(const std::vector<double> &p, Complex x) {
    Complex sum = 0;
    for (double k : p) sum = sum * x + k;
    return sum;
}
int main() {
    const std::vector<double> p = { 1, -6, 13, -14, 10, -4 };
    std::vector<Complex> roots(p.size() - 1);
    for (std::size_t i = 0; i < roots.size(); ++i) roots[i] = std::pow(Complex(0.4, 0.9), static_cast<double>(i));
    for (int round = 0; round < 200; ++round)
        for (std::size_t i = 0; i < roots.size(); ++i) {
            Complex bottom = 1;
            for (std::size_t j = 0; j < roots.size(); ++j) if (j != i) bottom *= roots[i] - roots[j];
            roots[i] -= value(p, roots[i]) / bottom;
        }
    Complex sum = 0, product = 1;
    double worst = 0;
    for (const Complex &r : roots) {
        sum += r;
        product *= r;
        worst = std::fmax(worst, std::abs(value(p, r)));
    }
    std::cout << std::fixed << std::setprecision(4) << "sum " << sum.real() << "\nproduct " << product.real() << '\n';
    std::cout << "all are roots: " << std::boolalpha << (worst < 1e-4) << '\n';
    return 0;
}
`,
    }),
    // ---------------------------------------------------------------- Linear systems
    num({
        id: "n_gauss_elimination", title: "N07: Gaussian elimination with pivoting, read from input",
        stdin: "3\n2 1 -1 8\n-3 -1 2 -11\n-2 1 2 -3\n2\n1 2 3\n2 4 6\n0\n",
        code: c`#include <cmath>
#include <iomanip>
#include <iostream>
#include <utility>
#include <vector>
using Matrix = std::vector<std::vector<double>>;
static bool solve(Matrix a, std::vector<double> &x) {
    const int n = static_cast<int>(a.size());
    for (int col = 0; col < n; ++col) {
        int best = col;
        for (int r = col + 1; r < n; ++r) if (std::fabs(a[r][col]) > std::fabs(a[best][col])) best = r;
        if (std::fabs(a[best][col]) < 1e-12) return false;
        std::swap(a[col], a[best]);
        for (int r = col + 1; r < n; ++r) {
            const double k = a[r][col] / a[col][col];
            for (int j = col; j <= n; ++j) a[r][j] -= k * a[col][j];
        }
    }
    x.assign(n, 0.0);
    for (int r = n - 1; r >= 0; --r) {
        x[r] = a[r][n];
        for (int j = r + 1; j < n; ++j) x[r] -= a[r][j] * x[j];
        x[r] /= a[r][r];
    }
    return true;
}
int main() {
    int n;
    while (std::cin >> n && n > 0) {
        Matrix a(n, std::vector<double>(n + 1));
        for (auto &row : a) for (double &v : row) std::cin >> v;
        std::vector<double> x;
        if (!solve(a, x)) { std::cout << "no single solution\n"; continue; }
        for (int i = 0; i < n; ++i) std::cout << 'x' << i + 1 << " = " << std::fixed << std::setprecision(3) << x[i] << (i + 1 < n ? ", " : "\n");
    }
    return 0;
}
`,
    }),
    num({
        id: "n_gauss_jordan_inverse", title: "N08: Matrix inverse and determinant by Gauss-Jordan elimination",
        code: c`#include <array>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <utility>
constexpr int N = 3;
using Matrix = std::array<std::array<double, N>, N>;
static std::ostream &operator<<(std::ostream &out, const Matrix &m) {
    for (const auto &row : m) {
        for (double v : row) out << std::setw(9) << (std::fabs(v) < 5e-5 ? 0.0 : v);
        out << '\n';
    }
    return out;
}
static double invert(Matrix a, Matrix &inv) {
    double det = 1.0;
    for (int i = 0; i < N; ++i) for (int j = 0; j < N; ++j) inv[i][j] = i == j;
    for (int c = 0; c < N; ++c) {
        int best = c;
        for (int r = c + 1; r < N; ++r) if (std::fabs(a[r][c]) > std::fabs(a[best][c])) best = r;
        if (a[best][c] == 0.0) return 0.0;
        if (best != c) { std::swap(a[c], a[best]); std::swap(inv[c], inv[best]); det = -det; }
        const double p = a[c][c];
        det *= p;
        for (int j = 0; j < N; ++j) { a[c][j] /= p; inv[c][j] /= p; }
        for (int r = 0; r < N; ++r) {
            if (r == c) continue;
            const double k = a[r][c];
            for (int j = 0; j < N; ++j) { a[r][j] -= k * a[c][j]; inv[r][j] -= k * inv[c][j]; }
        }
    }
    return det;
}
int main() {
    const Matrix a = {{ { 4, 7, 2 }, { 3, 6, 1 }, { 2, 5, 3 } }};
    Matrix inv{}, check{};
    const double det = invert(a, inv);
    for (int i = 0; i < N; ++i) for (int j = 0; j < N; ++j) for (int k = 0; k < N; ++k) check[i][j] += a[i][k] * inv[k][j];
    std::cout << std::fixed << std::setprecision(4) << "det " << det << '\n' << inv << "check\n" << check;
    return 0;
}
`,
    }),
    num({
        ...LATER, id: "n_jacobi", title: "N09: Jacobi iteration with std::valarray",
        code: c`#include <iomanip>
#include <iostream>
#include <valarray>
int main() {
    const std::valarray<double> rows[] = { { 10, -1, 2, 0 }, { -1, 11, -1, 3 }, { 2, -1, 10, -1 }, { 0, 3, -1, 8 } };
    const std::valarray<double> b = { 6, 25, -11, 15 };
    std::valarray<double> x(0.0, 4), next(4);
    int steps = 0;
    double change = 1.0;
    std::cout << std::fixed;
    while (change > 1e-6) {
        for (std::size_t i = 0; i < 4; ++i) next[i] = (b[i] - (rows[i] * x).sum() + rows[i][i] * x[i]) / rows[i][i];
        change = std::abs(next - x).max();
        x = next;
        if (++steps <= 3) {
            std::cout << steps << ':';
            for (double v : x) std::cout << ' ' << std::setprecision(4) << v;
            std::cout << '\n';
        }
    }
    std::cout << steps << " steps:";
    for (double v : x) std::cout << ' ' << std::setprecision(5) << v;
    std::cout << '\n';
    return 0;
}
`,
    }),
    num({
        id: "n_gauss_seidel", title: "N10: Gauss-Seidel iteration compared for several factors",
        code: c`#include <cmath>
#include <iomanip>
#include <iostream>
#include <vector>
static int relax(double w, std::vector<double> &x) {
    static const double a[3][3] = { { 4, -1, 0 }, { -1, 4, -1 }, { 0, -1, 4 } };
    static const double b[3] = { 2, 4, 10 };
    x.assign(3, 0.0);
    for (int step = 1; step <= 500; ++step) {
        double worst = 0.0;
        for (int i = 0; i < 3; ++i) {
            double sum = b[i];
            for (int j = 0; j < 3; ++j) if (j != i) sum -= a[i][j] * x[j];
            const double value = (1 - w) * x[i] + w * sum / a[i][i];
            worst = std::fmax(worst, std::fabs(value - x[i]));
            x[i] = value;
        }
        if (worst < 1e-9) return step;
    }
    return -1;
}
int main() {
    std::vector<double> x;
    std::cout << "    w steps       x1       x2       x3\n";
    for (double w = 0.8; w < 1.45; w += 0.2) {
        const int steps = relax(w, x);
        std::cout << std::setw(5) << std::setprecision(2) << std::fixed << w << std::setw(6) << steps << std::setprecision(4);
        for (double v : x) std::cout << std::setw(9) << v;
        std::cout << '\n';
    }
    return 0;
}
`,
    }),
    num({
        id: "n_lu_cholesky", title: "N11: LU and Cholesky decomposition",
        code: c`#include <cmath>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>
class Matrix {
    int n_;
    std::vector<double> v_;
public:
    explicit Matrix(int n) : n_(n), v_(n * n) {}
    Matrix(int n, std::initializer_list<double> v) : n_(n), v_(v) {}
    int size() const { return n_; }
    double &operator()(int r, int c) { return v_[r * n_ + c]; }
    double operator()(int r, int c) const { return v_[r * n_ + c]; }
    void print(std::ostream &out, const std::string &name) const {
        out << name << ":\n";
        for (int r = 0; r < n_; ++r) {
            for (int c = 0; c < n_; ++c) out << std::setw(8) << (*this)(r, c);
            out << '\n';
        }
    }
};
int main() {
    const Matrix a(3, { 4, 12, -16, 12, 37, -43, -16, -43, 98 });
    const int n = a.size();
    Matrix lower(n), upper(n), root(n);
    for (int i = 0; i < n; ++i) {
        lower(i, i) = 1;
        for (int j = i; j < n; ++j) {
            upper(i, j) = a(i, j);
            for (int k = 0; k < i; ++k) upper(i, j) -= lower(i, k) * upper(k, j);
        }
        for (int j = i + 1; j < n; ++j) {
            lower(j, i) = a(j, i);
            for (int k = 0; k < i; ++k) lower(j, i) -= lower(j, k) * upper(k, i);
            lower(j, i) /= upper(i, i);
        }
    }
    for (int i = 0; i < n; ++i)
        for (int j = 0; j <= i; ++j) {
            double sum = a(i, j);
            for (int k = 0; k < j; ++k) sum -= root(i, k) * root(j, k);
            root(i, j) = i == j ? std::sqrt(sum) : sum / root(j, j);
        }
    std::cout << std::fixed << std::setprecision(2);
    lower.print(std::cout, "L");
    upper.print(std::cout, "U");
    root.print(std::cout, "Cholesky");
    std::cout << "det " << upper(0, 0) * upper(1, 1) * upper(2, 2) << '\n';
    return 0;
}
`,
    }),
    num({
        id: "n_thomas", title: "N12: Tridiagonal system (Thomas algorithm)",
        code: c`#include <iomanip>
#include <iostream>
#include <vector>
int main() {
    const int n = 6;
    std::vector<double> low(n, -1.0), mid(n, 2.0), up(n, -1.0), right(n);
    for (int i = 0; i < n; ++i) right[i] = i == 0 || i == n - 1 ? 1.0 : 0.5 * i;
    std::vector<double> d = right, m = mid;
    for (int i = 1; i < n; ++i) {
        const double k = low[i] / m[i - 1];
        m[i] -= k * up[i - 1];
        d[i] -= k * d[i - 1];
    }
    std::vector<double> x(n);
    x[n - 1] = d[n - 1] / m[n - 1];
    for (int i = n - 2; i >= 0; --i) x[i] = (d[i] - up[i] * x[i + 1]) / m[i];
    std::cout << std::showpoint << std::setprecision(5);
    for (int i = 0; i < n; ++i) {
        double left = mid[i] * x[i];
        if (i > 0) left += low[i] * x[i - 1];
        if (i + 1 < n) left += up[i] * x[i + 1];
        std::cout << std::setw(10) << x[i] << std::setw(10) << left << std::setw(10) << right[i] << '\n';
    }
    return 0;
}
`,
    }),
    num({
        id: "n_power_method", title: "N13: Largest eigenvalue and its vector by the power method",
        code: c`#include <cmath>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <vector>
using Vec = std::vector<double>;
static double dot(const Vec &a, const Vec &b) { return std::inner_product(a.begin(), a.end(), b.begin(), 0.0); }
int main() {
    const std::vector<Vec> a = { { 2, -1, 0 }, { -1, 2, -1 }, { 0, -1, 2 } };
    Vec v = { 1, 0.5, 0.25 };
    double value = 0, before = 1;
    int steps = 0;
    while (std::fabs(value - before) > 1e-12 && steps < 1000) {
        Vec next;
        for (const Vec &row : a) next.push_back(dot(row, v));
        const double length = std::sqrt(dot(next, next));
        for (double &x : next) x /= length;
        before = value;
        Vec product;
        for (const Vec &row : a) product.push_back(dot(row, next));
        value = dot(next, product);
        v = next;
        ++steps;
    }
    std::cout << std::setprecision(8) << "value " << value << " expected " << 2 + std::sqrt(2.0) << '\n';
    std::cout << std::fixed << std::setprecision(4) << std::showpos;
    for (double x : v) std::cout << x / v[0] << ' ';
    std::cout << std::noshowpos << (steps < 1000 ? "settled" : "not settled") << '\n';
    return 0;
}
`,
    }),
    // ---------------------------------------------------------------- Interpolation and fitting
    num({
        id: "n_lagrange", title: "N14: Lagrange interpolation from points in a string stream",
        code: c`#include <iomanip>
#include <iostream>
#include <sstream>
#include <utility>
#include <vector>
int main() {
    std::istringstream in("5 150\n7 392\n11 1452\n13 2366\n17 5202\n");
    std::vector<std::pair<double, double>> points;
    for (double x, y; in >> x >> y;) points.emplace_back(x, y);
    std::cout << points.size() << " points\n";
    for (double at : { 5.0, 9.0, 10.5, 17.0 }) {
        double sum = 0.0;
        for (const auto &[xi, yi] : points) {
            double term = yi;
            for (const auto &other : points) if (other.first != xi) term *= (at - other.first) / (xi - other.first);
            sum += term;
        }
        std::cout << "f(" << at << ") = " << std::fixed << std::setprecision(4) << sum << std::defaultfloat << std::setprecision(6) << '\n';
    }
    return 0;
}
`,
    }),
    num({
        id: "n_newton_differences", title: "N15: Newton's forward and divided differences",
        code: c`#include <iomanip>
#include <iostream>
#include <vector>
int main() {
    const std::vector<double> x = { 45, 50, 55, 60 }, y = { 0.7071, 0.7660, 0.8192, 0.8660 };
    const std::size_t n = x.size();
    std::vector<std::vector<double>> table(n);
    table[0] = y;
    for (std::size_t k = 1; k < n; ++k)
        for (std::size_t i = 0; i + k < n; ++i) table[k].push_back(table[k - 1][i + 1] - table[k - 1][i]);
    std::cout << std::fixed << std::setprecision(4);
    for (std::size_t i = 0; i < n; ++i) {
        std::cout << std::setw(8) << x[i];
        for (std::size_t k = 0; i + k < n; ++k) std::cout << std::setw(10) << table[k][i];
        std::cout << '\n';
    }
    const double at = 52, u = (at - x[0]) / (x[1] - x[0]);
    double sum = y[0], factor = 1;
    for (std::size_t k = 1; k < n; ++k) {
        factor *= (u - (k - 1)) / k;
        sum += factor * table[k][0];
    }
    std::vector<double> d = y;
    for (std::size_t k = 1; k < n; ++k) for (std::size_t i = n - 1; i >= k; --i) d[i] = (d[i] - d[i - 1]) / (x[i] - x[i - k]);
    double nested = d[n - 1];
    for (std::size_t i = n - 1; i-- > 0;) nested = nested * (at - x[i]) + d[i];
    std::cout << "forward " << std::setprecision(6) << sum << "\ndivided " << nested << '\n';
    return 0;
}
`,
    }),
    num({
        id: "n_linear_regression", title: "N16: Straight-line fit with the correlation, read until the end of input",
        stdin: "1 2.1\n2 3.9\n3 6.2\n4 7.8\n5 10.1\nend\n",
        code: c`#include <cmath>
#include <iomanip>
#include <iostream>
int main() {
    double sx = 0, sy = 0, sxx = 0, sxy = 0, syy = 0, x, y;
    int n = 0;
    while (std::cin >> x >> y) {
        sx += x; sy += y; sxx += x * x; sxy += x * y; syy += y * y;
        ++n;
    }
    std::cout << n << " points, stopped at end of input: " << std::boolalpha << std::cin.eof() << '\n';
    const double slope = (n * sxy - sx * sy) / (n * sxx - sx * sx);
    const double start = (sy - slope * sx) / n;
    const double r = (n * sxy - sx * sy) / std::sqrt((n * sxx - sx * sx) * (n * syy - sy * sy));
    std::cout << std::fixed << std::setprecision(4) << "y = " << slope << "x " << std::showpos << start << std::noshowpos << "\nr = " << r << '\n';
    return 0;
}
`,
    }),
    num({
        id: "n_polynomial_fit", title: "N17: Least-squares polynomial and exponential fits",
        code: c`#include <cmath>
#include <iomanip>
#include <iostream>
#include <vector>
static std::vector<double> fit(const std::vector<double> &x, const std::vector<double> &y, int degree) {
    const int n = degree + 1;
    std::vector<std::vector<double>> a(n, std::vector<double>(n + 1));
    for (std::size_t p = 0; p < x.size(); ++p)
        for (int i = 0; i < n; ++i) {
            for (int j = 0; j < n; ++j) a[i][j] += std::pow(x[p], i + j);
            a[i][n] += y[p] * std::pow(x[p], i);
        }
    for (int c = 0; c < n; ++c)
        for (int r = 0; r < n; ++r) {
            if (r == c) continue;
            const double k = a[r][c] / a[c][c];
            for (int j = c; j <= n; ++j) a[r][j] -= k * a[c][j];
        }
    std::vector<double> out;
    for (int i = 0; i < n; ++i) out.push_back(a[i][n] / a[i][i]);
    return out;
}
int main() {
    const std::vector<double> x = { 0, 1, 2, 3, 4 }, y = { 1.1, 1.9, 5.2, 9.8, 17.1 };
    std::cout << std::fixed << std::setprecision(5);
    for (int degree = 1; degree <= 3; ++degree) {
        const auto p = fit(x, y, degree);
        double error = 0;
        for (std::size_t i = 0; i < x.size(); ++i) {
            double v = 0;
            for (std::size_t k = p.size(); k-- > 0;) v = v * x[i] + p[k];
            error += (v - y[i]) * (v - y[i]);
        }
        std::cout << degree << ':';
        for (double k : p) std::cout << ' ' << std::setw(9) << k;
        std::cout << "  error " << error << '\n';
    }
    std::vector<double> logs;
    for (double v : y) logs.push_back(std::log(v));
    const auto e = fit(x, logs, 1);
    std::cout << "y = " << std::exp(e[0]) << " * e^(" << e[1] << "x)\n";
    return 0;
}
`,
    }),
    num({
        id: "n_cubic_spline", title: "N18: Natural cubic spline class",
        code: c`#include <algorithm>
#include <iomanip>
#include <iostream>
#include <vector>
class Spline {
    std::vector<double> x_, y_, bend_;
public:
    Spline(std::vector<double> x, std::vector<double> y) : x_(std::move(x)), y_(std::move(y)), bend_(x_.size()) {
        const std::size_t n = x_.size();
        std::vector<double> u(n);
        for (std::size_t i = 1; i + 1 < n; ++i) {
            const double share = (x_[i] - x_[i - 1]) / (x_[i + 1] - x_[i - 1]);
            const double p = share * bend_[i - 1] + 2.0;
            bend_[i] = (share - 1.0) / p;
            const double jump = (y_[i + 1] - y_[i]) / (x_[i + 1] - x_[i]) - (y_[i] - y_[i - 1]) / (x_[i] - x_[i - 1]);
            u[i] = (6.0 * jump / (x_[i + 1] - x_[i - 1]) - share * u[i - 1]) / p;
        }
        bend_[n - 1] = 0;
        for (std::size_t i = n - 1; i-- > 0;) bend_[i] = bend_[i] * bend_[i + 1] + u[i];
    }
    double operator()(double at) const {
        std::size_t hi = std::upper_bound(x_.begin(), x_.end(), at) - x_.begin();
        hi = std::clamp<std::size_t>(hi, 1, x_.size() - 1);
        const double h = x_[hi] - x_[hi - 1], a = (x_[hi] - at) / h, b = 1 - a;
        return a * y_[hi - 1] + b * y_[hi] + ((a * a * a - a) * bend_[hi - 1] + (b * b * b - b) * bend_[hi]) * h * h / 6.0;
    }
};
int main() {
    const Spline s({ 0, 1, 2.5, 4, 5 }, { 0, 2, 1, 3, 2.5 });
    std::cout << std::fixed;
    for (double x = 0; x <= 5.0; x += 0.5)
        std::cout << std::setprecision(1) << x << std::setw(10) << std::setprecision(5) << s(x) << ' ' << std::string(static_cast<std::size_t>(s(x) * 5 + 0.5), '*') << '\n';
    return 0;
}
`,
    }),
    // ---------------------------------------------------------------- Differentiation and integration
    num({
        id: "n_derivatives", title: "N19: Numerical derivatives and Richardson extrapolation",
        code: c`#include <cmath>
#include <iomanip>
#include <iostream>
static double f(double x) { return std::exp(x) * std::sin(x); }
static double central(double x, double h) { return (f(x + h) - f(x - h)) / (2 * h); }
int main() {
    const double x = 1.0, exact = std::exp(x) * (std::sin(x) + std::cos(x));
    std::cout << "exact " << std::setprecision(9) << exact << '\n';
    std::cout << std::setw(8) << "h" << std::setw(12) << "forward" << std::setw(12) << "central" << std::setw(12) << "better" << '\n';
    for (double h = 0.4; h > 0.02; h /= 2) {
        const double forward = (f(x + h) - f(x)) / h, better = (4 * central(x, h / 2) - central(x, h)) / 3;
        std::cout << std::defaultfloat << std::setprecision(4) << std::setw(8) << h << std::scientific << std::setprecision(3)
                  << std::setw(12) << std::fabs(forward - exact) << std::setw(12) << std::fabs(central(x, h) - exact)
                  << std::setw(12) << std::fabs(better - exact) << '\n';
    }
    const double second = (f(x + 1e-3) - 2 * f(x) + f(x - 1e-3)) / 1e-6;
    std::cout << std::fixed << std::setprecision(4) << second << '\n';
    return 0;
}
`,
    }),
    num({
        id: "n_trapezoid_simpson", title: "N20: Trapezoidal rule and Simpson's 1/3 and 3/8 rules",
        code: c`#include <cmath>
#include <iomanip>
#include <iostream>
typedef double (*Function)(double);
static double bell(double x) { return std::exp(-x * x); }
static double slope(double x) { return 1.0 / (1.0 + x); }
static double trapezoid(Function f, double a, double b, int n) {
    const double h = (b - a) / n;
    double sum = (f(a) + f(b)) / 2;
    for (int i = 1; i < n; ++i) sum += f(a + i * h);
    return sum * h;
}
static double simpson13(Function f, double a, double b, int n) {
    const double h = (b - a) / n;
    double sum = f(a) + f(b);
    for (int i = 1; i < n; ++i) sum += (i % 2 ? 4 : 2) * f(a + i * h);
    return sum * h / 3;
}
static double simpson38(Function f, double a, double b, int n) {
    const double h = (b - a) / n;
    double sum = f(a) + f(b);
    for (int i = 1; i < n; ++i) sum += (i % 3 ? 3 : 2) * f(a + i * h);
    return sum * 3 * h / 8;
}
int main() {
    std::cout << std::right << std::setfill('.') << std::fixed << std::setprecision(8);
    const struct { const char *name; Function f; } all[] = { { "bell", bell }, { "slope", slope } };
    for (const auto &one : all)
        for (int n = 6; n <= 24; n *= 2)
            std::cout << std::left << std::setw(8) << one.name << std::right << std::setw(4) << n
                      << std::setw(14) << trapezoid(one.f, 0, 1, n) << std::setw(14) << simpson13(one.f, 0, 1, n)
                      << std::setw(14) << simpson38(one.f, 0, 1, n) << '\n';
    std::cout << "ln 2 " << std::log(2.0) << '\n';
    return 0;
}
`,
    }),
    num({
        id: "n_romberg_gauss", title: "N21: Romberg integration and Gauss-Legendre quadrature",
        code: c`#include <cmath>
#include <iomanip>
#include <iostream>
#include <vector>
int main() {
    auto f = [](double x) { return x * std::exp(-x); };
    const double a = 0, b = 2, exact = 1 - 3 * std::exp(-2.0);
    std::vector<std::vector<double>> r;
    double h = b - a;
    r.push_back({ h * (f(a) + f(b)) / 2 });
    for (int i = 1; i < 6; ++i) {
        h /= 2;
        double sum = 0;
        for (int k = 1; k < (1 << i); k += 2) sum += f(a + k * h);
        r.push_back({ r[i - 1][0] / 2 + h * sum });
        double power = 1;
        for (int j = 1; j <= i; ++j) {
            power *= 4;
            r[i].push_back((power * r[i][j - 1] - r[i - 1][j - 1]) / (power - 1));
        }
    }
    std::cout << std::fixed << std::setprecision(7);
    for (const auto &row : r) {
        for (double v : row) std::cout << v << ' ';
        std::cout << '\n';
    }
    const double nodes[] = { 0.0, 0.5384693101056831, 0.9061798459386640 };
    const double weights[] = { 0.5688888888888889, 0.4786286704993665, 0.2369268850561891 };
    double sum = weights[0] * f(1.0);
    for (int i = 1; i < 3; ++i) sum += weights[i] * (f(1.0 - nodes[i]) + f(1.0 + nodes[i]));
    std::cout << "gauss " << sum << " exact " << exact << '\n';
    return 0;
}
`,
    }),
    num({
        ...LATER, id: "n_monte_carlo", title: "N22: Monte Carlo estimates with std::mt19937",
        code: c`#include <cmath>
#include <iomanip>
#include <iostream>
#include <random>
int main() {
    std::mt19937 engine(12345);
    auto unit = [&engine] { return engine() / 4294967296.0; };
    std::cout << std::fixed;
    for (int n : { 100, 1000, 10000, 100000 }) {
        int inside = 0;
        double area = 0;
        for (int i = 0; i < n; ++i) {
            const double x = unit(), y = unit();
            inside += x * x + y * y <= 1.0;
            area += std::sqrt(x);
        }
        const double pi = 4.0 * inside / n;
        std::cout << std::setw(7) << n << ' ' << std::setprecision(4) << pi << ' ' << std::setprecision(5) << area / n
                  << (std::fabs(pi - 3.14159) < 10 / std::sqrt(n) ? " ok" : " far off") << '\n';
    }
    return 0;
}
`,
    }),
    // ---------------------------------------------------------------- Differential equations
    num({
        id: "n_euler", title: "N23: Euler and improved Euler methods, written to a file and read back",
        refArgs: REF_FILE_STREAMS,
        code: c`#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>
static double slope(double x, double y) { return x + y; }
int main() {
    {
        std::ofstream out("euler.txt");
        if (!out) { std::cout << "cannot write\n"; return 1; }
        out << std::fixed << std::setprecision(6);
        double plain = 1, better = 1;
        const double h = 0.1;
        for (int i = 0; i <= 10; ++i) {
            const double x = i * h;
            out << x << ' ' << plain << ' ' << better << ' ' << 2 * std::exp(x) - x - 1 << '\n';
            plain += h * slope(x, plain);
            const double guess = better + h * slope(x, better);
            better += h * (slope(x, better) + slope(x + h, guess)) / 2;
        }
    }
    std::ifstream in("euler.txt");
    double x, plain, better, exact, worst_plain = 0, worst_better = 0;
    int rows = 0;
    while (in >> x >> plain >> better >> exact) {
        worst_plain = std::fmax(worst_plain, std::fabs(plain - exact));
        worst_better = std::fmax(worst_better, std::fabs(better - exact));
        ++rows;
    }
    std::cout << rows << " rows, last x " << x << ", worst " << worst_plain << " and " << worst_better << '\n';
    in.close();
    in.open("euler.txt");
    std::string line;
    for (int i = 0; i < 3 && std::getline(in, line); ++i) std::cout << line << '\n';
    return 0;
}
`,
    }),
    num({
        id: "n_runge_kutta", title: "N24: Fourth-order Runge-Kutta for a single equation and a system",
        code: c`#include <array>
#include <cmath>
#include <iomanip>
#include <iostream>
template <std::size_t N, typename F>
std::array<double, N> step(F f, double t, const std::array<double, N> &y, double h) {
    using State = std::array<double, N>;
    auto along = [&y](const State &k, double by) {
        State s = y;
        for (std::size_t i = 0; i < N; ++i) s[i] += k[i] * by;
        return s;
    };
    const State k1 = f(t, y), k2 = f(t + h / 2, along(k1, h / 2)), k3 = f(t + h / 2, along(k2, h / 2)), k4 = f(t + h, along(k3, h));
    State next = y;
    for (std::size_t i = 0; i < N; ++i) next[i] += h * (k1[i] + 2 * k2[i] + 2 * k3[i] + k4[i]) / 6;
    return next;
}
int main() {
    std::cout << std::fixed << std::setprecision(6);
    std::array<double, 1> y = { 0.5 };
    for (int i = 0; i < 4; ++i) {
        y = step<1>([](double t, const std::array<double, 1> &s) { return std::array<double, 1>{ s[0] - t * t + 1 }; }, i * 0.5, y, 0.5);
        const double t = (i + 1) * 0.5;
        std::cout << std::setprecision(1) << t << std::setprecision(6) << std::setw(10) << y[0] << std::setw(10) << (t + 1) * (t + 1) - 0.5 * std::exp(t) << '\n';
    }
    std::array<double, 2> swing = { 1.0, 0.0 };
    double lowest = 1.0;
    for (int i = 0; i < 628; ++i) {
        swing = step<2>([](double, const std::array<double, 2> &s) { return std::array<double, 2>{ s[1], -s[0] }; }, i * 0.01, swing, 0.01);
        lowest = std::fmin(lowest, swing[0]);
    }
    std::cout << "after one turn " << swing[0] << ' ' << swing[1] << ", lowest " << lowest << '\n';
    std::cout << "energy " << swing[0] * swing[0] + swing[1] * swing[1] << '\n';
    return 0;
}
`,
    }),
    num({
        id: "n_heat_equation", title: "N25: Heat equation by finite differences, drawn with characters",
        code: c`#include <algorithm>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>
int main() {
    const int n = 21;
    const double r = 0.4;
    std::vector<double> u(n, 0.0);
    for (int i = 0; i < n; ++i) u[i] = i > 6 && i < 14 ? 100.0 : 0.0;
    const std::string shades = " .:-=+*#%@";
    for (int step = 0; step <= 100; ++step) {
        if (step % 25 == 0) {
            std::cout << std::setw(4) << step << " |";
            for (double v : u) std::cout << shades[std::min<std::size_t>(shades.size() - 1, static_cast<std::size_t>(v / 10))];
            std::cout << "| " << std::fixed << std::setprecision(3) << std::setw(7) << *std::max_element(u.begin(), u.end()) << std::endl;
        }
        std::vector<double> next = u;
        for (int i = 1; i + 1 < n; ++i) next[i] = u[i] + r * (u[i - 1] - 2 * u[i] + u[i + 1]);
        u.swap(next);
    }
    return 0;
}
`,
    }),
    num({
        ...LATER, id: "n_fourier", title: "N26: Fast Fourier transform with std::complex, forward and back",
        code: c`#include <cmath>
#include <complex>
#include <iomanip>
#include <iostream>
#include <vector>
using Complex = std::complex<double>;
static void transform(std::vector<Complex> &a, bool back) {
    const std::size_t n = a.size();
    if (n == 1) return;
    std::vector<Complex> even(n / 2), odd(n / 2);
    for (std::size_t i = 0; i < n / 2; ++i) { even[i] = a[2 * i]; odd[i] = a[2 * i + 1]; }
    transform(even, back);
    transform(odd, back);
    const double turn = (back ? 2 : -2) * std::acos(-1.0) / n;
    for (std::size_t k = 0; k < n / 2; ++k) {
        const Complex t = std::polar(1.0, turn * k) * odd[k];
        a[k] = even[k] + t;
        a[k + n / 2] = even[k] - t;
    }
}
int main() {
    const std::size_t n = 16;
    std::vector<Complex> a(n);
    for (std::size_t i = 0; i < n; ++i) a[i] = 1.0 + 3.0 * std::cos(2 * std::acos(-1.0) * 2 * i / n) + 0.5 * std::sin(2 * std::acos(-1.0) * 5 * i / n);
    const std::vector<Complex> start = a;
    transform(a, false);
    std::cout << std::fixed << std::setprecision(3);
    for (std::size_t k = 0; k <= n / 2; ++k) std::cout << k << ' ' << std::abs(a[k]) << '\n';
    transform(a, true);
    double worst = 0;
    for (std::size_t i = 0; i < n; ++i) worst = std::fmax(worst, std::abs(a[i] / static_cast<double>(n) - start[i]));
    std::cout << (worst < 1e-12 ? "same" : "changed") << ' ' << Complex(1.5, -2) * Complex(0, 1) << '\n';
    return 0;
}
`,
    }),
];
