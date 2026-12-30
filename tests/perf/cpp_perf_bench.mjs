import fs from "node:fs";
import path from "node:path";
import { spawnSync } from "node:child_process";
import { EXE_EXT } from "../../scripts/paths.mjs";

/** Each program defines "unsigned work()", which returns a checksum of what it did. */
const WORKLOADS = {
    sort: `
#include <algorithm>
#include <vector>
struct Item { int key; double weight; };
unsigned work() {
    std::vector<int> v(50000);
    unsigned x = 12345;
    for (int& e : v) { x = x * 1103515245u + 12345u; e = (int)(x >> 8); }
    std::vector<Item> items;
    for (int i = 0; i < 20000; ++i) items.push_back({ v[i] % 1000, i * 0.5 });
    std::sort(v.begin(), v.end());
    std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.key < b.key; });
    unsigned sum = 0;
    for (std::size_t i = 0; i < v.size(); i += 7) sum = sum * 31 + (unsigned)v[i];
    for (const Item& it : items) sum = sum * 31 + (unsigned)it.weight;
    for (int i = 0; i < 20000; ++i) sum += std::binary_search(v.begin(), v.end(), i * 419);
    return sum;
}`,
    map: `
#include <map>
#include <unordered_map>
unsigned work() {
    std::map<int, int> tree;
    std::unordered_map<int, int> table;
    unsigned x = 99, sum = 0;
    for (int i = 0; i < 30000; ++i) {
        x = x * 1103515245u + 12345u;
        const int key = (int)(x >> 12) % 8000;
        tree[key] += i;
        ++table[key];
        if (i % 5 == 0) tree.erase(key + 1);
    }
    for (int i = 0; i < 8000; ++i) {
        auto it = tree.find(i);
        if (it != tree.end()) sum += (unsigned)it->second;
        auto at = table.find(i);
        if (at != table.end()) sum = sum * 3 + (unsigned)at->second;
    }
    for (const auto& [key, value] : tree) sum = sum * 31 + (unsigned)(key ^ value);
    return sum;
}`,
    string_building: `
#include <sstream>
#include <string>
#include <vector>
unsigned work() {
    std::string text;
    for (int i = 0; i < 8000; ++i) {
        text += "item ";
        text += std::to_string(i * 37);
        text.push_back(i % 9 == 0 ? '\\n' : ' ');
    }
    std::vector<std::string> words;
    for (std::size_t at = 0; at < text.size();) {
        std::size_t end = text.find(' ', at);
        if (end == std::string::npos) end = text.size();
        words.push_back(text.substr(at, end - at));
        at = end + 1;
    }
    std::ostringstream out;
    for (std::size_t i = 0; i < words.size(); i += 4) out << words[i] << ':' << i << ';';
    unsigned sum = (unsigned)words.size();
    for (char c : out.str()) sum = sum * 31 + (unsigned char)c;
    return sum;
}`,
    matrix: `
#include <array>
#include <vector>
template <typename T> class Matrix {
public:
    Matrix(int rows, int cols) : rows_(rows), cols_(cols), data_((std::size_t)(rows * cols)) {}
    T& operator()(int r, int c) { return data_[(std::size_t)(r * cols_ + c)]; }
    const T& operator()(int r, int c) const { return data_[(std::size_t)(r * cols_ + c)]; }
    int rows() const { return rows_; }
    int cols() const { return cols_; }
    friend Matrix operator*(const Matrix& a, const Matrix& b) {
        Matrix out(a.rows(), b.cols());
        for (int i = 0; i < a.rows(); ++i)
            for (int k = 0; k < a.cols(); ++k)
                for (int j = 0; j < b.cols(); ++j) out(i, j) += a(i, k) * b(k, j);
        return out;
    }
private:
    int rows_, cols_;
    std::vector<T> data_;
};
using Mat4 = std::array<std::array<float, 4>, 4>;
static Mat4 mul(const Mat4& a, const Mat4& b) {
    Mat4 r{};
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            for (int k = 0; k < 4; ++k) r[i][j] += a[i][k] * b[k][j];
    return r;
}
unsigned work() {
    Matrix<double> a(90, 90), b(90, 90);
    for (int i = 0; i < 90; ++i)
        for (int j = 0; j < 90; ++j) { a(i, j) = i + j; b(i, j) = i - j; }
    const Matrix<double> c = a * b;
    unsigned sum = 0;
    for (int i = 0; i < 90; ++i) sum = sum * 31 + (unsigned)(long long)c(i, 89 - i);
    Mat4 turn{}, all{};
    for (int i = 0; i < 4; ++i) { turn[i][(i + 1) % 4] = 1.0f; all[i][i] = (float)(i + 1); }
    for (int i = 0; i < 5000; ++i) all = mul(all, turn);
    for (const auto& row : all) for (float f : row) sum = sum * 31 + (unsigned)f;
    return sum;
}`,
};

/** Runs the work for 0.2 s to warm up, then times five rounds of 0.1 s and prints the fastest one, which other programs disturb least. */
const MAIN = `
#include <algorithm>
#include <chrono>
#include <cstdio>
static double round_ms(double least, unsigned& sum) {
    using clock = std::chrono::steady_clock;
    unsigned (*volatile run)() = work;
    const clock::time_point start = clock::now();
    double ms = 0;
    int count = 0;
    do {
        sum = run();
        ++count;
        ms = std::chrono::duration<double, std::milli>(clock::now() - start).count();
    } while (ms < least);
    return ms / count;
}
int main() {
    unsigned sum = 0;
    double times[5];
    round_ms(200, sum);
    for (double& t : times) t = round_ms(100, sum);
    std::sort(times, times + 5);
    std::printf("%.4f %u\\n", times[0], sum);
}
`;

/** Compares C++ programs with the same programs built natively by Clang at -O2; returns the ratios. */
export function runCppPerfBench({ WASMICCPP, OUT_DIR, fail }) {
    const dir = path.join(OUT_DIR, "cpp_perf");
    fs.mkdirSync(dir, { recursive: true });
    const ratios = [];
    for (const [name, work] of Object.entries(WORKLOADS)) {
        const src = path.join(dir, `${name}.cpp`), wasm = path.join(dir, `${name}.wasm`), exe = path.join(dir, `${name}_native${EXE_EXT}`);
        fs.writeFileSync(src, `${work}\n${MAIN}`, "utf8");
        const ours = spawnSync(WASMICCPP, [src, "--sysroot", path.resolve("build/dist/sysroot"), "-o", wasm], { encoding: "utf8" });
        if (ours.status !== 0) { fail(`cpp_perf ${name}: compile failed:\n${ours.stderr}`); continue; }
        const ref = spawnSync("zig", ["c++", "-std=c++17", "-O2", "-mcpu=baseline", src, "-o", exe], { encoding: "utf8" });
        if (ref.status !== 0) { fail(`cpp_perf ${name}: zig c++ failed:\n${ref.stderr}`); continue; }
        const a = spawnSync("node", ["--no-warnings", "platform/host_abi/wasmicc_run.mjs", wasm], { encoding: "utf8" });
        const b = spawnSync(exe, [], { encoding: "utf8" });
        const [ms, sum] = a.stdout.trim().split(" "), [refMs, refSum] = b.stdout.trim().split(" ");
        if (a.status !== 0 || b.status !== 0 || sum !== refSum || !(ms > 0) || !(refMs > 0)) {
            fail(`cpp_perf ${name}: got ${JSON.stringify(a.stdout + a.stderr)}, native ${JSON.stringify(b.stdout + b.stderr)}`);
            continue;
        }
        ratios.push(ms / refMs);
        console.log(`[perf-cpp] ${name}: wasmicc++=${ms} ms, native-O2=${refMs} ms, ratio=${(ms / refMs).toFixed(2)}x`);
    }
    if (ratios.length !== Object.keys(WORKLOADS).length) return null;
    const geomean = Math.exp(ratios.reduce((s, r) => s + Math.log(r), 0) / ratios.length);
    console.log(`[perf-cpp] geometric mean ratio (NFR-PERF-05 limit <= 5.00x): ${geomean.toFixed(2)}x`);
    return { geomean, ratios };
}
