// T and E series, second part: programs that read and write through streams, files, clocks and number types.
import { REF_FILE_STREAMS } from "./cpp_corpus_numeric.mjs";

const c = String.raw;
const tut = (o) => ({ lang: "cpp", area: "C++ tutorial corpus (T series)", stage: 13, status: "supported", ...o });
const ex = (o) => ({ lang: "cpp", area: "C++ example corpus (E series)", stage: 13, status: "supported", ...o });

export const CPP_STREAMS = [
    // ---------------------------------------------------------------- Standard streams
    tut({
        id: "t_cout_types", title: "T264: Printing every basic type with std::cout",
        code: c`#include <climits>
#include <iostream>
#include <string>
#include <string_view>
int main() {
    const int i = 7;
    std::cout << true << ' ' << 'c' << ' ' << (signed char)'s' << ' ' << (unsigned char)'u' << ' ' << (short)-3 << ' ' << (unsigned short)65535 << '\n';
    std::cout << INT_MIN << ' ' << UINT_MAX << ' ' << LONG_MAX << ' ' << 7ul << ' ' << LLONG_MIN << ' ' << ULLONG_MAX << '\n';
    std::cout << 1.5f << ' ' << 0.1 << ' ' << 1e100 << ' ' << 1e-7 << ' ' << 123456789.0 << ' ' << 100000.0 << ' ' << 2.5L << ' ' << -0.0 << '\n';
    std::cout << 1.0 / 0.0 << ' ' << -1.0 / 0.0 << ' ' << "text" << std::string(" string") << std::string_view(" view", 3) << '\n';
    std::cout << (const void *)nullptr << ' ' << ((const void *)&i != nullptr) << ' ' << i + 1 << ' ' << (i > 3 ? "big" : "small") << std::endl;
    std::cout.put('p').put('\n').write("written", 5) << '\n' << std::flush;
    enum Plain { one = 1, two };
    std::cout << two << ' ' << std::cout.good() << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_cin_types", title: "T265: Reading every basic type with std::cin",
        stdin: "  -12 40000 +7 0 3.25 -1e3 x word 255\n1 18446744073709551615 .5 5.",
        code: c`#include <iostream>
#include <string>
int main() {
    int i;
    unsigned u;
    long l;
    bool no, yes;
    float f;
    double d;
    char ch;
    std::string word;
    short s;
    std::cin >> i >> u >> l >> no >> f >> d >> ch >> word >> s >> yes;
    std::cout << i << ' ' << u << ' ' << l << ' ' << no << ' ' << f << ' ' << d << ' ' << ch << ' ' << word << ' ' << s << ' ' << yes << '\n';
    unsigned long long big;
    long double a, b;
    std::cin >> big >> a >> b;
    std::cout << big << ' ' << a << ' ' << b << ' ' << std::cin.eof() << std::cin.fail() << '\n';
    std::cin >> i;
    std::cout << std::cin.eof() << std::cin.fail() << ' ' << !std::cin << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_getline_mixed", title: "T266: std::getline together with >>",
        stdin: "3\nfirst line here\n\n  third, with, commas\nkey=value=more\nlast",
        code: c`#include <iostream>
#include <string>
int main() {
    int n;
    std::cin >> n;
    std::cin.ignore();
    std::string line;
    for (int i = 0; i < n; ++i) {
        std::getline(std::cin, line);
        std::cout << i << " [" << line << "] " << line.size() << '\n';
    }
    std::string key, value;
    std::getline(std::getline(std::cin, key, '='), value);
    std::cout << key << " -> " << value << '\n';
    char text[4];
    std::cin.getline(text, sizeof text);
    std::cout << text << ' ' << std::cin.fail() << std::cin.eof() << ' ' << std::cin.gcount() << '\n';
    std::cin.clear();
    std::cout << static_cast<bool>(std::getline(std::cin, line)) << " [" << line << "] " << std::cin.eof() << '\n';
    std::cout << static_cast<bool>(std::getline(std::cin, line)) << " [" << line << "]\n";
    return 0;
}
`,
    }),
    tut({
        id: "t_stream_state", title: "T267: Stream state: fail, eof, bad, clear and ignore",
        stdin: "12 abc 34 99999999999 5 6 x",
        code: c`#include <iostream>
#include <limits>
#include <string>
static void show(const char *what) {
    std::cout << what << ": good " << std::cin.good() << " eof " << std::cin.eof() << " fail " << std::cin.fail() << " bad " << std::cin.bad() << '\n';
}
int main() {
    int v = -1;
    std::cin >> v;
    std::cout << v << '\n';
    show("number");
    std::cin >> v;
    std::cout << v << '\n';
    show("word");
    std::string word = "kept";
    std::cin >> word;
    std::cout << word << '\n';
    std::cin.clear();
    std::cin >> word >> v;
    std::cout << word << ' ' << v << '\n';
    std::cin >> v;
    std::cout << (v == std::numeric_limits<int>::max()) << '\n';
    show("too large");
    std::cin.clear();
    int sum = 0;
    while (std::cin >> v) sum += v;
    std::cout << "sum " << sum << '\n';
    show("stopped");
    std::cin.clear();
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    show("ignored");
    std::cin.clear();
    std::cin.setstate(std::ios::badbit | std::ios::eofbit);
    show("set");
    std::cout << (std::cin.rdstate() == (std::ios_base::badbit | std::ios_base::eofbit)) << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_manipulators", title: "T268: Widths, fills, bases and number formats",
        code: c`#include <iomanip>
#include <iostream>
#include <string>
int main() {
    std::cout << '[' << std::setw(6) << 42 << "] [" << std::left << std::setw(6) << 42 << "] [" << std::right << std::setfill('0') << std::setw(6) << 42
              << "] [" << std::internal << std::setw(6) << -42 << "] [" << std::setw(2) << 12345 << "]\n" << std::setfill(' ');
    std::cout << std::hex << 255 << ' ' << std::showbase << 255 << ' ' << std::uppercase << 255 << ' ' << std::oct << 8 << ' ' << std::dec << 8 << ' '
              << std::noshowbase << std::nouppercase << std::hex << -1 << std::dec << '\n';
    std::cout << std::boolalpha << true << ' ' << false << std::noboolalpha << ' ' << true << ' ' << std::showpos << 5 << ' ' << 0 << ' ' << 2.5 << std::noshowpos << '\n';
    const double pi = 3.14159265358979, big = 1234567.891;
    std::cout << pi << ' ' << std::setprecision(3) << pi << ' ' << big << ' ' << std::fixed << pi << ' ' << big << ' ' << std::scientific << pi << ' '
              << std::uppercase << big << std::nouppercase << ' ' << std::hexfloat << 1.0 << std::defaultfloat << ' ' << big << '\n';
    std::cout << std::showpoint << 2.0 << ' ' << std::setprecision(6) << 10.0 << std::noshowpoint << ' ' << 10.0 << ' ' << std::setprecision(0) << std::fixed << 2.5 << ' ' << 3.5 << '\n';
    std::cout << std::setbase(16) << 64 << ' ' << std::setbase(8) << 64 << ' ' << std::setbase(10) << 64 << '\n';
    std::cout << std::setw(8) << std::string("text") << '|' << std::left << std::setw(8) << "text" << '|' << std::setw(3) << 'c' << '|' << std::setw(6) << true << "|\n";
    std::cout << std::quoted("say \"hi\"") << ' ' << std::quoted(std::string("a'b"), '\'') << '\n';
    std::cout << std::setiosflags(std::ios::hex) << std::resetiosflags(std::ios::dec) << 31 << ' ' << std::dec << std::cout.precision() << std::cout.width() << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_stream_flags", title: "T269: Keeping and restoring the format of a stream",
        code: c`#include <iomanip>
#include <iostream>
class KeepFormat {
    std::ostream &out_;
    std::ios_base::fmtflags flags_;
    std::streamsize digits_;
    char fill_;
public:
    explicit KeepFormat(std::ostream &out) : out_(out), flags_(out.flags()), digits_(out.precision()), fill_(out.fill()) {}
    ~KeepFormat() { out_.flags(flags_); out_.precision(digits_); out_.fill(fill_); }
};
static std::ostream &money(std::ostream &out) { return out << std::fixed << std::setprecision(2) << '$'; }
int main() {
    {
        KeepFormat keep(std::cout);
        std::cout << std::hex << std::setfill('*') << std::setw(6) << 255 << ' ' << money << 12.5 << '\n';
    }
    std::cout << std::setw(6) << 255 << ' ' << 12.5 << '\n';
    std::cout.setf(std::ios::hex, std::ios::basefield);
    std::cout.setf(std::ios::showbase);
    std::cout << 255 << ' ' << ((std::cout.flags() & std::ios::showbase) != 0) << '\n';
    std::cout.unsetf(std::ios::showbase);
    std::cout.setf(std::ios::dec, std::ios::basefield);
    std::cout.width(5);
    std::cout.fill('-');
    std::cout << 1 << 2 << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_stream_operators", title: "T270: << and >> for your own class",
        stdin: "(1, 2) (-3,4) (5; 6) 7",
        code: c`#include <iostream>
#include <sstream>
class Point {
    int x_ = 0, y_ = 0;
public:
    Point() = default;
    Point(int x, int y) : x_(x), y_(y) {}
    friend std::ostream &operator<<(std::ostream &out, const Point &p) { return out << '(' << p.x_ << ", " << p.y_ << ')'; }
    friend std::istream &operator>>(std::istream &in, Point &p) {
        char open, comma, close;
        int x, y;
        if (in >> open >> x >> comma >> y >> close) {
            if (open == '(' && comma == ',' && close == ')') p = Point(x, y);
            else in.setstate(std::ios::failbit);
        }
        return in;
    }
    Point operator+(const Point &o) const { return Point(x_ + o.x_, y_ + o.y_); }
};
int main() {
    Point p, sum;
    while (std::cin >> p) {
        std::cout << "read " << p << '\n';
        sum = sum + p;
    }
    std::cout << "sum " << sum << " last " << p << ' ' << std::cin.eof() << '\n';
    std::ostringstream text;
    text << sum << sum;
    std::cout << text.str() << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_char_input", title: "T271: Reading single characters: get, peek, putback, read and ws",
        stdin: "ab  12+34*2\nrest of it\nend",
        code: c`#include <cctype>
#include <iostream>
#include <string>
int main() {
    char ch;
    std::cin.get(ch);
    std::cout << ch << static_cast<char>(std::cin.get()) << '\n';
    std::cin >> std::ws;
    int total = 0;
    while (std::cin.peek() != '\n') {
        if (std::isdigit(std::cin.peek())) {
            int n;
            std::cin >> n;
            total += n;
            std::cout << "number " << n << '\n';
        } else std::cout << "sign " << static_cast<char>(std::cin.get()) << '\n';
    }
    std::cin.get(ch);
    std::cin.get(ch);
    std::cin.putback(ch);
    char part[5] = {};
    std::cin.read(part, 4);
    std::cin.unget();
    std::cout << total << ' ' << part << ' ' << std::cin.gcount() << ' ' << static_cast<char>(std::cin.peek()) << '\n';
    std::string word;
    std::cin >> std::noskipws >> ch >> ch >> std::skipws >> word;
    std::cout << ch << word << '\n';
    int lines = 0, letters = 0;
    for (int one; (one = std::cin.get()) != std::char_traits<char>::eof();) one == '\n' ? ++lines : ++letters;
    std::cout << lines << ' ' << letters << ' ' << std::cin.eof() << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_printf_and_cout", title: "T272: printf and std::cout in one program keep their order",
        stdin: "1 2 3 4\n",
        code: c`#include <cstdio>
#include <iostream>
int main() {
    std::cout << "one ";
    std::printf("two ");
    std::cout << "three ";
    std::puts("four");
    int a, b, c, d;
    std::cin >> a;
    std::scanf("%d", &b);
    std::cin >> c;
    std::scanf("%d", &d);
    std::cout << a << b;
    std::printf("%d", c);
    std::cout << d << '\n';
    std::cerr << "not shown here\n";
    std::clog << "nor here" << std::endl;
    std::cout << (std::cin.tie() == &std::cout) << (std::cerr.flags() & std::ios::unitbuf ? 1 : 0) << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_streams_multifile", title: "T273: Several source files share one std::cout and its format",
        files: {
            "report.h": "#pragma once\n#include <iostream>\nvoid set_hex();\nvoid report(std::ostream &out, int v);\nstruct Early { Early(); ~Early(); };\n",
            "report.cpp": "#include \"report.h\"\nvoid set_hex() { std::cout << std::hex << std::showbase; }\nvoid report(std::ostream &out, int v) { out << \"value \" << v << '\\n'; }\nEarly::Early() { std::cout << \"before main\\n\"; }\nEarly::~Early() { std::cout << \"after main\\n\"; }\n",
        },
        code: c`#include <iostream>
#include "report.h"
static Early early;
int main() {
    report(std::cout, 255);
    set_hex();
    std::cout << 255 << '\n';
    report(std::cout, 16);
    std::cout.setstate(std::ios::failbit);
    report(std::cout, 1);
    std::cout.clear();
    std::cout << std::dec << 255 << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_print_library_types", title: "T274: Smart pointers, bitsets and string views through streams",
        stdin: "10110 abc",
        code: c`#include <bitset>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <string_view>
int main() {
    auto owned = std::make_unique<int>(5);
    auto shared = std::make_shared<int>(6);
    std::ostringstream a, b;
    a << owned << ' ' << shared;
    b << owned.get() << ' ' << shared.get();
    std::cout << (a.str() == b.str()) << '\n';
    std::bitset<8> bits;
    std::cin >> bits;
    std::cout << bits << ' ' << std::setw(10) << bits << ' ' << bits.count() << '\n';
    std::cin >> bits;
    std::cout << std::cin.fail() << '\n';
    const std::string_view text = "left and right";
    std::cout << std::setw(8) << text.substr(0, 4) << '|' << std::left << std::setw(8) << text.substr(9) << "|\n";
    return 0;
}
`,
    }),
    // ---------------------------------------------------------------- String streams and iterators
    tut({
        id: "t_string_streams", title: "T275: Building and splitting text with string streams",
        code: c`#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
static std::vector<std::string> split(const std::string &text, char mark) {
    std::vector<std::string> parts;
    std::istringstream in(text);
    for (std::string part; std::getline(in, part, mark);) parts.push_back(part);
    return parts;
}
template <typename T> static bool parse(const std::string &text, T &out) {
    std::istringstream in(text);
    return in >> out && (in >> std::ws).eof();
}
int main() {
    std::ostringstream out;
    out << "id" << std::setw(4) << std::setfill('0') << 17 << ',' << 2.5 << ",," << true;
    std::cout << out.str() << '\n';
    for (const std::string &p : split(out.str(), ',')) std::cout << '<' << p << '>';
    std::cout << '\n';
    out.str("");
    out << "new";
    std::cout << out.str() << ' ' << out.tellp() << '\n';
    int n = 0;
    double d = 0;
    std::cout << parse(" 42 ", n) << n << parse("42x", n) << parse("", n) << parse("1e2", d) << d << '\n';
    std::stringstream both("3 4");
    int a, b;
    both >> a >> b;
    both.clear();
    both << " sum " << a + b;
    std::string word;
    both >> word >> n;
    std::cout << word << ' ' << n << " [" << both.str() << "]\n";
    std::stringstream more("begin", std::ios::in | std::ios::out | std::ios::ate);
    more << " end";
    std::cout << more.str() << '\n';
    std::stringstream moved = std::move(more);
    moved.seekg(2);
    moved >> word;
    std::cout << word << ' ' << moved.tellg() << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_stream_iterators", title: "T276: Stream iterators with the algorithms",
        stdin: "5 3 9 1 7",
        code: c`#include <algorithm>
#include <iostream>
#include <iterator>
#include <numeric>
#include <sstream>
#include <string>
#include <vector>
int main() {
    std::vector<int> v{ std::istream_iterator<int>(std::cin), std::istream_iterator<int>() };
    std::sort(v.begin(), v.end());
    std::copy(v.begin(), v.end(), std::ostream_iterator<int>(std::cout, " "));
    std::cout << "| " << std::accumulate(v.begin(), v.end(), 0) << '\n';
    std::istringstream words("the cat and the dog and the bird");
    std::istream_iterator<std::string> it(words), end;
    std::cout << std::count(it, end, "the") << '\n';
    std::istringstream raw("a b\nc");
    const std::string all{ std::istreambuf_iterator<char>(raw), std::istreambuf_iterator<char>() };
    std::cout << all.size() << ' ' << std::count(all.begin(), all.end(), '\n') << '\n';
    std::transform(all.begin(), all.end(), std::ostreambuf_iterator<char>(std::cout), [](char ch) { return ch == ' ' ? '_' : ch; });
    std::cout << '\n';
    std::copy(v.rbegin(), v.rend(), std::ostream_iterator<double>(std::cout));
    std::cout << '\n';
    return 0;
}
`,
    }),
    // ---------------------------------------------------------------- Files
    tut({
        id: "t_file_write_read", title: "T277: Writing a text file and reading it line by line",
        refArgs: REF_FILE_STREAMS,
        code: c`#include <fstream>
#include <iostream>
#include <string>
int main() {
    std::ofstream out("notes.txt");
    std::cout << out.is_open() << '\n';
    out << "first line\nsecond line\n" << 3 << " third" << std::endl;
    out.close();
    std::ifstream in("notes.txt");
    std::string line;
    int n = 0;
    while (std::getline(in, line)) std::cout << ++n << ": " << line << '\n';
    std::cout << in.eof() << in.fail() << in.bad() << '\n';
    std::ifstream missing("no_such_file.txt");
    std::cout << missing.is_open() << !missing << '\n';
    if (!missing) std::cout << "cannot open it\n";
    std::ifstream again;
    again.open(std::string("notes.txt"));
    std::string a, b;
    again >> a >> b;
    std::cout << a << '-' << b << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_file_modes", title: "T278: Append, truncate, binary and update modes",
        refArgs: REF_FILE_STREAMS,
        code: c`#include <cstdint>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
static std::string content(const char *name) {
    std::ifstream in(name, std::ios::binary);
    std::ostringstream all;
    all << in.rdbuf();
    return all.str();
}
int main() {
    { std::ofstream f("log.txt"); f << "one\n"; }
    { std::ofstream f("log.txt", std::ios::app); f << "two\n"; }
    std::cout << content("log.txt") << "--\n";
    { std::fstream f("log.txt", std::ios::in | std::ios::out); f.seekp(1); f << "NE"; f.seekg(0); std::string w; f >> w; std::cout << w << '\n'; }
    std::cout << content("log.txt") << "--\n";
    { std::ofstream f("log.txt", std::ios::trunc); }
    std::cout << content("log.txt").size() << '\n';
    const std::uint32_t numbers[] = { 1, 0x0a0d0a0d, 0xffffffffu };
    { std::ofstream f("data.bin", std::ios::binary); f.write(reinterpret_cast<const char *>(numbers), sizeof numbers); }
    std::ifstream f("data.bin", std::ios::binary | std::ios::ate);
    std::cout << f.tellg() << '\n';
    f.seekg(-4, std::ios::end);
    std::uint32_t last = 0;
    f.read(reinterpret_cast<char *>(&last), sizeof last);
    f.seekg(4);
    std::uint32_t mid = 0;
    f.read(reinterpret_cast<char *>(&mid), sizeof mid);
    std::cout << std::hex << last << ' ' << mid << std::dec << ' ' << f.tellg() << '\n';
    f.read(reinterpret_cast<char *>(&last), sizeof last).read(reinterpret_cast<char *>(&last), sizeof last);
    std::cout << f.gcount() << f.eof() << f.fail() << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_file_records", title: "T279: Fixed-size records in a file, changed in place",
        refArgs: REF_FILE_STREAMS,
        code: c`#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
struct Item {
    char name[12];
    int count;
    double price;
};
static Item make(const char *name, int count, double price) {
    Item i{};
    std::strncpy(i.name, name, sizeof i.name - 1);
    i.count = count;
    i.price = price;
    return i;
}
int main() {
    std::fstream file("items.dat", std::ios::in | std::ios::out | std::ios::binary | std::ios::trunc);
    for (const Item &i : { make("bolt", 100, 0.25), make("nut", 80, 0.1), make("a very long name", 3, 9.99) })
        file.write(reinterpret_cast<const char *>(&i), sizeof i);
    file.seekg(sizeof(Item));
    Item one;
    file.read(reinterpret_cast<char *>(&one), sizeof one);
    one.count -= 30;
    file.seekp(sizeof(Item));
    file.write(reinterpret_cast<const char *>(&one), sizeof one);
    file.seekg(0);
    double total = 0;
    while (file.read(reinterpret_cast<char *>(&one), sizeof one)) {
        std::cout << std::left << std::setw(13) << one.name << std::right << std::setw(4) << one.count << std::setw(7) << one.price << '\n';
        total += one.count * one.price;
    }
    std::cout << "total " << total << '\n';
    return 0;
}
`,
    }),
    // ---------------------------------------------------------------- Numbers, time and checks
    tut({
        id: "t_charconv", title: "T280: Numbers to text and back with <charconv>",
        code: c`#include <charconv>
#include <iostream>
#include <string>
#include <string_view>
#include <system_error>
template <typename... A> static std::string text(A... a) {
    char buffer[64];
    const auto [end, error] = std::to_chars(buffer, buffer + sizeof buffer, a...);
    return error == std::errc() ? std::string(buffer, end) : "error";
}
template <typename T> static void read(std::string_view s, int base = 10) {
    T v = 77;
    const auto r = std::from_chars(s.data(), s.data() + s.size(), v, base);
    std::cout << s << " -> " << +v << " used " << r.ptr - s.data() << (r.ec == std::errc() ? "" : r.ec == std::errc::invalid_argument ? " invalid" : " out of range") << '\n';
}
int main() {
    std::cout << text(0) << ' ' << text(-128) << ' ' << text(255, 16) << ' ' << text(-5, 2) << ' ' << text(35u, 36) << ' ' << text(-9223372036854775807LL - 1) << ' ' << text(18446744073709551615ULL) << '\n';
    std::cout << text(0.1) << ' ' << text(1e21) << ' ' << text(100.0) << ' ' << text(1.0 / 3) << ' ' << text(0.1f) << ' ' << text(5e-324) << '\n';
    std::cout << text(3.14159, std::chars_format::fixed, 2) << ' ' << text(1234.5, std::chars_format::scientific) << ' ' << text(1234.5, std::chars_format::general, 3) << ' ' << text(10.5, std::chars_format::hex) << '\n';
    read<int>("123abc");
    read<int>("-45");
    read<int>("+5");
    read<int>("x");
    read<int>("99999999999");
    read<unsigned>("ff", 16);
    read<signed char>("-129");
    read<long long>("zz", 36);
    char small[3];
    const auto r = std::to_chars(small, small + 3, 1234);
    std::cout << (r.ec == std::errc::value_too_large) << (r.ptr == small + 3) << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_chrono_durations", title: "T281: Durations, casts and time points",
        code: c`#include <chrono>
#include <iostream>
#include <type_traits>
using namespace std::chrono;
using namespace std::chrono_literals;
int main() {
    const auto film = 1h + 47min + 30s;
    std::cout << film.count() << ' ' << duration_cast<minutes>(film).count() << ' ' << duration<double, std::ratio<3600>>(film).count() << '\n';
    std::cout << floor<minutes>(-90s).count() << ' ' << ceil<minutes>(-90s).count() << ' ' << round<minutes>(90s).count() << ' ' << round<minutes>(150s).count() << ' ' << abs(-5ms).count() << '\n';
    std::cout << (1500ms == 1.5s) << (1h > 59min) << ' ' << 1h / 7min << ' ' << (1h % 7min).count() << ' ' << (2 * 3ms).count() << ' ' << (10ms / 4).count() << '\n';
    milliseconds t = 2s;
    t += 5ms;
    ++t;
    t *= 2;
    t %= 1000ms;
    std::cout << t.count() << ' ' << microseconds(t).count() << ' ' << (-t).count() << '\n';
    static_assert(std::is_same_v<decltype(1s + 1ms), milliseconds>);
    static_assert(std::is_same_v<std::common_type_t<minutes, duration<int, std::ratio<90>>>::period, std::ratio<30>>);
    constexpr time_point<system_clock, seconds> start(1000s);
    constexpr auto later = start + 1min;
    static_assert(later - start == 60s && later > start);
    std::cout << later.time_since_epoch().count() << ' ' << time_point_cast<minutes>(later).time_since_epoch().count() << ' ' << system_clock::to_time_t(system_clock::time_point(5s)) << '\n';
    std::cout << (seconds::max() > seconds::zero()) << nanoseconds::zero().count() << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_chrono_clocks", title: "T282: Measuring time with the clocks",
        code: c`#include <chrono>
#include <iostream>
int main() {
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    volatile unsigned long long sum = 0;
    for (int i = 0; i < 2000000; ++i) sum = sum + i;
    const auto end = Clock::now();
    const std::chrono::duration<double> took = end - start;
    std::cout << sum << ' ' << (took.count() >= 0) << (took.count() < 15) << ' ' << Clock::is_steady << std::chrono::system_clock::is_steady << '\n';
    const auto wall = std::chrono::system_clock::now();
    const auto days = std::chrono::duration_cast<std::chrono::hours>(wall.time_since_epoch()).count() / 24;
    std::cout << (days > 20000 && days < 60000) << ' ' << (std::chrono::high_resolution_clock::now().time_since_epoch().count() > 0) << '\n';
    const std::time_t t = std::chrono::system_clock::to_time_t(wall);
    const auto back = std::chrono::system_clock::from_time_t(t);
    std::cout << (std::chrono::abs(wall - back) <= std::chrono::seconds(1)) << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_random_engines", title: "T283: Random engines with fixed seeds",
        code: c`#include <iostream>
#include <random>
#include <sstream>
#include <vector>
template <typename E> static void show(const char *name, E e) {
    std::cout << name;
    for (int i = 0; i < 4; ++i) std::cout << ' ' << e();
    e.discard(1000);
    std::cout << " ... " << e() << " in " << E::min() << ".." << E::max() << '\n';
}
int main() {
    show("mt19937", std::mt19937());
    show("mt19937(42)", std::mt19937(42));
    show("mt19937_64", std::mt19937_64(7));
    show("minstd_rand", std::minstd_rand());
    show("minstd_rand0", std::minstd_rand0(5));
    show("ranlux24", std::ranlux24());
    show("ranlux48_base", std::ranlux48_base(3));
    show("knuth_b", std::knuth_b());
    std::seed_seq seeds{ 1, 2, 3 };
    show("seed_seq", std::mt19937(seeds));
    std::vector<unsigned> made(3);
    seeds.generate(made.begin(), made.end());
    for (unsigned v : made) std::cout << v << ' ';
    std::mt19937 a(9), b(9);
    a();
    std::cout << (a == b);
    b();
    std::cout << (a == b);
    std::stringstream state;
    state << a;
    std::mt19937 c;
    state >> c;
    std::cout << (a == c) << (a() == c()) << '\n';
    std::random_device device;
    std::cout << (device() != device() || device() != device()) << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_random_distributions", title: "T284: Distributions give the same values as libc++",
        code: c`#include <iomanip>
#include <iostream>
#include <random>
#include <string>
template <typename D> static void show(const char *name, D d) {
    std::mt19937 engine(2026);
    std::cout << std::setw(12) << name;
    for (int i = 0; i < 6; ++i) std::cout << ' ' << d(engine);
    std::cout << '\n';
}
int main() {
    std::cout << std::setprecision(5);
    show("dice", std::uniform_int_distribution<int>(1, 6));
    show("wide", std::uniform_int_distribution<long long>(-1000000000000LL, 1000000000000LL));
    show("real", std::uniform_real_distribution<double>(-1.0, 1.0));
    show("float", std::uniform_real_distribution<float>());
    show("coin", std::bernoulli_distribution(0.3));
    show("normal", std::normal_distribution<double>(100, 15));
    show("binomial", std::binomial_distribution<int>(10, 0.4));
    show("poisson", std::poisson_distribution<int>(4.5));
    show("geometric", std::geometric_distribution<int>(0.2));
    show("exponential", std::exponential_distribution<double>(2.0));
    show("discrete", std::discrete_distribution<int>{ 1, 5, 2 });
    int rolls[7] = {};
    std::mt19937 engine(1);
    std::uniform_int_distribution<int> die(1, 6);
    for (int i = 0; i < 6000; ++i) ++rolls[die(engine)];
    for (int face = 1; face <= 6; ++face) std::cout << face << ' ' << std::string(rolls[face] / 100, '#') << '\n';
    std::cout << die.min() << die.max() << die.a() << die.b() << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_complex_numbers", title: "T285: Arithmetic, functions and printing of std::complex",
        stdin: "(1.5,-2) 3 (4)",
        code: c`#include <complex>
#include <iomanip>
#include <iostream>
using namespace std::complex_literals;
int main() {
    std::complex<double> a, b, d;
    std::cin >> a >> b >> d;
    std::cout << a << ' ' << b << ' ' << d << '\n';
    std::cout << a + b << a - 1.0 << a * a << 6.0 / d << a / std::complex<double>(0, 2) << -a << '\n';
    std::cout << std::fixed << std::setprecision(4) << std::abs(a) << ' ' << std::arg(a) << ' ' << std::norm(a) << ' ' << std::conj(a) << ' ' << std::polar(2.0, 0.5) << '\n';
    std::cout << std::sqrt(std::complex<double>(-4)) << std::exp(1i * 3.14159265358979) << std::pow(a, 2) << std::log(a) << std::sin(a) << '\n';
    a *= 2.0;
    a += 1i;
    a.imag(9);
    std::cout << a.real() << ' ' << a.imag() << ' ' << (a == std::complex<double>(3, 9)) << (a != 3.0) << '\n';
    constexpr std::complex<float> f(1, 2);
    std::cout << std::setw(16) << f << ' ' << std::complex<double>(f) << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_ratio_valarray", title: "T286: std::ratio and std::valarray",
        code: c`#include <iostream>
#include <ratio>
#include <valarray>
template <typename T> static void show(const char *name, const std::valarray<T> &v) {
    std::cout << name << ':';
    for (const T &x : v) std::cout << ' ' << x;
    std::cout << '\n';
}
int main() {
    using Sum = std::ratio_add<std::ratio<1, 4>, std::ratio<1, 6>>;
    std::cout << Sum::num << '/' << Sum::den << ' ' << std::ratio<6, -8>::num << ' ' << std::ratio_less_v<std::ratio<1, 3>, std::ratio<1, 2>> << ' '
              << std::ratio_divide<std::kilo, std::milli>::num << ' ' << std::ratio_equal_v<std::ratio<2, 4>, std::ratio<1, 2>> << '\n';
    std::valarray<int> v = { 1, 2, 3, 4, 5, 6, 7, 8, 9 };
    show("slice", std::valarray<int>(v[std::slice(0, 3, 4)]));
    show("mask", std::valarray<int>(v[v % 2 == 0]));
    show("square", std::valarray<int>(v * v + 1));
    v[std::slice(0, 3, 3)] = 0;
    show("zeroed", v);
    v[std::slice(1, 3, 3)] *= std::valarray<int>{ 10, 20, 30 };
    show("scaled", v);
    std::cout << v.sum() << ' ' << v.min() << ' ' << v.max() << ' ' << v.size() << '\n';
    show("shift", v.shift(2));
    show("cshift", v.cshift(-1));
    show("apply", v.apply([](int x) { return x / 10; }));
    const std::valarray<double> d = { 1, 4, 9 };
    show("sqrt", std::valarray<double>(std::sqrt(d)));
    show("pow", std::valarray<double>(std::pow(d, 0.5) - d / 2.0));
    const std::size_t at[] = { 5, 0, 2 };
    show("picked", std::valarray<int>(v[std::valarray<std::size_t>(at, 3)]));
    return 0;
}
`,
    }),
    tut({
        id: "t_cassert", title: "T287: assert, with and without NDEBUG",
        code: c`#undef NDEBUG
#include <cassert>
#include <iostream>
static int calls = 0;
static bool check(bool v) { ++calls; return v; }
static double half(int n) {
    assert(n >= 0 && "n must not be negative");
    return n / 2.0;
}
static void checked() { assert(check(true)); }
#define NDEBUG
#include <cassert>
static void unchecked() { assert(check(false)); }
#undef NDEBUG
#include <cassert>
static void checked_again() { assert((check(true), calls == 2)); }
int main() {
    checked();
    std::cout << calls << ' ' << half(5) << '\n';
    unchecked();
    std::cout << calls << '\n';
    checked_again();
    std::cout << calls << std::endl;
    return 0;
}
`,
    }),
    // ---------------------------------------------------------------- Examples: input and output
    ex({
        id: "e_add_numbers", title: "E35: Greeting and the sum of two numbers",
        stdin: "Ada Lovelace\n12 30\n",
        code: c`#include <iostream>
#include <string>
int main() {
    std::string name;
    std::cout << "Your name: ";
    std::getline(std::cin, name);
    int a, b;
    std::cout << "\nTwo numbers: ";
    std::cin >> a >> b;
    std::cout << "\nHello, " << name << "! " << a << " + " << b << " = " << a + b << std::endl;
    return 0;
}
`,
    }),
    ex({
        id: "e_quotient_remainder", title: "E36: Quotient and remainder, with a check for zero",
        stdin: "17 5 -17 5 4 0 9 -2",
        code: c`#include <iostream>
int main() {
    int dividend, divisor;
    while (std::cin >> dividend >> divisor) {
        std::cout << dividend << " / " << divisor << ": ";
        if (divisor == 0) { std::cout << "not possible\n"; continue; }
        std::cout << "quotient " << dividend / divisor << ", remainder " << dividend % divisor << '\n';
    }
    return 0;
}
`,
    }),
    ex({
        id: "e_type_sizes", title: "E37: Sizes and limits of the basic types",
        code: c`#include <iomanip>
#include <iostream>
#include <limits>
template <typename T> static void row(const char *name) {
    using L = std::numeric_limits<T>;
    std::cout << std::left << std::setw(14) << name << std::right << std::setw(3) << sizeof(T) << ' ' << +L::lowest() << " to " << +L::max() << '\n';
}
int main() {
    row<bool>("bool");
    row<char>("char");
    row<unsigned char>("unsigned char");
    row<short>("short");
    row<int>("int");
    row<unsigned>("unsigned");
    row<long long>("long long");
    row<float>("float");
    row<double>("double");
    return 0;
}
`,
    }),
    ex({
        id: "e_swap_numbers", title: "E38: Swapping two values in three ways",
        stdin: "5 10",
        code: c`#include <iostream>
#include <utility>
static void by_reference(int &a, int &b) { const int t = a; a = b; b = t; }
static void by_pointer(int *a, int *b) { *a += *b; *b = *a - *b; *a -= *b; }
int main() {
    int a, b;
    std::cin >> a >> b;
    std::cout << "start " << a << ' ' << b << '\n';
    by_reference(a, b);
    std::cout << "references " << a << ' ' << b << '\n';
    by_pointer(&a, &b);
    std::cout << "pointers " << a << ' ' << b << '\n';
    std::swap(a, b);
    std::cout << "std::swap " << a << ' ' << b << '\n';
    return 0;
}
`,
    }),
    ex({
        id: "e_even_odd", title: "E39: Even or odd for each number given",
        stdin: "0 7 -4 -9 2147483647 stop",
        code: c`#include <iostream>
int main() {
    int n, even = 0, odd = 0;
    while (std::cin >> n) {
        std::cout << n << " is " << (n % 2 == 0 ? "even" : "odd") << '\n';
        n % 2 == 0 ? ++even : ++odd;
    }
    std::cout << even << " even, " << odd << " odd" << std::endl;
    return 0;
}
`,
    }),
    ex({
        id: "e_vowel_check", title: "E40: Vowel, consonant or neither",
        stdin: "a B z E 7 ?",
        code: c`#include <cctype>
#include <iostream>
int main() {
    char ch;
    while (std::cin >> ch) {
        std::cout << ch << ": ";
        if (!std::isalpha(static_cast<unsigned char>(ch))) { std::cout << "not a letter\n"; continue; }
        switch (std::tolower(ch)) {
        case 'a': case 'e': case 'i': case 'o': case 'u': std::cout << "vowel\n"; break;
        default: std::cout << "consonant\n";
        }
    }
    return 0;
}
`,
    }),
    ex({
        id: "e_largest_of_three", title: "E41: Largest of three numbers",
        stdin: "2.3 8.3 -4.2\n5 5 1\n-1 -2 -3\n",
        code: c`#include <algorithm>
#include <iostream>
int main() {
    double a, b, c;
    while (std::cin >> a >> b >> c) {
        double largest;
        if (a >= b && a >= c) largest = a;
        else if (b >= c) largest = b;
        else largest = c;
        std::cout << "largest " << largest << (largest == std::max({ a, b, c }) ? " (checked)" : " (wrong)") << '\n';
    }
    return 0;
}
`,
    }),
    ex({
        id: "e_quadratic_roots", title: "E42: Roots of a quadratic equation",
        stdin: "1 -3 2\n4 4 1\n1 2 5\n0 2 1\n",
        code: c`#include <cmath>
#include <iostream>
int main() {
    double a, b, c;
    while (std::cin >> a >> b >> c) {
        if (a == 0) { std::cout << "not quadratic\n"; continue; }
        const double d = b * b - 4 * a * c;
        if (d > 0) std::cout << "two roots: " << (-b + std::sqrt(d)) / (2 * a) << " and " << (-b - std::sqrt(d)) / (2 * a) << '\n';
        else if (d == 0) std::cout << "one root: " << -b / (2 * a) << '\n';
        else std::cout << "complex roots: " << -b / (2 * a) << " +- " << std::sqrt(-d) / (2 * a) << "i\n";
    }
    return 0;
}
`,
    }),
    ex({
        id: "e_sum_natural", title: "E43: Sum of the first n numbers, refusing bad input",
        stdin: "-5\nten\n10\n",
        code: c`#include <iostream>
#include <limits>
int main() {
    int n = 0;
    while (true) {
        std::cout << "n: ";
        if (std::cin >> n && n > 0) break;
        std::cout << "please give a positive number\n";
        std::cin.clear();
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    }
    int sum = 0;
    for (int i = 1; i <= n; ++i) sum += i;
    std::cout << sum << ' ' << n * (n + 1) / 2 << '\n';
    return 0;
}
`,
    }),
    ex({
        id: "e_leap_year", title: "E44: Leap years",
        stdin: "1900 2000 2024 2026 2100",
        code: c`#include <iostream>
static bool is_leap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }
int main() {
    for (int year; std::cin >> year;) std::cout << year << (is_leap(year) ? " is" : " is not") << " a leap year\n";
    std::cout << std::boolalpha << is_leap(1600) << '\n';
    return 0;
}
`,
    }),
    ex({
        id: "e_factorial_input", title: "E45: Factorial with loop and recursion",
        stdin: "0 5 20 21 -1",
        code: c`#include <iostream>
static unsigned long long factorial(int n) { return n < 2 ? 1 : n * factorial(n - 1); }
int main() {
    int n;
    while (std::cin >> n) {
        if (n < 0) { std::cerr << "negative\n"; return 3; }
        if (n > 20) { std::cout << n << "! does not fit\n"; continue; }
        unsigned long long product = 1;
        for (int i = 2; i <= n; ++i) product *= i;
        std::cout << n << "! = " << product << (product == factorial(n) ? "" : " differs") << '\n';
    }
    return 0;
}
`,
    }),
    ex({
        id: "e_times_table", title: "E46: Multiplication table in columns",
        stdin: "6",
        code: c`#include <iomanip>
#include <iostream>
#include <string>
int main() {
    int n;
    std::cin >> n;
    std::cout << "  x |";
    for (int i = 1; i <= n; ++i) std::cout << std::setw(4) << i;
    std::cout << '\n' << std::setfill('-') << std::setw(5) << '+' << std::string(4 * n, '-') << std::setfill(' ') << '\n';
    for (int i = 1; i <= n; ++i) {
        std::cout << std::setw(3) << i << " |";
        for (int j = 1; j <= n; ++j) std::cout << std::setw(4) << i * j;
        std::cout << '\n';
    }
    return 0;
}
`,
    }),
    ex({
        id: "e_fibonacci_series", title: "E47: Fibonacci numbers by count and by limit",
        stdin: "10 100",
        code: c`#include <iostream>
int main() {
    int count, limit;
    std::cin >> count >> limit;
    for (int i = 0, a = 0, b = 1; i < count; ++i) {
        std::cout << (i ? ", " : "") << a;
        const int next = a + b;
        a = b;
        b = next;
    }
    std::cout << '\n';
    for (int a = 0, b = 1; a <= limit; b += a, a = b - a) std::cout << a << ' ';
    std::cout << std::endl;
    return 0;
}
`,
    }),
    ex({
        id: "e_reverse_number", title: "E48: Reversing a number and testing for a palindrome",
        stdin: "12345 1221 -120 7",
        code: c`#include <cstdlib>
#include <iostream>
int main() {
    long n;
    while (std::cin >> n) {
        long rest = std::labs(n), reversed = 0;
        while (rest != 0) { reversed = reversed * 10 + rest % 10; rest /= 10; }
        std::cout << n << " reversed is " << (n < 0 ? -reversed : reversed) << (reversed == n ? ", a palindrome" : "") << '\n';
    }
    return 0;
}
`,
    }),
    ex({
        id: "e_power", title: "E49: Powers with a loop, by squaring and with std::pow",
        stdin: "2 10 3 5 1.5 3 2 -2",
        code: c`#include <cmath>
#include <iostream>
static double fast(double base, int n) {
    if (n < 0) return 1 / fast(base, -n);
    if (n == 0) return 1;
    const double half = fast(base, n / 2);
    return n % 2 ? half * half * base : half * half;
}
int main() {
    double base;
    int n;
    while (std::cin >> base >> n) {
        double slow = 1;
        for (int i = 0; i < std::abs(n); ++i) slow *= base;
        if (n < 0) slow = 1 / slow;
        std::cout << base << '^' << n << " = " << slow << ' ' << fast(base, n) << ' ' << std::pow(base, n) << '\n';
    }
    return 0;
}
`,
    }),
    ex({
        id: "e_patterns", title: "E50: Pyramids and triangles of characters",
        stdin: "4",
        code: c`#include <iomanip>
#include <iostream>
#include <string>
int main() {
    int rows;
    std::cin >> rows;
    for (int i = 1; i <= rows; ++i) std::cout << std::setw(rows + i) << std::string(2 * i - 1, '*') << '\n';
    for (int i = rows; i >= 1; --i) {
        for (int j = 1; j <= i; ++j) std::cout << j << ' ';
        std::cout << '\n';
    }
    char letter = 'A';
    for (int i = 1; i <= rows; ++i) {
        for (int j = 0; j < i; ++j) std::cout << letter++ << (j + 1 < i ? " " : "");
        std::cout << std::endl;
    }
    return 0;
}
`,
    }),
    ex({
        id: "e_ascii_value", title: "E51: Character codes in decimal, octal and hexadecimal",
        stdin: "A z 0 ~",
        code: c`#include <iomanip>
#include <iostream>
int main() {
    std::cout << std::showbase;
    for (char ch; std::cin >> ch;)
        std::cout << ch << std::setw(5) << std::dec << int(ch) << std::setw(6) << std::oct << int(ch) << std::setw(6) << std::hex << int(ch) << '\n';
    return 0;
}
`,
    }),
    ex({
        id: "e_factors", title: "E52: Factors and prime factors of a number",
        stdin: "60 97 1001",
        code: c`#include <iostream>
#include <map>
int main() {
    for (int n; std::cin >> n;) {
        std::cout << n << ':';
        for (int i = 1; i <= n; ++i) if (n % i == 0) std::cout << ' ' << i;
        std::map<int, int> primes;
        int rest = n;
        for (int p = 2; rest > 1; ++p) while (rest % p == 0) { ++primes[p]; rest /= p; }
        std::cout << " =";
        const char *between = " ";
        for (const auto &[p, times] : primes) {
            std::cout << between << p;
            if (times > 1) std::cout << '^' << times;
            between = " * ";
        }
        std::cout << '\n';
    }
    return 0;
}
`,
    }),
    ex({
        id: "e_string_length_join", title: "E53: Length, copy and joining of strings",
        stdin: "first string\nsecond\n",
        code: c`#include <cstring>
#include <iostream>
#include <string>
int main() {
    std::string a, b;
    std::getline(std::cin, a);
    std::getline(std::cin, b);
    const std::string joined = a + " and " + b;
    std::cout << a.size() << ' ' << b.length() << ' ' << joined << '\n';
    char first[50], second[50];
    std::strcpy(first, a.c_str());
    std::strcpy(second, b.c_str());
    std::strcat(first, second);
    int length = 0;
    while (first[length] != '\0') ++length;
    std::cout << first << ' ' << length << ' ' << std::strlen(first) << '\n';
    std::cout << (a < b ? "in order" : "not in order") << ' ' << joined.find("and") << std::endl;
    return 0;
}
`,
    }),
    ex({
        id: "e_char_frequency", title: "E54: How often each letter occurs in a text",
        stdin: "The rain in Spain\nstays mainly in the plain.",
        code: c`#include <cctype>
#include <iomanip>
#include <iostream>
#include <map>
#include <string>
int main() {
    std::map<char, int> counts;
    int lines = 0;
    for (std::string line; std::getline(std::cin, line); ++lines)
        for (char ch : line) if (std::isalpha(static_cast<unsigned char>(ch))) ++counts[static_cast<char>(std::tolower(ch))];
    std::cout << lines << " lines\n";
    for (const auto &entry : counts) std::cout << entry.first << std::setw(3) << entry.second << ' ' << std::string(entry.second, '=') << '\n';
    return 0;
}
`,
    }),
    ex({
        id: "e_distance_struct", title: "E55: Adding distances in feet and inches with a structure",
        stdin: "5 9.5 3 7.25",
        code: c`#include <iostream>
struct Distance {
    int feet;
    double inches;
};
std::istream &operator>>(std::istream &in, Distance &d) { return in >> d.feet >> d.inches; }
std::ostream &operator<<(std::ostream &out, const Distance &d) { return out << d.feet << "' " << d.inches << '"'; }
static Distance operator+(Distance a, const Distance &b) {
    a.feet += b.feet;
    a.inches += b.inches;
    while (a.inches >= 12) { a.inches -= 12; ++a.feet; }
    return a;
}
int main() {
    Distance a, b;
    std::cin >> a >> b;
    std::cout << a << " + " << b << " = " << a + b << std::endl;
    return 0;
}
`,
    }),
    ex({
        id: "e_complex_class", title: "E56: Complex number class with stream operators",
        stdin: "2.3 4.5 3.4 5",
        code: c`#include <iostream>
class Complex {
    double real_, imag_;
public:
    Complex(double r = 0, double i = 0) : real_(r), imag_(i) {}
    Complex operator+(const Complex &o) const { return { real_ + o.real_, imag_ + o.imag_ }; }
    Complex operator-(const Complex &o) const { return { real_ - o.real_, imag_ - o.imag_ }; }
    Complex operator*(const Complex &o) const { return { real_ * o.real_ - imag_ * o.imag_, real_ * o.imag_ + imag_ * o.real_ }; }
    friend std::istream &operator>>(std::istream &in, Complex &c);
    friend std::ostream &operator<<(std::ostream &out, const Complex &c);
};
std::istream &operator>>(std::istream &in, Complex &c) { return in >> c.real_ >> c.imag_; }
std::ostream &operator<<(std::ostream &out, const Complex &c) {
    out << c.real_;
    return c.imag_ < 0 ? out << " - " << -c.imag_ << 'i' : out << " + " << c.imag_ << 'i';
}
int main() {
    Complex a, b;
    std::cin >> a >> b;
    std::cout << "sum " << a + b << "\ndifference " << a - b << "\nproduct " << a * b << '\n';
    return 0;
}
`,
    }),
    ex({
        id: "e_array_pointers", title: "E57: Reading an array through pointers",
        stdin: "4 1.5 2.5 -3 8",
        code: c`#include <iostream>
#include <memory>
int main() {
    int n;
    std::cin >> n;
    std::unique_ptr<double[]> values(new double[n]);
    for (double *p = values.get(); p != values.get() + n; ++p) std::cin >> *p;
    double sum = 0, *largest = values.get();
    for (int i = 0; i < n; ++i) {
        std::cout << "values[" << i << "] = " << *(values.get() + i) << '\n';
        sum += values[i];
        if (values[i] > *largest) largest = &values[i];
    }
    std::cout << "sum " << sum << ", largest at " << largest - values.get() << '\n';
    return 0;
}
`,
    }),
    ex({
        id: "e_guess_number", title: "E58: Guessing game with a fixed seed",
        stdin: "50 25 75 60 1 2 3 101 0",
        code: c`#include <iostream>
#include <random>
int main() {
    std::mt19937 engine(4);
    const int secret = std::uniform_int_distribution<int>(1, 100)(engine);
    int guess, tries = 0, low = 1, high = 100;
    while (std::cin >> guess && guess != 0) {
        ++tries;
        if (guess < 1 || guess > 100) std::cout << guess << " is not from 1 to 100\n";
        else if (guess == secret) { std::cout << "right\n"; break; }
        else if (guess < secret) { std::cout << "higher than " << guess << '\n'; low = std::max(low, guess + 1); }
        else { std::cout << "lower than " << guess << '\n'; high = std::min(high, guess - 1); }
    }
    std::cout << tries << " tries, left " << low << ".." << high << ", secret " << secret << std::endl;
    return 0;
}
`,
    }),
    ex({
        id: "e_calculator_expression", title: "E59: Calculator that reads whole expressions",
        stdin: "1 + 2 * 3\n(1 + 2) * 3\n10 / 4 - 1\n2 * (3 + 4\n8 / 0\n-3 * -(2)\n",
        code: c`#include <iostream>
#include <sstream>
#include <string>
class Parser {
    std::istringstream in_;
    bool ok_ = true;
    char next() { in_ >> std::ws; return in_.peek() == EOF ? '\0' : static_cast<char>(in_.peek()); }
    bool take(char ch) { if (next() != ch) return false; in_.get(); return true; }
    double factor() {
        if (take('-')) return -factor();
        if (take('(')) { const double v = sum(); if (!take(')')) ok_ = false; return v; }
        double v = 0;
        if (!(in_ >> v)) ok_ = false;
        return v;
    }
    double product() {
        double v = factor();
        while (ok_) {
            if (take('*')) v *= factor();
            else if (take('/')) { const double by = factor(); if (by == 0) ok_ = false; else v /= by; }
            else break;
        }
        return v;
    }
    double sum() {
        double v = product();
        while (ok_) {
            if (take('+')) v += product();
            else if (take('-')) v -= product();
            else break;
        }
        return v;
    }
public:
    explicit Parser(const std::string &text) : in_(text) {}
    bool run(double &out) { out = sum(); return ok_ && next() == '\0'; }
};
int main() {
    for (std::string line; std::getline(std::cin, line);) {
        double v;
        if (Parser(line).run(v)) std::cout << line << " = " << v << '\n';
        else std::cout << line << " : error\n";
    }
    return 0;
}
`,
    }),
    ex({
        id: "e_student_file", title: "E60: Student marks saved to a file and loaded again",
        refArgs: REF_FILE_STREAMS,
        stdin: "3\nAnn Lee\n78.5 90 64\nBo\n55 61.5 70\nCarla de Souza\n99 97 100\n",
        code: c`#include <algorithm>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>
struct Student {
    std::string name;
    double marks[3];
    double average() const { return (marks[0] + marks[1] + marks[2]) / 3; }
};
int main() {
    int n;
    std::cin >> n;
    std::ofstream out("students.txt");
    for (int i = 0; i < n; ++i) {
        Student s;
        std::getline(std::cin >> std::ws, s.name);
        for (double &m : s.marks) std::cin >> m;
        out << s.name << ';';
        for (double m : s.marks) out << m << ' ';
        out << '\n';
    }
    out.close();
    std::vector<Student> all;
    std::ifstream in("students.txt");
    for (Student s; std::getline(in, s.name, ';') && in >> s.marks[0] >> s.marks[1] >> s.marks[2] >> std::ws;) all.push_back(s);
    std::sort(all.begin(), all.end(), [](const Student &a, const Student &b) { return a.average() > b.average(); });
    for (const Student &s : all) std::cout << std::left << std::setw(16) << s.name << std::right << std::fixed << std::setprecision(2) << std::setw(7) << s.average() << '\n';
    std::cout << all.size() << " loaded\n";
    return 0;
}
`,
    }),
    ex({
        id: "e_word_count_file", title: "E61: Counting lines, words and characters of a file and copying it",
        refArgs: REF_FILE_STREAMS,
        code: c`#include <cctype>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
int main() {
    { std::ofstream("in.txt") << "A short file.\n\nIt has four lines,\nand a few words."; }
    std::ifstream in("in.txt");
    std::ofstream out("out.txt");
    int lines = 0, words = 0, characters = 0;
    for (std::string line; std::getline(in, line);) {
        ++lines;
        characters += static_cast<int>(line.size());
        std::istringstream parts(line);
        words += static_cast<int>(std::distance(std::istream_iterator<std::string>(parts), std::istream_iterator<std::string>()));
        for (char &ch : line) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        out << lines << ' ' << line << '\n';
    }
    out.close();
    std::cout << lines << ' ' << words << ' ' << characters << '\n' << std::ifstream("out.txt").rdbuf();
    return 0;
}
`,
    }),
    ex({
        id: "e_inventory_menu", title: "E62: Inventory with a menu of commands",
        stdin: "add pen 10 1.5\nadd ink 3 7.25\nsell pen 4\nsell ink 5\nsell cap 1\nprice ink 8\nbroken line\nlist\nquit\nlist\n",
        code: c`#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
struct Stock { int count = 0; double price = 0; };
int main() {
    std::map<std::string, Stock> shelf;
    double earned = 0;
    for (std::string line; std::getline(std::cin, line);) {
        std::istringstream in(line);
        std::string command, name;
        in >> command >> name;
        const auto it = shelf.find(name);
        if (command == "quit") break;
        if (command == "add") { Stock &s = shelf[name]; in >> s.count >> s.price; }
        else if (command == "list") for (const auto &[what, s] : shelf) std::cout << std::setw(5) << what << std::setw(4) << s.count << std::setw(7) << s.price << '\n';
        else if (command != "sell" && command != "price") std::cout << "unknown command: " << command << '\n';
        else if (it == shelf.end()) std::cout << "no " << name << '\n';
        else if (command == "price") in >> it->second.price;
        else {
            int n;
            in >> n;
            if (n > it->second.count) std::cout << "only " << it->second.count << ' ' << name << '\n';
            else { it->second.count -= n; earned += n * it->second.price; }
        }
    }
    std::cout << "earned " << std::fixed << std::setprecision(2) << earned << std::endl;
    return 0;
}
`,
    }),
    ex({
        id: "e_convert_file_bases", title: "E63: Reading and writing numbers in several bases",
        stdin: "0x1F 017 42 ff 101",
        code: c`#include <bitset>
#include <iomanip>
#include <iostream>
#include <string>
int main() {
    int a, b, c, d;
    std::cin >> std::setbase(0) >> a >> b >> c >> std::hex >> d >> std::dec;
    std::cout << a << ' ' << b << ' ' << c << ' ' << d << '\n';
    std::string bits;
    std::cin >> bits;
    int value = 0;
    for (char ch : bits) value = value * 2 + (ch - '0');
    std::cout << value << ' ' << std::bitset<8>(value) << '\n';
    for (int n : { a, b, c, d })
        std::cout << std::setfill('0') << "0x" << std::hex << std::uppercase << std::setw(4) << n << " 0" << std::oct << n << ' ' << std::bitset<8>(n) << std::dec << '\n';
    return 0;
}
`,
    }),

    // ---------------------------------------------------------------- What the stream classes need
    tut({
        id: "t_inherited_names", title: "T288: Types, enumerators and templates of base classes by their plain names",
        code: c`/* Types, enumerators and templates of base classes used by their plain names. */
#include <cstdio>
#include <type_traits>
struct I { char c[100]; };
template <typename T> struct Box { T v; int id() { return 100; } };
enum { outside = 1, shadow = 2 };
struct Base {
    using I = int;
    enum Color { red = 10, green, shadow = 20 };
    enum class Mode { on = 5, off };
    struct Inner { int x = 7; };
    template <typename T> struct Box { T v; int id() { return 1; } };
    template <typename T> using Pair = Box<Box<T>>;
    static const int count = 3;
};
struct Middle : Base { using Extra = long long; };
struct Derived : Middle {
    I number = 4;
    Extra wide = 1;
    Inner inner;
    Box<int> box{ 9 };
    Color color = green;
    I area(I scale) const { Inner i; I k = i.x; Box<char> b{ 'a' }; return number * scale + k + shadow + red + b.id() + count; }
    Mode mode() { return Mode::off; }
    I later();
    struct Nested { I n; };
};
Derived::I Derived::later() { Inner i; Extra e = 2; return i.x + static_cast<I>(e); }

template <typename T> struct Holder { using I = T; enum { shadow = 30 }; T held{}; };
template <typename T> struct FromDependent : Holder<T> { /* plain names mean the outer ones here */
    int size() { return sizeof(I) + shadow; }
    typename Holder<T>::I own() { return this->held; }
};
template <typename T> struct FromPlain : Base { I a = 5; T b{}; int sum() { Inner i; return a + i.x + red + shadow; } };
template <typename T> struct FromKnown : Holder<short> { int size() { return sizeof(I) + shadow; } };
struct FromInstance : FromDependent<char> { int size2() { return sizeof(I) + shadow; } };
template <typename... T> struct Many : Holder<T>... {};
template <template <typename> class H> struct FromTemplate : H<int> { int size() { return sizeof(I); } };
struct Closure : Base {
    int run() { auto f = [this](I x) { I y = x; return y + red + number; }; return f(2); }
    int number = 1;
};
int main() {
    Derived d;
    std::printf("%d %d %d %d\n", d.number, d.area(2), d.later(), static_cast<int>(d.mode()));
    std::printf("%d %d %d\n", static_cast<int>(sizeof(Derived::Nested)), d.box.id(), d.color);
    std::printf("%d %d %d\n", FromDependent<char>().size(), FromPlain<int>().sum(), FromKnown<int>().size());
    std::printf("%d %d %d\n", FromInstance().size2(), static_cast<int>(sizeof(Many<int>::I)), FromTemplate<Holder>().size());
    std::printf("%d %d\n", Closure().run(), static_cast<int>(std::is_same<Derived::I, int>::value));
}
`,
    }),
    tut({
        id: "t_constant_statics", title: "T289: Objects with constant values are ready before start-up code",
        code: c`/* Objects with constant values are ready before any start-up code runs, in every file and order. */
#include <array>
#include <cstdio>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

struct Table {
    int squares[8];
    constexpr Table() : squares() { for (int i = 0; i < 8; ++i) squares[i] = i * i; }
};
struct Node {
    int value;
    const Node *next;
    const int *inside;
    constexpr Node(int v, const Node *n) : value(v), next(n), inside(&value) {}
};
struct Shape {
    const char *name;
    constexpr explicit Shape(const char *n) : name(n) {}
    virtual ~Shape() { std::printf("~%s ", name); }
    virtual int sides() const { return 0; }
};
struct Square : Shape {
    double size = 1.5;
    constexpr Square() : Shape("square") {}
    int sides() const override { return 4; }
};
struct Bits { unsigned a : 3, b : 7; long long big; float f; bool yes; constexpr Bits() : a(5), b(100), big(-3), f(0.25f), yes(true) {} };
static int twice(int v) { return 2 * v; }
struct Hooks { int (*fn)(int); int Node::*member; constexpr Hooks() : fn(twice), member(&Node::value) {} };

extern Table table;
extern Node head;
extern Square square;
extern Bits bits;
extern Hooks hooks;
extern int counter;
extern std::string_view word;
extern int &alias;

struct Early {
    Early() {
        std::printf("%d %d %d %d\n", table.squares[7], head.value, head.next->value, *head.inside);
        const Shape &s = square;
        std::printf("%s %d %g\n", s.name, s.sides(), square.size);
        std::printf("%u %u %lld %g %d\n", (unsigned)bits.a, (unsigned)bits.b, bits.big, bits.f, bits.yes);
        std::printf("%d %d %.*s %d\n", hooks.fn(21), head.*hooks.member, (int)word.size(), word.data(), alias);
        table.squares[7] = 1;
        ++counter;
    }
} early;

Table table;
static Node tail(2, nullptr);
Node head(1, &tail);
Square square;
Bits bits;
Hooks hooks;
int counter = 5;
std::string_view word("words", 4);
int &alias = head.value;
constexpr int three = 3;
int later = twice(three) + counter;
std::unique_ptr<int> empty;
std::optional<int> none;
std::array<Node, 2> nodes{ { Node(7, &head), Node(8, nullptr) } };

static int once() {
    static Table local;
    static Node self(4, &self);
    ++local.squares[0];
    return local.squares[0] + self.next->value;
}
template <typename T> struct Holder { static Node node; static const T first; };
template <typename T> Node Holder<T>::node(sizeof(T), &head);
template <typename T> const T Holder<T>::first = T();

int main() {
    std::printf("%d %d %d\n", table.squares[7], counter, later);
    std::printf("%d %d %d %d\n", once(), once(), empty == nullptr, none.has_value());
    std::printf("%d %d %d\n", nodes[0].next->value, *nodes[1].inside, *nodes[0].inside);
    std::printf("%d %d\n", Holder<char>::node.value + *Holder<short>::node.inside, Holder<int>::first);
}
`,
    }),
    tut({
        id: "t_operator_ranking", title: "T290: Member and free operators on objects of derived classes",
        code: c`/* Member and free operators compete for objects of derived classes; bases from packs. */
#include <cstdio>
struct Out { Out &operator<<(const void *) { std::printf("pointer "); return *this; } Out &operator<<(int) { std::printf("int "); return *this; }
             bool operator==(int) const { return true; } void operator+(double) { std::printf("member+ "); } };
struct Mid : Out {};
struct Log : Mid {};
Out &operator<<(Out &o, const char *) { std::printf("text "); return o; }
Out &operator<<(Mid &o, char) { std::printf("mid char "); return o; }
template <typename T> void operator+(T &, double) { std::printf("generic+ "); }
void operator-(Mid &, int) { std::printf("mid- "); }
struct Minus : Mid { };
struct A { int a = 1; int call(int) { return 1; } };
struct B { int call(char) { return 2; } };
template <typename T> struct Holder { using I = T; T held{}; };
template <typename... T> struct Derive : T... { };
template <typename... T> struct Many : Holder<T>... { };
template <typename... T> struct Spec : public Holder<Holder<T>>... { int n = sizeof...(T); };
int main() {
    Log log;
    log << "t" << 1;
    log << 'c';
    log << &log;
    log + 1.5;
    Out plain;
    plain + 1.5;
    Minus m;
    m - 1;
    std::printf("%d\n", log == 3);
    std::printf("%d %d %d %d\n", Derive<A>().a, Many<int>().held, Spec<char>().held.held, Spec<>().n);
}
`,
    }),
    tut({
        id: "t_pointer_overloads", title: "T291: Overloads that take pointers, void pointers and bool",
        code: c`#include <cstdio>
#include <cstddef>
struct B { int v; };
struct D : B { };
static void f(const void *) { std::puts("void"); }
static void f(bool) { std::puts("bool"); }
static void g(B *) { std::puts("base"); }
static void g(const void *) { std::puts("void"); }
static void g(bool) { std::puts("bool"); }
static void h(void *) { std::puts("void*"); }
static void h(const void *) { std::puts("const void*"); }
struct S { S &operator<<(bool) { std::puts("bool"); return *this; } S &operator<<(const void *) { std::puts("void"); return *this; }
           S &operator<<(S &(*)(S &)) { std::puts("fn"); return *this; } S &operator<<(int) { std::puts("int"); return *this; } };
static S &m(S &s) { return s; }
static int other(int x) { return x; }
int main() {
    int n = 0;
    const int c = 0;
    D d;
    f(&n); f(&c); f(&d); f("text"); f(true);
    g(&d); g(&n);
    h(&n); h(&c);
    S s;
    s << &n << &c << "x" << m << other << &d << 1 << 'c' << true;
}
`,
    }),
    tut({
        id: "t_stream_input_states", title: "T292: Input of every type with the state it leaves",
        stdin: "1 2 30 rest of it",
        code: c`/* Input: every type, the states and the unformatted functions, over a string. */
#include <climits>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>

template <typename S>
static void state(const char *what, S &s) {
    std::cout << what << ": good " << s.good() << " eof " << s.eof() << " fail " << s.fail() << " bad " << s.bad() << '\n';
}
template <typename T>
static void one(const char *text, std::ios_base &(*base)(std::ios_base &) = std::dec) {
    std::istringstream in(text);
    T v = T(7);
    in >> base >> v;
    std::cout << '"' << text << "\" " << +v << ' ' << in.rdstate();
    in.clear();
    std::string rest;
    std::getline(in, rest);
    std::cout << " rest \"" << rest << "\"\n";
}
struct Pair { int a, b; };
std::istream &operator>>(std::istream &in, Pair &p) { char c; return in >> p.a >> c >> p.b; }

int main() {
    one<int>("42"); one<int>(" -17 x"); one<int>("99999999999"); one<int>("-99999999999"); one<int>("abc"); one<int>("+5"); one<int>("-"); one<int>("");
    one<int>("0x1f"); one<int>("0x1f", std::hex); one<int>("ff g", std::hex); one<int>("0x", std::hex); one<int>("017", std::oct); one<int>("089", std::oct);
    one<short>("40000"); one<short>("-32768"); one<short>("-32769"); one<unsigned short>("65536"); one<unsigned short>("-1"); one<unsigned>("-1"); one<unsigned>("4294967296");
    one<long long>("9223372036854775807"); one<long long>("9223372036854775808"); one<long long>("-9223372036854775808"); one<unsigned long long>("18446744073709551615"); one<unsigned long long>("18446744073709551616");
    one<double>("3.25"); one<double>("1e3x"); one<double>(".5"); one<double>("5."); one<double>("1e"); one<double>("e5"); one<double>("-2.5e-2 7"); one<double>("1.2.3"); one<double>("1e999"); one<double>("0x1p4"); one<double>("inf"); one<double>("+-1");
    one<float>("1.1"); one<float>("1e40"); one<long double>("2.5");
    one<bool>("1"); one<bool>("0"); one<bool>("2");
    {
        std::istringstream in("true false tru");
        bool a = false, b = true, c = true;
        in >> std::boolalpha >> a >> b >> c;
        std::cout << a << b << c;
        state(" words", in);
    }
    {
        std::istringstream in("one two  three\nline two\n\nlast");
        std::string s, t;
        char c, word[4];
        in >> s >> c >> std::setw(4) >> word;
        std::cout << s << c << word << in.width() << '\n';
        std::getline(in, t);
        std::cout << '[' << t << "]\n";
        while (std::getline(in, t)) std::cout << '[' << t << ']';
        state(" lines", in);
    }
    {
        std::istringstream in("abcdef\nghi;jkl");
        char buf[8] = "zzzzzzz";
        std::cout << char(in.get()) << in.gcount() << char(in.peek()) << in.gcount();
        in.unget();
        std::cout << char(in.get());
        in.putback('a');
        in.read(buf, 3);
        std::cout << buf << in.gcount() << '\n';
        in.getline(buf, 3);
        std::cout << buf << ' ' << in.gcount();
        state("", in);
        in.clear();
        in.ignore(100, '\n');
        std::cout << in.gcount();
        in.get(buf, 8, ';');
        std::cout << buf << in.gcount() << char(in.get()) << in.tellg() << '\n';
        in.seekg(2).get(buf, 4);
        std::cout << buf << ' ' << in.tellg() << '\n';
        in.seekg(-3, std::ios::end);
        std::cout << in.readsome(buf, 8) << buf[0] << '\n';
        in.read(buf, 8);
        std::cout << in.gcount();
        state("", in);
        in.clear();
        in.seekg(0);
        in.ignore(std::numeric_limits<std::streamsize>::max());
        std::cout << in.gcount();
        state("", in);
    }
    {
        std::istringstream in("3,4 5;6 7");
        Pair p;
        int sum = 0;
        while (in >> p) sum += p.a * p.b;
        std::cout << sum;
        state("", in);
    }
    {
        std::istringstream in("  \t x");
        in >> std::ws;
        std::cout << char(in.peek());
        char c;
        in >> std::noskipws >> c;
        std::cout << c;
        in >> c;
        state("", in);
        std::cout << std::istringstream("77").eof();
        int v;
        std::istringstream("78 79") >> v;
        std::cout << v << '\n';
    }
    int n, total = 0;
    while (std::cin >> n) total += n;
    std::cout << total;
    state(" cin", std::cin);
    std::cin.clear();
    std::string rest;
    std::cin.ignore(3);
    std::cin >> rest;
    std::cout << rest << '\n';
}
`,
    }),
    tut({
        id: "t_own_stream_buffers", title: "T293: Own stream buffers, tied streams, copied formats and moved streams",
        code: c`/* Numbers at the edges of their types, own buffers and streams, tied streams, format copies. */
#include <iomanip>
#include <iostream>
#include <sstream>
#include <streambuf>
#include <string>
#include <utility>

template <typename T>
static void one(const char *text) {
    std::istringstream in(text);
    T v = T(7);
    in >> v;
    std::cout << '"' << text << "\" " << v << ' ' << in.rdstate() << '\n';
}
class Upper : public std::streambuf {
    std::streambuf *to_;
    int count_ = 0;
protected:
    int_type overflow(int_type c) override {
        if (traits_type::eq_int_type(c, traits_type::eof())) return traits_type::not_eof(c);
        ++count_;
        return to_->sputc(static_cast<char>(c >= 'a' && c <= 'z' ? c - 32 : c));
    }
    int sync() override { return to_->pubsync(); }
public:
    explicit Upper(std::streambuf *to) : to_(to) {}
    int count() const { return count_; }
};
class Letters : public std::streambuf {
    char data_[5] = { 'a', 'b', ' ', '1', '2' };
    int left_ = 2;
protected:
    int_type underflow() override {
        if (left_-- == 0) return traits_type::eof();
        setg(data_, data_, data_ + 5);
        return traits_type::to_int_type(*gptr());
    }
};
class Log : public std::ostream {
    std::stringbuf text_;
public:
    Log() : std::ostream(nullptr) { rdbuf(&text_); }
    std::string text() const { return text_.str(); }
};
class Small : public std::streambuf { char room_[4]; public: Small() { setp(room_, room_ + 4); } std::string text() const { return std::string(pbase(), pptr()); } };

static int events = 0;
static void on_event(std::ios_base::event e, std::ios_base &, int index) { events = events * 10 + index + e; }
static std::ostream &money(std::ostream &out) { return out << '$'; }
template <typename Out> static Out &shout(Out &out) { out << "generic!"; return out; }

int main() {
    one<float>("1e-50"); one<float>("1e-40"); one<float>("3.4028235e38"); one<float>("3.5e38"); one<float>("0"); one<float>("1.17549435e-38");
    one<double>("1e-400"); one<double>("5e-324"); one<double>("1e-310"); one<double>("1.7976931348623157e308"); one<double>("1.8e308"); one<double>("-1e999"); one<double>("0e-999");
    one<long double>("0.1");

    Upper upper(std::cout.rdbuf());
    std::ostream loud(&upper);
    loud << "shouted " << 42 << std::hex << std::showbase << 255 << std::endl;
    std::streambuf *old = std::cout.rdbuf(&upper);
    std::cout << "through cout" << std::endl;
    std::cout.rdbuf(old);
    std::cout << "back " << upper.count() << '\n';

    Letters letters;
    std::istream in(&letters);
    std::string s, t;
    int n = 0;
    in >> s >> n >> t;
    std::cout << s << n << t << in.good() << in.eof() << '\n';
    in >> n;
    std::cout << n << in.good() << in.eof() << in.fail() << '\n';

    Log log;
    log << "kept " << 1 << money << 2.5;
    shout(log) << std::setw(4) << 'x';
    std::cout << log.text() << '\n';

    Small small;
    std::ostream cramped(&small);
    cramped << "abcdef";
    std::cout << small.text() << cramped.bad() << cramped.fail() << '\n';
    cramped.clear();
    cramped << 12;
    std::cout << cramped.bad() << cramped.fail() << '\n';
    std::ostream nowhere(nullptr);
    nowhere << "lost" << 1;
    std::cout << nowhere.bad() << nowhere.fail() << (nowhere ? "ok" : "not ok") << '\n';

    std::ostringstream a, b;
    const int slot = std::ios_base::xalloc();
    a.iword(slot) = 77;
    a.pword(slot) = &a;
    a.register_callback(on_event, 4);
    a << std::setprecision(3) << std::fixed << std::setfill('_');
    b.copyfmt(a);
    b << std::setw(8) << 3.14159;
    std::cout << b.str() << b.iword(slot) << (b.pword(slot) == &a) << b.iword(slot + 9) << ' ' << events << '\n';
    std::cout.copyfmt(std::ios(nullptr));

    std::istringstream asks("1 2");
    std::ostringstream shown;
    asks.tie(&shown);
    std::cout << (asks.tie() == &shown) << ' ' << (asks.tie(nullptr) == &shown) << (asks.tie() == nullptr) << '\n';

    std::ostringstream moved = std::move(b);
    moved << "+more";
    std::cout << moved.str() << '|' << moved.precision() << '\n';
    std::stringstream both("5 6");
    int x, y;
    both >> x >> y;
    both.clear();
    both << x + y << ' ' << "sum";
    std::ostream &as_out = both;
    as_out << '!';
    std::istream &as_in = both;
    std::string all;
    std::getline(as_in, all);
    std::cout << all << '\n';
    std::cout << static_cast<std::ostringstream &&>(std::ostringstream() << "tmp" << 5).str() << '\n';
    std::istringstream copy_from("copied text\nsecond");
    std::cout << copy_from.rdbuf() << '\n';
    std::istringstream part("first;second");
    std::ostringstream sink;
    part.get(*sink.rdbuf(), ';');
    std::cout << sink.str() << part.gcount() << '\n';
    part >> sink.rdbuf();
    std::cout << sink.str() << part.eof() << '\n';
    void *p = nullptr;
    std::istringstream("0x1f40") >> p;
    std::cout << p << '\n';
    std::cout << std::ios_base::sync_with_stdio(false) << std::cin.tie(nullptr)->good() << (std::cin.tie() == nullptr) << '\n';
}
`,
    }),
    tut({
        id: "t_stream_sequences", title: "T294: Stream iterators, bit sets and smart pointers with streams",
        stdin: "1.5 2.5 3",
        code: c`/* Stream iterators, bit sets and smart pointers with streams. */
#include <algorithm>
#include <bitset>
#include <functional>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <map>
#include <memory>
#include <numeric>
#include <sstream>
#include <string>
#include <vector>

struct Item { std::string name; int count; };
std::istream &operator>>(std::istream &in, Item &i) { return in >> i.name >> i.count; }
std::ostream &operator<<(std::ostream &out, const Item &i) { return out << i.name << '=' << i.count; }

int main() {
    std::istringstream numbers("3 1 4 1 5 x 9");
    std::vector<int> v((std::istream_iterator<int>(numbers)), std::istream_iterator<int>());
    std::cout << v.size() << numbers.fail() << numbers.eof() << ' ';
    std::copy(v.begin(), v.end(), std::ostream_iterator<int>(std::cout, " "));
    std::sort(v.begin(), v.end(), std::greater<int>());
    std::copy(v.begin(), v.end(), std::ostream_iterator<int>(std::cout));
    std::cout << '\n';

    std::istringstream items("nails 30 bolts 12 nuts 7");
    std::istream_iterator<Item> it(items), end;
    std::cout << it->name << ' ' << (*it++).count << ' ' << *it << ' ' << (it == end) << '\n';
    std::transform(it, end, std::ostream_iterator<int>(std::cout, ","), [](const Item &i) { return i.count * 2; });
    std::cout << std::accumulate(std::istream_iterator<double>(std::cin), std::istream_iterator<double>(), 0.0) << '\n';

    std::istringstream text("some text\nin lines");
    std::string all((std::istreambuf_iterator<char>(text)), std::istreambuf_iterator<char>());
    std::cout << all.size() << ' ' << std::count(all.begin(), all.end(), 'e') << '\n';
    std::istringstream again(all);
    std::istreambuf_iterator<char> c(again), done;
    std::cout << *c << *c++ << *c << c.equal(done) << (c != done) << '\n';
    std::ostringstream sink;
    std::ostreambuf_iterator<char> to(sink);
    for (; c != done; ++c) *to++ = *c == '\n' ? '/' : *c;
    std::cout << sink.str() << to.failed() << (c == done) << '\n';
    std::ostream nowhere(nullptr);
    std::copy(all.begin(), all.end(), std::ostreambuf_iterator<char>(std::cout));
    std::cout << std::ostreambuf_iterator<char>(nowhere).failed() << '\n';

    std::bitset<8> bits(0x5a), other;
    std::cout << bits << ' ' << std::setw(10) << bits << '|' << std::left << std::setw(10) << bits << '|' << std::right << '\n';
    std::istringstream digits("1011 000000001 12 z");
    for (int i = 0; i < 6; ++i) {
        digits >> other;
        std::cout << other << digits.fail() << digits.eof() << ' ';
    }
    std::cout << '\n';

    int n = 5;
    auto keep = [](int *) {};
    std::unique_ptr<int, decltype(keep)> u(&n, keep);
    std::shared_ptr<int> s(&n, keep), none;
    std::ostringstream a, b, d;
    a << u;
    b << s;
    d << static_cast<const void *>(&n);
    std::cout << (a.str() == d.str()) << (b.str() == d.str()) << ' ' << none << ' ' << std::unique_ptr<int>() << '\n';
    std::map<std::string, int> words;
    std::istringstream line("the cat and the hat and the bat");
    std::for_each(std::istream_iterator<std::string>(line), std::istream_iterator<std::string>(), [&](const std::string &w) { ++words[w]; });
    for (const auto &[word, count] : words) std::cout << word << count << ' ';
    std::cout << '\n';
}
`,
    }),
    tut({
        id: "t_output_formats", title: "T295: Every format flag on every type",
        code: c`/* Output: every type, format and the shared streams. */
#include <cstdio>
#include <iomanip>
#include <iostream>
#include <string>
#include <string_view>

struct Point { int x, y; };
std::ostream &operator<<(std::ostream &out, const Point &p) { return out << '(' << p.x << ", " << p.y << ')'; }

struct Early { Early() { std::cout << "early " << 1 << std::endl; } } early;

int main() {
    std::cout << 1 << ' ' << -2 << ' ' << 3u << ' ' << 4l << ' ' << 5ul << ' ' << -6ll << ' ' << 7ull << '\n';
    std::printf("printf in order\n");
    std::cout << short(-3) << ' ' << (unsigned short)65535 << ' ' << true << ' ' << 1.5f << ' ' << 2.25 << ' ' << 3.125L << '\n';
    std::cout << std::hex << short(-3) << ' ' << -1 << ' ' << -1ll << ' ' << std::showbase << 255 << ' ' << 0 << ' ' << std::uppercase << 255 << '\n';
    std::cout << std::oct << 8 << ' ' << 0 << ' ' << -1 << std::dec << std::noshowbase << std::nouppercase << '\n';
    std::cout << std::showpos << 5 << ' ' << 5u << ' ' << 0 << ' ' << 2.5 << ' ' << true << std::noshowpos << '\n';
    std::cout << std::boolalpha << true << ' ' << false << ' ' << std::setw(6) << true << '|' << std::noboolalpha << '\n';
    std::cout << std::setw(6) << 42 << '|' << std::left << std::setw(6) << 42 << '|' << std::internal << std::setw(6) << -42 << '|' << std::right << '\n';
    std::cout << std::setfill('*') << std::setw(8) << "abc" << std::setw(5) << 'x' << std::left << std::setw(6) << std::string("st") << std::setfill(' ') << std::right << '\n';
    std::cout << std::internal << std::hex << std::showbase << std::setfill('0') << std::setw(8) << 255 << std::dec << std::noshowbase << std::setfill(' ') << std::right << '\n';
    std::cout << 1e10 << ' ' << 123456789.0 << ' ' << 1e-5 << ' ' << 100000.0 << ' ' << 1000000.0 << '\n';
    std::cout << std::fixed << std::setprecision(3) << 3.14159 << ' ' << 1e6 << ' ' << std::scientific << 12345.678 << ' ' << std::defaultfloat << 12345.678 << '\n';
    std::cout << std::setprecision(0) << 2.5 << ' ' << std::fixed << 2.5 << ' ' << std::showpoint << 2.5 << std::noshowpoint << std::defaultfloat << std::setprecision(6) << '\n';
    std::cout << std::hexfloat << 1.0 << ' ' << 0.1 << std::defaultfloat << ' ' << std::showpoint << 1.0 << std::noshowpoint << '\n';
    std::cout << std::fixed << 1e60 << std::defaultfloat << ' ' << 1 / 0.0 * 1 << ' ' << -1 / 0.0 << '\n';
    std::cout << (void *)0x1234 << ' ' << (const void *)nullptr << ' ' << nullptr << '\n';
    std::cout << std::string_view("view of it", 4) << (signed char)'s' << (unsigned char)'u' << (const unsigned char *)"us" << '\n';
    std::cout << Point{ 1, -2 } << std::endl;
    std::cout.put('p').put('q').write("written", 5) << std::flush << std::ends << '\n';
    std::cout << std::unitbuf << "u" << std::nounitbuf << '\n';
    std::cout << std::cout.good() << std::cout.fail() << !std::cout << bool(std::cout) << (std::cin.tie() == &std::cout) << (std::cerr.tie() == &std::cout) << (std::clog.tie() == nullptr) << '\n';
    std::cout << std::cout.precision() << std::cout.width() << std::cout.fill() << (std::cout.flags() == (std::ios::skipws | std::ios::dec | std::ios::right)) << '\n';
    std::cerr << "to stderr\n";
    std::clog << "to the log\n";
    const char *none = "";
    std::cout << none << "end" << std::endl;
}
`,
    }),
    tut({
        id: "t_shared_streams", title: "T296: Several files share the standard streams",
        stdin: "16 17 18",
        files: {
            "other.h": "#include <ostream>\nint read_next();\nbool other_out();\nbool other_failed();\n",
            "other.cpp": c`#include "other.h"
#include <iostream>
static struct Banner { Banner() { std::cout << "ready" << std::hex << std::showbase << std::endl; } } banner;
int read_next() { int n = 0; std::cin >> n; return n; }
bool other_out() { std::cout << "[other] "; return std::cout.good(); }
bool other_failed() { int n; return !(std::cin >> n); }
`,
        },
        code: c`#include <iostream>
#include "other.h"
int main() {
    std::cout << 255 << ' ';
    int n = 0;
    std::cin >> n;
    std::cout << n << ' ' << read_next() << ' ';
    std::cin >> n;
    std::cout << std::dec << n << ' ' << other_out() << std::cin.eof() << other_failed() << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_members_elsewhere", title: "T297: Classes whose members are defined in another file",
        files: {
            "m.h": c`#pragma once
#include <cstdio>
struct Base { Base(); explicit Base(int); virtual ~Base(); virtual int id() const; int b; };
struct Part : Base {
    Part(int, const char *);
    Part(const Part &);
    Part &operator=(const Part &);
    ~Part() override;
    int id() const override;
    int plain(int) const;
    static int made();
    static int count;
    operator int() const;
    int operator[](int) const;
    friend int peek(const Part &);
private:
    int v;
    const char *name;
};
struct Whole { Part a, b; Whole(); };
namespace deep { struct Inner { Inner(); ~Inner(); struct Nested { Nested(int); int n; }; }; }
`,
            "m2.cpp": c`#include "m.h"
Base::Base() : b(0) { std::printf("Base() "); }
Base::Base(int n) : b(n) { std::printf("Base(%d) ", n); }
Base::~Base() { std::printf("~Base%d\n", b); }
int Base::id() const { return -1; }
int Part::count = 0;
Part::Part(int n, const char *s) : Base(n), v(n), name(s) { ++count; std::printf("Part(%d,%s)\n", n, s); }
Part::Part(const Part &o) : Base(o.b + 100), v(o.v + 100), name("copy") { ++count; std::printf("copy\n"); }
Part &Part::operator=(const Part &o) { v = o.v; std::printf("assign\n"); return *this; }
Part::~Part() { std::printf("~Part(%d,%s) ", v, name); }
int Part::id() const { return v; }
int Part::plain(int k) const { return v * k; }
int Part::made() { return count; }
Part::operator int() const { return v; }
int Part::operator[](int k) const { return v + k; }
int peek(const Part &p) { return p.v; }
Whole::Whole() : a(10, "wa"), b(11, "wb") { std::puts("Whole"); }
deep::Inner::Inner() { std::puts("Inner"); }
deep::Inner::~Inner() { std::puts("~Inner"); }
deep::Inner::Nested::Nested(int k) : n(k * 2) {}
`,
        },
        code: c`#include "m.h"
static Part global(1, "global");
Part other(2, "other");
struct Local : Part { Local() : Part(9, "local") {} int id() const override { return 90; } };
static Part &once() { static Part p(3, "once"); return p; }
int main() {
    std::puts("main");
    {
        Part a(4, "a"), b(a);
        b = other;
        std::printf("%d %d %d %d %d\n", a.id(), b.plain(5), Part::made(), Part::count, peek(b));
        std::printf("%d %d\n", a[2], a + 1);
    }
    Base *p = new Part(5, "heap");
    std::printf("%d\n", p->id());
    delete p;
    { Local l; Base &r = l; std::printf("%d\n", r.id()); }
    { Whole w; std::printf("%d\n", w.b.id()); }
    { Base arr[2]; std::printf("%d\n", arr[1].id()); Base *many = new Base[2]; delete[] many; }
    { deep::Inner i; deep::Inner::Nested n(6); std::printf("%d\n", n.n); }
    std::printf("%d\n", once().id());
    return Part(7, "temp").id();
}
`,
    }),
    tut({
        id: "t_time_manipulators", title: "T298: Dates and times with put_time and get_time",
        code: c`#include <ctime>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

static void show(const std::tm &t) {
    std::cout << t.tm_year << ' ' << t.tm_mon << ' ' << t.tm_mday << ' ' << t.tm_hour << ' ' << t.tm_min << ' ' << t.tm_sec << ' '
              << t.tm_wday << ' ' << t.tm_yday;
}
static void read(const char *text, const char *format) {
    std::tm t = {};
    std::istringstream in(text);
    in >> std::get_time(&t, format);
    std::cout << '[' << text << "] [" << format << "] ";
    show(t);
    std::cout << " fail " << in.fail() << " eof " << in.eof();
    in.clear();
    std::string rest;
    std::getline(in, rest);
    std::cout << " rest [" << rest << "]\n";
}

int main() {
    std::tm t = {};
    t.tm_year = 124; t.tm_mon = 1; t.tm_mday = 29; t.tm_hour = 15; t.tm_min = 4; t.tm_sec = 9; t.tm_wday = 4; t.tm_yday = 59;
    std::cout << std::put_time(&t, "%Y-%m-%d %H:%M:%S") << '\n';
    std::cout << std::put_time(&t, "%a %A %b %B %d %e %j %I %p %y %C %D %F %R %T %u %w %U %W %V %G %g %h") << '\n';
    std::cout << std::put_time(&t, "%c|%x|%X|%r|%n|%t|%%|%Ey|%Od|100%") << '\n';
    std::cout << std::setw(30) << std::put_time(&t, "%H") << '|' << std::setw(5) << 1 << '\n';
    std::cout << std::put_time(&t, "") << std::put_time(&t, "plain \xc3\xa9") << '\n';

    read("2024-02-29 15:04:09", "%Y-%m-%d %H:%M:%S");
    read("2024-02-29T15:04:09Z", "%Y-%m-%dT%H:%M:%SZ");
    read("  Thursday, 29 FEBRUARY 2024", "%A, %d %B %Y");
    read("thu 29 feb 24 rest", "%a %d %b %y");
    read("12:30:00 AM", "%I:%M:%S %p");
    read("12:30:00 pm", "%r");
    read("07:15 PM", "%I:%M %p");
    read("02/29/24", "%D");
    read("02/29/70", "%x");
    read("Thu Feb 29 15:04:09 2024", "%c");
    read("23:59", "%R");
    read("15:04:09 x", "%T x");
    read("2024-13-01", "%Y-%m-%d");
    read("24:00", "%H:%M");
    read("12:60", "%H:%M");
    read("12", "%H:%M");
    read("12-30", "%H:%M");
    read("", "%H");
    read("Mond 3", "%a %d");
    read("May 5", "%b %d");
    read("060 4", "%j %w");
    read("366", "%j");
    read("100%5", "%j%%%d");
    read("5   6", "%d%n%m");
    read("5 6", "%d %q");
    read("abc 7", "ABC %d");
    read("\xc3\xa9 7", "\xc3\xa9 %d");
    read("29.02.2024", "%d.%m.%Y");
    read("1 2", "%d %");
    read("12", "%d%Y");

    std::tm a = {}, b = {};
    std::istringstream two("2023-01-05 2023-03-01");
    two >> std::get_time(&a, "%Y-%m-%d") >> std::get_time(&b, "%Y-%m-%d");
    std::cout << b.tm_mon - a.tm_mon << ' ' << two.fail() << two.eof() << '\n';
    std::cout << std::put_time(&a, "%d/%m/%Y") << ' ' << std::put_time(&b, "%d %b %Y") << '\n';

    std::ostringstream shut;
    shut.setstate(std::ios::badbit);
    shut << std::put_time(&t, "%Y") << std::put_money(5.0L);
    std::cout << '[' << shut.str() << "]\n";

    std::basic_ostringstream<wchar_t> wide;
    wide << std::put_time(&t, L"%Y %b") << L' ' << std::put_money(L"-1234") << L' ' << std::quoted(L"a\"b");
    for (wchar_t c : wide.str()) std::cout << static_cast<char>(c);
    std::tm wt = {};
    long double wm = 0;
    std::basic_istringstream<wchar_t> win(L"5 mar 987");
    win >> std::get_time(&wt, L"%d %b") >> std::get_money(wm);
    std::cout << ' ' << wt.tm_mday << ' ' << wt.tm_mon << ' ' << wm << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_money_quoted_base", title: "T299: put_money, get_money, quoted text and number bases",
        code: c`#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

static void number(const char *text) {
    std::istringstream in(text);
    long double v = -1;
    in >> std::get_money(v);
    std::cout << '[' << text << "] " << v << ' ' << in.fail() << in.eof();
    std::istringstream again(text);
    std::string s = "old", rest;
    again >> std::get_money(s, true);
    std::cout << " [" << s << "] " << again.fail() << again.eof();
    again.clear();
    std::getline(again, rest);
    std::cout << " rest [" << rest << "]\n";
}
static void unquote(const char *text) {
    std::istringstream in(text);
    std::string s = "old", rest;
    in >> std::quoted(s);
    std::cout << '[' << s << "] " << in.fail() << in.eof();
    in.clear();
    std::getline(in, rest);
    std::cout << " rest [" << rest << "]\n";
}

int main() {
    std::cout << std::put_money(123456.0L) << ' ' << std::put_money(-99.5L) << ' ' << std::put_money(0.0L) << ' ' << std::put_money(12) << '\n';
    std::cout << std::put_money("123456") << ' ' << std::put_money(std::string("-0042")) << ' ' << std::put_money("12a4") << ' '
              << std::put_money("") << ' ' << std::put_money("x") << ' ' << std::put_money("-") << '\n';
    std::cout << std::setfill('*') << std::setw(10) << std::put_money(-1234.0L) << '|' << std::left << std::setw(10) << std::put_money(-1234.0L) << '|'
              << std::internal << std::setw(10) << std::put_money(-1234.0L) << '|' << std::setw(10) << std::put_money("77", true) << '|'
              << std::showbase << std::put_money(5.0L) << '\n';
    std::cout << std::put_money(9007199254740992.0L) << '\n';
    std::cout << std::setfill(' ') << std::right << std::noshowbase;
    number("123456");
    number("-789 rest");
    number("  42.75");
    number("- 5");
    number("000123");
    number("0");
    number("-000");
    number("abc");
    number("$5");
    number("+5");
    number("1,234");
    number("");
    number("123456789012345678");

    unquote("\"two words\" more");
    unquote("one two");
    unquote("\"a \\\"quoted\\\" \\\\ word\"");
    unquote("\"never ends");
    unquote("");
    unquote("   ");
    unquote("\"\"");
    std::string mine = "it's 100% 'ok'", back;
    std::stringstream s;
    s << std::quoted(mine, '\'', '%');
    std::cout << s.str() << ' ';
    s >> std::quoted(back, '\'', '%');
    std::cout << (back == mine) << '\n';
    std::cout << std::setw(12) << std::quoted("ab") << '|' << std::left << std::setw(12) << std::quoted(mine.substr(0, 4)) << "|\n";
    std::istringstream spaced("\"a b\" c");
    std::string first, second;
    spaced >> std::quoted(first) >> second;
    std::cout << first << '/' << second << '\n';

    std::istringstream based("ff 77 0x1f 12 z");
    int a, b, c, d;
    char z;
    based >> std::setbase(16) >> a >> std::setbase(8) >> b >> std::setbase(0) >> c >> std::setbase(10) >> d >> std::resetiosflags(std::ios::skipws) >> z;
    std::cout << a << ' ' << b << ' ' << c << ' ' << d << " [" << z << "]\n";
    std::cout << std::setiosflags(std::ios::showpos | std::ios::uppercase | std::ios::showbase) << 5 << ' ' << std::setbase(16) << 255 << ' '
              << std::setbase(7) << 9 << std::resetiosflags(std::ios::showpos) << ' ' << 9 << '\n';
    char word[6];
    std::istringstream longer("abcdefgh");
    longer >> std::setw(6) >> word;
    std::cout << word << ' ' << longer.width() << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_string_stream_places", title: "T300: String streams: modes, places, moves and buffers",
        code: c`#include <iostream>
#include <sstream>
#include <string>
#include <utility>

template <typename S>
static void state(const char *what, S &s) {
    std::cout << what << ": good " << s.good() << " fail " << s.fail() << " bad " << s.bad() << " eof " << s.eof() << '\n';
}
static void print_to(std::ostream &out) { out << "via ostream "; }
static int read_from(std::istream &in) { int n = -1; in >> n; return n; }

int main() {
    std::ostringstream o("start text");
    o << "END";
    std::cout << o.str() << ' ' << o.tellp() << '\n';
    std::ostringstream app("start", std::ios::ate), app2("start", std::ios::app);
    app << "+more"; app2 << "+app";
    app2.seekp(0); app2 << "S";
    std::cout << app.str() << ' ' << app2.str() << '\n';
    o.str("");
    o << 1 << ',' << 2;
    std::cout << o.str() << '|' << o.str().size() << '\n';
    o.seekp(1); o << ';'; o.seekp(0, std::ios::end); o << '!';
    std::cout << o.str() << '\n';
    o.seekp(100);
    state("past the end", o);
    std::cout << o.tellp() << '\n';

    std::stringstream s;
    std::cout << s.tellg() << ' ' << s.tellp() << '\n';
    s << "10 20 30";
    int a, b;
    s >> a;
    s << " 40";
    s >> b;
    std::cout << a << ' ' << b << ' ' << s.tellg() << ' ' << s.tellp() << '\n';
    s.seekg(-2, std::ios::end); s >> a;
    std::cout << a << '\n';
    state("at the end", s);
    s >> a;
    state("after it", s);
    s.clear(); s.seekg(0);
    s >> a;
    std::cout << a << " peek [" << static_cast<char>(s.peek()) << "] " << s.rdbuf()->in_avail() << '\n';
    s.seekg(0, std::ios::cur);
    std::cout << s.tellg() << '\n';
    print_to(s);
    std::cout << read_from(s) << ' ' << s.str() << '\n';

    std::istringstream in("alpha beta\ngamma\n\nlast");
    std::string line;
    int n = 0;
    while (std::getline(in, line)) std::cout << ++n << '[' << line << ']';
    std::cout << '\n';
    in.clear(); in.str("fresh 5");
    std::string w; int v;
    in >> w >> v;
    std::cout << w << v << in.eof() << '\n';
    in.clear(); in.seekg(2); in.unget();
    std::cout << static_cast<char>(in.get()) << static_cast<char>(in.get());
    in.putback('e'); std::cout << in.good();
    in.putback('x'); std::cout << in.good() << in.bad() << '\n';

    std::stringstream p("abc"), q("12345");
    p.swap(q);
    std::cout << p.str() << ' ' << q.str() << '\n';
    std::stringstream moved(std::move(p));
    moved >> n;
    std::cout << n << ' ' << moved.str() << " [" << p.str() << "]\n";
    q = std::move(moved);
    std::cout << q.str() << ' ' << q.eof() << '\n';
    swap(p, q);
    std::cout << p.str() << '|' << q.str() << '\n';

    std::ostringstream big;
    for (int i = 0; i < 5000; ++i) big << i << ' ';
    std::istringstream all(big.str());
    long sum = 0;
    for (int i; all >> i;) sum += i;
    std::cout << big.str().size() << ' ' << sum << ' ' << big.tellp() << '\n';

    std::stringbuf buf("hello", std::ios::in);
    std::cout << buf.sputc('x') << ' ' << static_cast<char>(buf.sgetc()) << ' ' << buf.str() << '\n';
    std::stringbuf both;
    both.sputn("data", 4);
    std::cout << &both << ' ' << both.pubseekoff(1, std::ios::beg, std::ios::in) << ' ' << static_cast<char>(both.sbumpc()) << '\n';
    std::cout << std::string("a") + (std::ostringstream() << 5 << 'x').str() << '\n';
    std::string zero("a\0b", 3);
    std::istringstream z(zero);
    std::cout << z.str().size() << ' ' << z.get() << z.get() << z.get() << z.get() << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_file_stream_modes", title: "T301: File streams: modes, places, binary data and moves", refArgs: REF_FILE_STREAMS,
        code: c`#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

static std::string slurp(const std::string &name) {
    std::ifstream f(name, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}
template <typename S>
static void state(const char *what, S &s) {
    std::cout << what << ": open " << s.is_open() << " fail " << s.fail() << " bad " << s.bad() << " eof " << s.eof() << '\n';
}
static void copy(std::istream &from, std::ostream &to) { to << from.rdbuf(); }
struct Point { int x, y; };

int main() {
    std::ifstream none("missing.txt");
    state("missing", none);
    if (!none) std::cout << "cannot open\n";
    {
        std::ofstream out("a.txt");
        state("new", out);
        out << "line one\nline two\n" << 42 << ' ' << 2.5 << '\n';
        std::cout << out.tellp() << '\n';
    }
    std::cout << slurp("a.txt");
    { std::ofstream more("a.txt", std::ios::app); more << "added\n"; }
    std::ifstream in("a.txt");
    std::string line;
    while (std::getline(in, line)) std::cout << '<' << line << '>';
    std::cout << '\n';
    state("read", in);
    in.clear(); in.seekg(5);
    in >> line;
    std::cout << line << ' ' << in.tellg() << '\n';
    in.seekg(-6, std::ios::end); in >> line;
    std::cout << line << '\n';
    in.close();
    state("closed", in);
    in.close();
    state("closed twice", in);
    in.open("a.txt");
    in.open("a.txt");
    state("opened twice", in);

    std::fstream both("b.txt", std::ios::in | std::ios::out);
    state("no such file", both);
    both.open("b.txt", std::ios::in | std::ios::out | std::ios::trunc);
    state("made", both);
    both << "0123456789";
    both.seekp(3); both << "xyz";
    both.seekg(0); both >> line;
    std::cout << line << '\n';
    both.clear(); both.seekg(2);
    char c1 = 0, c2 = 0;
    both.get(c1).get(c2);
    both.seekp(both.tellg());
    both << "##";
    both.seekg(0);
    std::getline(both, line);
    std::cout << c1 << c2 << ' ' << line << '\n';
    both.close();

    { std::ofstream bin("c.bin", std::ios::binary); Point p[3] = { { 1, 2 }, { 3, 4 }, { 5, -6 } }; bin.write(reinterpret_cast<const char *>(p), sizeof p); }
    std::ifstream bin("c.bin", std::ios::binary | std::ios::ate);
    std::cout << bin.tellg() << ' ';
    bin.seekg(sizeof(Point));
    Point p;
    while (bin.read(reinterpret_cast<char *>(&p), sizeof p)) std::cout << p.x << ',' << p.y << ' ';
    std::cout << bin.gcount() << bin.eof() << '\n';

    { std::ofstream big("big.txt"); for (int i = 0; i < 3000; ++i) big << i << '\n'; }
    std::ifstream big("big.txt");
    long sum = 0;
    int count = 0;
    for (int i; big >> i; ++count) sum += i;
    std::cout << count << ' ' << sum << '\n';
    big.clear(); big.seekg(5000);
    std::getline(big, line); std::getline(big, line);
    std::cout << line << ' ' << big.tellg() << '\n';
    big.unget(); big.unget();
    std::cout << static_cast<char>(big.peek()) << '\n';

    { std::ifstream from("a.txt"); std::ofstream to("copy.txt"); copy(from, to); }
    std::cout << (slurp("copy.txt") == slurp("a.txt")) << '\n';
    std::ofstream first("m.txt"), second;
    first << "one ";
    second = std::move(first);
    second << "two";
    std::cout << first.is_open() << second.is_open();
    std::ofstream third(std::move(second));
    third << " three" << std::flush;
    std::cout << ' ' << slurp("m.txt") << '\n';
    third.close();
    std::ifstream l("a.txt"), r("m.txt");
    l.swap(r);
    l >> line; std::cout << line << ' ';
    r >> line; std::cout << line << '\n';

    std::ofstream bad("a.txt", std::ios::in | std::ios::trunc);
    state("bad mode", bad);
    std::ofstream shut;
    shut << "nowhere";
    state("never opened", shut);
    std::filebuf fb;
    std::cout << (fb.open("a.txt", std::ios::in) != nullptr) << fb.is_open() << static_cast<char>(fb.sgetc()) << (fb.close() != nullptr) << (fb.close() == nullptr) << '\n';
    std::cout << std::remove("m.txt") << std::ifstream("m.txt").is_open() << '\n';
    std::ofstream("e.txt").close();
    std::ifstream e("e.txt");
    std::cout << e.peek() << e.eof() << e.fail() << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_charconv_integers", title: "T302: to_chars and from_chars for every integer type and base",
        code: c`#include <charconv>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>
template <typename T> static void show(T value, int base = 10) {
    char buffer[70];
    const std::to_chars_result all = std::to_chars(buffer, buffer + sizeof buffer, value, base);
    const std::string text(buffer, all.ptr);
    const int size = static_cast<int>(text.size());
    const auto exact = std::to_chars(buffer, buffer + size, value, base);
    const auto small = std::to_chars(buffer, buffer + size - 1, value, base);
    T back = 0;
    const std::from_chars_result r = std::from_chars(text.data(), text.data() + size, back, base);
    std::cout << text << ' ' << size << (exact.ec == std::errc()) << (exact.ptr == buffer + size) << (small.ec == std::errc::value_too_large)
              << (small.ptr == buffer + size - 1) << (r.ec == std::errc()) << (r.ptr == text.data() + size) << (back == value) << '\n';
}
template <typename T> static void limits() {
    for (int base : {2, 8, 10, 16, 36}) {
        show(std::numeric_limits<T>::min(), base);
        show(std::numeric_limits<T>::max(), base);
    }
}
template <typename T> static void read(std::string_view s, int base = 10) {
    T v = 55;
    const auto r = std::from_chars(s.data(), s.data() + s.size(), v, base);
    std::cout << '[' << s << "] base " << base << ": " << +v << ' ' << r.ptr - s.data() << ' ' << (r.ec == std::errc() ? "ok" : r.ec == std::errc::invalid_argument ? "invalid" : r.ec == std::errc::result_out_of_range ? "range" : "?") << '\n';
}
int main() {
    limits<signed char>();
    limits<unsigned char>();
    limits<short>();
    limits<unsigned short>();
    limits<int>();
    limits<unsigned>();
    limits<long>();
    limits<unsigned long>();
    limits<long long>();
    limits<unsigned long long>();
    for (int base = 2; base <= 36; ++base) show(-123456789LL * base, base);
    show('A');
    show(0, 7);
    read<int>("");
    read<int>("-");
    read<int>("--1");
    read<int>(" 1");
    read<int>("0x1f", 16);
    read<int>("1F", 16);
    read<int>("00000000000000000000000012");
    read<int>("-000");
    read<int>("2147483647");
    read<int>("2147483648");
    read<int>("-2147483648");
    read<int>("-2147483649rest");
    read<int>("99999999999999999999999999z");
    read<unsigned>("-1");
    read<unsigned>("4294967295");
    read<unsigned>("4294967296");
    read<signed char>("127");
    read<signed char>("128");
    read<signed char>("-128");
    read<unsigned char>("256");
    read<unsigned char>("255.5");
    read<short>("8000", 16);
    read<short>("-8000", 16);
    read<unsigned long long>("18446744073709551615");
    read<unsigned long long>("18446744073709551616");
    read<long long>("-9223372036854775808");
    read<long long>("-9223372036854775809");
    read<int>("129", 2);
    read<int>("789", 8);
    read<int>("Zz9", 36);
    char none[1];
    const auto r = std::to_chars(none, none, -5);
    std::cout << (r.ec == std::errc::value_too_large) << (r.ptr == none) << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_charconv_write_floats", title: "T303: Floating-point numbers written in every form",
        code: c`#include <charconv>
#include <iostream>
#include <limits>
#include <string>
template <typename... A> static std::string text(A... a) {
    char buffer[1600];
    const auto r = std::to_chars(buffer, buffer + sizeof buffer, a...);
    return r.ec == std::errc() ? std::string(buffer, r.ptr) : "too large";
}
template <typename T> static void forms(T v) {
    std::cout << text(v) << ' ' << text(v, std::chars_format::scientific) << ' ' << text(v, std::chars_format::fixed) << ' '
              << text(v, std::chars_format::general) << ' ' << text(v, std::chars_format::hex) << '\n';
}
template <typename T> static void precise(T v) {
    for (int p : {-1, 0, 1, 2, 3, 6, 15, 20}) {
        std::cout << p << ": " << text(v, std::chars_format::scientific, p) << ' ' << text(v, std::chars_format::fixed, p) << ' '
                  << text(v, std::chars_format::general, p) << ' ' << text(v, std::chars_format::hex, p) << '\n';
    }
}
/* How many characters a number needs: one fewer must fail and leave ptr at the end. */
template <typename... A> static void room(A... a) {
    char buffer[400];
    const int size = static_cast<int>(text(a...).size());
    int fits = 0;
    for (int n = 0; n < size; ++n) {
        const auto r = std::to_chars(buffer, buffer + n, a...);
        if (r.ec != std::errc::value_too_large || r.ptr != buffer + n) ++fits;
    }
    const auto r = std::to_chars(buffer, buffer + size, a...);
    std::cout << size << ' ' << fits << ' ' << (r.ec == std::errc() && r.ptr == buffer + size) << '\n';
}
int main() {
    for (double v : {0.0, -0.0, 1.0, -1.5, 0.1, 0.001, 0.0001, 0.00012345, 1e4, 1e5, 12345.0, 123400000.0, 1234000000.0, 1e15, 1e22, 1e23, 9007199254740991.0,
                     9007199254740993.0, 12345678901234567.0, 1.7976931348623157e308, 2.2250738585072014e-308, 5e-324, 1e-323, 1.0 / 3, 2.0 / 3, 9.5367431640625e-07,
                     999999.5, 1e6, 100000.0, 4503599627370496.5, 299792458.0, 6.02214076e23, 6.62607015e-34})
        forms(v);
    for (float v : {0.0f, 0.1f, 1.0f / 3, 16777216.0f, 3.4028235e38f, 1.17549435e-38f, 1e-45f, 1e10f, 3e10f, 0.3f, 8388608.0f, 1.5f, 123456792.0f}) forms(v);
    forms(2.5L);
    forms(std::numeric_limits<double>::infinity());
    forms(-std::numeric_limits<float>::infinity());
    forms(std::numeric_limits<double>::quiet_NaN());
    precise(0.0);
    precise(-2.5);
    precise(0.5);
    precise(9.995);
    precise(1234.5678);
    precise(0.000099996);
    precise(1e21);
    precise(1.99999988f);
    precise(5e-324);
    precise(std::numeric_limits<double>::max());
    precise(std::numeric_limits<double>::infinity());
    std::cout << text(5e-324, std::chars_format::fixed, 1080) << '\n';
    std::cout << text(5e-324, std::chars_format::scientific, 1080) << '\n';
    std::cout << text(5e-324, std::chars_format::general, 2000000) << '\n';
    std::cout << text(1.0, std::chars_format::fixed, 2000000000) << ' ' << text(1.0, std::chars_format::hex, 2000000000) << '\n';
    room(-1234.5);
    room(1e300);
    room(1e100, std::chars_format::fixed);
    room(3.25, std::chars_format::hex);
    room(3.25, std::chars_format::hex, 5);
    room(3.14159, std::chars_format::fixed, 3);
    room(3.14159, std::chars_format::scientific, 3);
    room(3.14159e30, std::chars_format::general, 3);
    room(-std::numeric_limits<double>::infinity());
    return 0;
}
`,
    }),
    tut({
        id: "t_charconv_read_floats", title: "T304: Floating-point numbers read from good and bad text",
        code: c`#include <charconv>
#include <cmath>
#include <iostream>
#include <string>
#include <string_view>
template <typename T> static void read(std::string_view s, std::chars_format format) {
    T v = 55;
    const auto r = std::from_chars(s.data(), s.data() + s.size(), v, format);
    char buffer[40];
    const auto w = std::to_chars(buffer, buffer + sizeof buffer, v);
    std::cout << ' ' << (std::isnan(v) ? "nan" : std::string(buffer, w.ptr)) << '/' << r.ptr - s.data() << '/'
              << (r.ec == std::errc() ? "ok" : r.ec == std::errc::invalid_argument ? "invalid" : r.ec == std::errc::result_out_of_range ? "range" : "?");
}
static void all(std::string_view s) {
    std::cout << (s.size() > 60 ? s.substr(0, 60) : s) << ':';
    for (auto format : {std::chars_format::general, std::chars_format::fixed, std::chars_format::scientific, std::chars_format::hex}) {
        read<double>(s, format);
        read<float>(s, format);
    }
    std::cout << '\n';
}
int main() {
    for (const char *s : {"", "-", "+1", " 1", ".", "-.", "1", "1.", ".5", "-.5e1", "1.5", "1.5.5", "1e5", "1E+5", "1e-5", "1e", "1e+", "1e-", "1e+-5", "1ee5",
                          "1e 5", "0", "-0", "-0.0", "0e999999999999", "1e999", "-1e999", "1e-999", "1e99999999999999999999", "1e-99999999999999999999", "inf", "-INF",
                          "infinity", "Infinit", "INFINITYx", "in", "nan", "-NaN", "nan()", "nan(ab_1)", "nan(ab", "nan(a-b)", "na", "0x10", "1.8p1", "ff.8p-2", "FFp+4", "1p", "1p+",
                          "1.fffffffffffff8p0", "1.fffffffffffff7p0", "1.ffffffp0", "1.fffffefp127", "1p-1074", "1p-1075", "1.8p-1075", "1.0000000000001p-1075", "1p-149", "1p-150", "1.1p-150",
                          "1p1024", "1p128", "0.0000000000000000000000001p100", "123456789abcdef0123456789.8", "1.7976931348623157e308", "1.7976931348623159e308", "3.4028235e38",
                          "3.40282356e38", "4.9e-324", "2.4703282292062327e-324", "2.4703282292062328e-324", "1.4e-45", "7.0064923216240853e-46",
                          "7.0064923216240854e-46", "7.0064923216240862e-46", "9007199254740993", "9007199254740992.9999999999999999999", "9007199254740993.00000000000000000000001",
                          "16777217", "16777217.0000000000000000000000000000000000001", "16777216.9999999999999999999999999999999", "16777219", "1.00000017881393432617187499",
                          "1.00000017881393432617187500", "1.00000017881393432617187501", "123abc", "0.1e1f", "00000.000001e+0000006"})
        all(s);
    for (const char *s : {"3.4028235677973366e38", "3.4028235677973367e38"}) { /* just below and at the middle between the largest float and the next power of two */
        read<float>(s, std::chars_format::general);
        read<float>(s, std::chars_format::scientific);
    }
    std::cout << "\n";
    all(std::string(1000, '0') + "1e-3");
    all("0." + std::string(1000, '0') + "1e1001");
    all("1" + std::string(1000, '0') + "e-1000");
    all("16777217." + std::string(1500, '0') + "1");
    all("16777217." + std::string(1500, '0') + "0");
    all(std::string(400, '9'));
    double d = 1;
    float f = 2;
    std::from_chars("1e999", "1e999" + 5, d);
    std::from_chars("1e-60", "1e-60" + 5, f);
    std::cout << d << ' ' << f << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_charconv_random", title: "T305: Random numbers to text and back",
        code: c`#include <charconv>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
static std::uint64_t state = 88172645463325252ULL;
static std::uint64_t next() {
    state ^= state << 13;
    state ^= state >> 7;
    return state ^= state << 17;
}
static std::uint64_t sum = 14695981039346656037ULL;
static void add(const char *first, const char *last) {
    for (; first != last; ++first) sum = (sum ^ static_cast<unsigned char>(*first)) * 1099511628211ULL;
}
/* Writes a number in every form, reads the short form back, and adds all the text to the sum. */
template <typename T, typename Bits> static int once(Bits bits) {
    T v, back = 0;
    std::memcpy(&v, &bits, sizeof v);
    if (v != v) return 0;
    char text[1200];
    char *const end = text + sizeof text;
    auto r = std::to_chars(text, end, v);
    add(text, r.ptr);
    const auto got = std::from_chars(text, r.ptr, back);
    const bool same = got.ec == std::errc() && got.ptr == r.ptr && std::memcmp(&back, &v, sizeof v) == 0;
    for (auto form : {std::chars_format::scientific, std::chars_format::fixed, std::chars_format::general, std::chars_format::hex}) {
        r = std::to_chars(text, end, v, form);
        add(text, r.ptr);
        r = std::to_chars(text, end, v, form, static_cast<int>(bits % 23));
        add(text, r.ptr);
    }
    return same ? 0 : 1;
}
int main() {
    int bad = 0;
    for (int i = 0; i < 400; ++i) {
        bad += once<double>(next());
        bad += once<float>(static_cast<std::uint32_t>(next()));
        bad += once<double>((next() & 0x800fffffffffffffULL) | (1023 + next() % 60) << 52);
    }
    for (int e = 0; e < 2047; e += 7) bad += once<double>(static_cast<std::uint64_t>(e) << 52);
    for (std::uint32_t e = 0; e < 255; ++e) bad += once<float>(e << 23);
    std::cout << bad << ' ' << sum << '\n';
    /* Random digits, read as float and as double. */
    for (int i = 0; i < 1500; ++i) {
        std::string text = std::to_string(next());
        if (i % 3 == 0) text += std::to_string(next());
        text.insert(next() % text.size(), ".");
        text += 'e' + std::to_string(static_cast<int>(next() % (i % 2 ? 90 : 640)) - (i % 2 ? 60 : 330));
        double d = 0;
        float f = 0;
        auto r = std::from_chars(text.data(), text.data() + text.size(), d);
        sum = sum * 31 + static_cast<unsigned>(r.ec == std::errc());
        r = std::from_chars(text.data(), text.data() + text.size(), f);
        sum = sum * 31 + static_cast<unsigned>(r.ec == std::errc());
        add(reinterpret_cast<const char *>(&d), reinterpret_cast<const char *>(&d + 1));
        add(reinterpret_cast<const char *>(&f), reinterpret_cast<const char *>(&f + 1));
    }
    std::cout << sum << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_error_codes", title: "T306: Error codes, conditions and categories of your own",
        code: c`#include <cerrno>
#include <iostream>
#include <string>
#include <system_error>
#include <unordered_set>
enum class Net { ok, slow, lost };
enum class Kind { retry = 1, stop };
namespace std {
template <> struct is_error_code_enum<Net> : true_type {};
template <> struct is_error_condition_enum<Kind> : true_type {};
}
class NetErrors : public std::error_category {
public:
    const char *name() const noexcept override { return "net"; }
    std::string message(int e) const override { return e == 1 ? "too slow" : e == 2 ? "connection lost" : "fine"; }
};
static const std::error_category &net_errors() {
    static const NetErrors it;
    return it;
}
class Kinds : public std::error_category {
public:
    const char *name() const noexcept override { return "kind"; }
    std::string message(int e) const override { return e == 1 ? "try again" : "give up"; }
    bool equivalent(const std::error_code &code, int kind) const noexcept override {
        const bool again = code == std::error_code(static_cast<int>(Net::slow), net_errors()) || code == std::errc::timed_out;
        return kind == static_cast<int>(Kind::retry) ? again : !again;
    }
};
static const std::error_category &kinds() {
    static const Kinds it;
    return it;
}
std::error_code make_error_code(Net e) { return {static_cast<int>(e), net_errors()}; }
std::error_condition make_error_condition(Kind k) { return {static_cast<int>(k), kinds()}; }
static std::error_code connect(int host) { return host == 0 ? Net::ok : host == 1 ? Net::slow : Net::lost; }
static void show(const std::error_code &e) { std::cout << e << ' ' << e.message() << ' ' << static_cast<bool>(e) << '\n'; }
int main() {
    for (int host = 0; host < 3; ++host) {
        const std::error_code e = connect(host);
        show(e);
        std::cout << (e == Kind::retry) << (e == Kind::stop) << (e != Net::slow) << (e == Net::lost) << (Kind::retry == e) << '\n';
    }
    std::error_code e;
    std::cout << (e.category() == std::system_category()) << e.value() << !e << e.message() << '\n';
    e = std::make_error_code(std::errc::no_such_file_or_directory);
    std::cout << e.category().name() << ' ' << e.message() << ' ' << (e.value() == ENOENT) << (e == std::errc::no_such_file_or_directory) << (e == std::errc::io_error) << '\n';
    const std::error_code raw(ENOENT, std::system_category());
    std::cout << raw.category().name() << ' ' << (raw == std::errc::no_such_file_or_directory) << (raw == e) << (raw != e)
              << (raw.default_error_condition() == std::errc::no_such_file_or_directory) << raw.default_error_condition().category().name() << '\n';
    e.assign(2, net_errors());
    show(e);
    e.clear();
    std::cout << e.value() << e.category().name() << '\n';
    std::error_condition c = std::errc::permission_denied;
    std::cout << c.message() << ' ' << c.category().name() << ' ' << static_cast<bool>(c) << (c == std::errc::permission_denied) << (c != std::error_condition()) << '\n';
    c = Kind::stop;
    std::cout << c.message() << ' ' << c.value() << '\n';
    c.clear();
    std::cout << c.category().name() << c.value() << '\n';
    for (std::errc x : {std::errc::argument_out_of_domain, std::errc::result_out_of_range, std::errc::invalid_argument, std::errc::file_exists, std::errc::timed_out, std::errc::not_enough_memory,
                        std::errc::value_too_large, std::errc::broken_pipe, std::errc::wrong_protocol_type, std::errc::illegal_byte_sequence, std::errc::too_many_symbolic_link_levels,
                        std::errc::address_family_not_supported, std::errc::owner_dead, std::errc::not_supported, std::errc::operation_would_block, std::errc::resource_deadlock_would_occur})
        std::cout << std::make_error_condition(x).message() << '\n';
    std::unordered_set<std::error_code> seen;
    seen.insert(Net::slow);
    seen.insert(Net::lost);
    seen.insert(Net::slow);
    std::cout << seen.size() << seen.count(Net::lost) << seen.count(Net::ok) << (std::hash<std::error_condition>()(std::error_condition(7, kinds())) == 7) << '\n';
    std::cout << (std::error_code(1, net_errors()) < std::error_code(2, net_errors())) << (std::error_condition(2, kinds()) < std::error_condition(1, kinds())) << '\n';
    std::cout << std::is_error_code_enum_v<Net> << std::is_error_code_enum_v<std::errc> << std::is_error_condition_enum_v<std::errc> << std::is_error_code_enum_v<std::io_errc> << '\n';
    const std::error_code stream = std::io_errc::stream;
    std::cout << stream << ' ' << stream.message() << ' ' << (stream == std::io_errc::stream) << ' ' << std::make_error_condition(std::io_errc::stream).category().name() << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_charconv_readings", title: "T307: Reading measurements without exceptions",
        code: c`#include <charconv>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>
struct Reading { int id; double value; };
/* Takes one number off the front of the line. */
template <typename T> static std::errc take(std::string_view &line, T &value) {
    const auto [end, error] = std::from_chars(line.data(), line.data() + line.size(), value);
    if (error == std::errc()) line.remove_prefix(static_cast<std::size_t>(end - line.data()));
    return error;
}
static std::optional<Reading> parse(std::string_view line, std::string &why) {
    Reading r{};
    if (const std::errc e = take(line, r.id); e != std::errc()) {
        why = "id: " + std::make_error_code(e).message();
        return std::nullopt;
    }
    if (line.empty() || line.front() != ',') {
        why = "no comma";
        return std::nullopt;
    }
    line.remove_prefix(1);
    if (const std::errc e = take(line, r.value); e != std::errc()) {
        why = "value: " + std::make_error_code(e).message();
        return std::nullopt;
    }
    if (!line.empty()) {
        why = "extra text '" + std::string(line) + "'";
        return std::nullopt;
    }
    return r;
}
static void append(std::string &out, double value) {
    char buffer[32];
    const auto r = std::to_chars(buffer, buffer + sizeof buffer, value, std::chars_format::fixed, 2);
    out.append(buffer, r.ptr);
}
int main() {
    std::vector<Reading> good;
    for (std::string_view line : {"1,20.5", "2,-3.25e1", "3,.5", "x,1", "4;5", "5,abc", "99999999999,1", "6,1e999", "7,1.5kg", "8,-0"}) {
        std::string why;
        if (const auto r = parse(line, why)) good.push_back(*r);
        else std::cout << line << " -> " << why << '\n';
    }
    std::string report;
    double total = 0;
    for (const Reading &r : good) {
        report += '#';
        report += std::to_string(r.id);
        report += ' ';
        append(report, r.value);
        report += '\n';
        total += r.value;
    }
    append(report, total / static_cast<double>(good.size()));
    std::cout << report << '\n';
    constexpr auto both = std::chars_format::fixed | std::chars_format::scientific;
    std::cout << (both == std::chars_format::general) << ((both & std::chars_format::hex) == std::chars_format()) << ((both ^ std::chars_format::fixed) == std::chars_format::scientific) << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_enum_lists", title: "T308: Enumerators made from earlier ones",
        code: c`#include <cstdio>
#include <type_traits>
enum class Mode : unsigned char { read = 1, write = 2, both = read | write, all = both + 4, last = ~read & 0xff, wide = sizeof(read) };
enum Old { first = 3, second = first * 2, third = second + first };
enum Fixed : long long { big = 1LL << 40, bigger = big * 2, size = sizeof(big) };
template <int N> struct Box {
    enum class In { a = N, b = a * 2, c };
    enum { x = N + 1, y = x * x };
    static constexpr In get() { return In::c; }
};
constexpr Mode operator|(Mode a, Mode b) { return Mode(int(a) + int(b) + 100); }
int main() {
    enum class Local { p = 7, q = p % 4 };
    static_assert(std::is_same_v<decltype(Mode::read), Mode>);
    static_assert(std::is_same_v<decltype(big), Fixed>);
    std::printf("%d %d %d %d\n", int(Mode::both), int(Mode::all), int(Mode::last), int(Mode::wide));
    std::printf("%d %d %lld %d\n", second, third, (long long)bigger, int(size));
    std::printf("%d %d %d %d\n", int(Box<5>::In::b), int(Box<5>::get()), Box<3>::y, int(Local::q));
    std::printf("%d\n", int(Mode::read | Mode::write));
    return 0;
}
`,
    }),
    tut({
        id: "t_deleted_functions", title: "T309: Deleted overloads of ordinary functions",
        code: c`#include <cstdio>
struct R { int v; };
R make(bool, int = 10) = delete;
R make(char *, bool, int = 10) = delete;
R make(char *, int v, int more = 10) { return {v + more}; }
namespace n {
R get(bool) = delete;
R get(int v) { return {v}; }
}
int main() {
    char c = 'x';
    std::printf("%d %d\n", make(&c, 3).v, n::get(4).v);
    return 0;
}
`,
    }),
    tut({
        id: "t_ratio_arithmetic", title: "T310: Fractions known when compiling",
        code: c`#include <iostream>
#include <ratio>
#include <type_traits>
template <typename R> static void show(const char *name) { std::cout << name << ' ' << R::num << '/' << R::den << '\n'; }
#define SHOW(...) show<__VA_ARGS__>(#__VA_ARGS__)
using Third = std::ratio<1, 3>;
using Half = std::ratio<2, 4>;
using Minus = std::ratio<10, -15>;
template <typename A, typename B> static void order() {
    std::cout << std::ratio_equal_v<A, B> << std::ratio_not_equal_v<A, B> << std::ratio_less_v<A, B> << std::ratio_less_equal_v<A, B> << std::ratio_greater_v<A, B>
              << std::ratio_greater_equal_v<A, B> << ' ';
}
int main() {
    SHOW(Half);
    SHOW(Minus);
    SHOW(std::ratio<0, -7>);
    SHOW(std::ratio<-6, -4>);
    SHOW(std::ratio<5>);
    SHOW(std::ratio_add<Third, Half>);
    SHOW(std::ratio_subtract<Third, Half>);
    SHOW(std::ratio_subtract<Third, Third>);
    SHOW(std::ratio_multiply<Minus, Half>);
    SHOW(std::ratio_divide<Minus, Half>);
    SHOW(std::ratio_divide<Third, Minus>);
    SHOW(std::ratio_multiply<std::exa, std::atto>);
    SHOW(std::ratio_divide<std::tera, std::mega>);
    SHOW(std::ratio_add<std::ratio<1, 4000000000000000000>, std::ratio<3, 4000000000000000000>>);
    SHOW(std::ratio_add<std::ratio<9000000000000000000, 7>, std::ratio<-9000000000000000000, 7>>);
    SHOW(std::ratio_multiply<std::ratio<3000000000000000000, 7>, std::ratio<7, 1500000000000000000>>);
    SHOW(std::atto);
    SHOW(std::femto);
    SHOW(std::pico);
    SHOW(std::nano);
    SHOW(std::micro);
    SHOW(std::milli);
    SHOW(std::centi);
    SHOW(std::deci);
    SHOW(std::deca);
    SHOW(std::hecto);
    SHOW(std::kilo);
    SHOW(std::mega);
    SHOW(std::giga);
    SHOW(std::tera);
    SHOW(std::peta);
    SHOW(std::exa);
    order<Third, Half>();
    order<Half, std::ratio<1, 2>>();
    order<Minus, std::ratio<-1, 2>>();
    order<std::ratio<-1, 2>, Half>();
    order<std::ratio<0>, Minus>();
    order<std::ratio<9223372036854775806, 9223372036854775807>, std::ratio<9223372036854775805, 9223372036854775806>>();
    order<std::ratio<-9223372036854775806, 9223372036854775807>, std::ratio<-9223372036854775805, 9223372036854775806>>();
    order<std::ratio<7, 3>, std::ratio<12, 5>>();
    std::cout << '\n';
    static_assert(std::is_same_v<Half::type, std::ratio<1, 2>> && !std::is_same_v<Half, std::ratio<1, 2>>);
    static_assert(std::is_same_v<std::ratio_add<Half, Half>, std::ratio<1>>);
    static_assert(std::is_same_v<decltype(Half::num), const std::intmax_t>);
    static_assert(std::is_base_of_v<std::true_type, std::ratio_less<Third, Half>> && std::ratio_equal<Half, Half>::value);
    constexpr const std::intmax_t *p = &Half::den;
    std::cout << *p << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_chrono_conversions", title: "T311: Durations of every unit, converted and rounded",
        code: c`#include <chrono>
#include <cstdint>
#include <iostream>
#include <limits>
#include <type_traits>
namespace c = std::chrono;
using namespace std::literals;
template <typename D> static void show(const char *name, D d) { std::cout << name << ": " << d.count() << " x " << D::period::num << '/' << D::period::den << ' ' << std::is_floating_point_v<typename D::rep> << '\n'; }
#define SHOW(x) show(#x, x)
using Frames = c::duration<int, std::ratio<1, 60>>;
using Shake = c::duration<double, std::ratio<1, 100000000>>;
constexpr long long total() {
    c::milliseconds t = 3s;
    t += 20ms;
    t -= 1s;
    t *= 3;
    t /= 2;
    ++t;
    t--;
    --t;
    t++;
    t %= 1s;
    t %= 7;
    return t.count();
}
int main() {
    SHOW(1h + 1min);
    SHOW(1min - 90s);
    SHOW(Frames(30) + 250ms);
    SHOW(Frames(90) * 2);
    SHOW(3 * 1.5s);
    SHOW(2.5 * 3ms);
    SHOW(100ms / 7);
    SHOW(100ms / 8.0);
    SHOW(1h % 7);
    SHOW(1h % 7s);
    SHOW(-(5us));
    SHOW(+(5ns));
    SHOW(1.5h);
    SHOW(0.5min);
    SHOW(2.25ms);
    SHOW(7.0us);
    SHOW(9.5ns);
    std::cout << 1h / 1min << ' ' << 1s / 300ms << ' ' << 1.0s / 300ms << ' ' << Frames(61) / 1s << '\n';
    std::cout << total() << '\n';
    static_assert(total() == 2);
    std::cout << (1h == 60min) << (1h != 3600s) << (59min < 1h) << (Frames(60) <= 1s) << (Frames(61) > 1s) << (1ms >= 1001us) << '\n';
    SHOW(c::duration_cast<c::seconds>(-1999ms));
    SHOW(c::duration_cast<Frames>(1s));
    SHOW(c::duration_cast<c::milliseconds>(Frames(1)));
    SHOW(c::duration_cast<c::hours>(std::chrono::nanoseconds::max()));
    SHOW(c::duration_cast<Shake>(1us));
    SHOW(c::duration_cast<c::seconds>(2.99s));
    SHOW(c::floor<c::seconds>(-1500ms));
    SHOW(c::ceil<c::seconds>(-1500ms));
    SHOW(c::round<c::seconds>(-1500ms));
    SHOW(c::round<c::seconds>(-2500ms));
    SHOW(c::round<c::seconds>(1501ms));
    SHOW(c::floor<c::seconds>(4s));
    SHOW(c::ceil<c::seconds>(4.01s));
    SHOW(c::abs(-3h));
    SHOW(c::duration<float>(1h));
    SHOW(c::duration<double>(Frames(1)));
    SHOW(c::duration<std::int8_t>::max());
    SHOW(c::duration<short>::min());
    std::cout << (c::duration<double>::max().count() == std::numeric_limits<double>::max()) << (c::duration<double>::min().count() < 0) << c::duration_values<int>::zero() << '\n';
    static_assert(std::is_convertible_v<c::seconds, c::milliseconds> && !std::is_convertible_v<c::milliseconds, c::seconds>);
    static_assert(std::is_convertible_v<c::milliseconds, c::duration<double>> && !std::is_convertible_v<c::duration<double>, c::seconds>);
    static_assert(!std::is_convertible_v<int, c::seconds> && std::is_constructible_v<c::seconds, int> && !std::is_constructible_v<c::seconds, double>);
    static_assert(std::is_constructible_v<c::duration<double>, int> && !std::is_convertible_v<Frames, c::milliseconds>);
    static_assert(!std::is_convertible_v<c::duration<int, std::exa>, c::duration<int, std::atto>>);
    static_assert(std::is_same_v<std::common_type_t<Frames, c::milliseconds>::period, std::ratio<1, 3000>>);
    static_assert(std::is_same_v<decltype(1s + 1.0ms), c::duration<long double, std::milli>>);
    static_assert(std::is_same_v<c::duration<int, std::ratio<2, 4>>::period, std::ratio<1, 2>>);
    static_assert(c::treat_as_floating_point_v<double> && !c::treat_as_floating_point_v<int>);
    static_assert(std::is_trivially_copyable_v<c::seconds> && sizeof(c::seconds) == 8 && sizeof(Frames) == 4);
    const c::seconds zero{};
    std::cout << zero.count() << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_chrono_timers", title: "T312: A clock of your own, timers and dates",
        code: c`#include <chrono>
#include <ctime>
#include <functional>
#include <iostream>
#include <map>
#include <string>
#include <type_traits>
using namespace std::chrono_literals;
namespace chrono = std::chrono;
/* A clock that only moves when it is told to. */
struct GameClock {
    using duration = chrono::milliseconds;
    using rep = duration::rep;
    using period = duration::period;
    using time_point = chrono::time_point<GameClock>;
    static constexpr bool is_steady = true;
    static inline duration passed{0};
    static time_point now() noexcept { return time_point(passed); }
};
class Timers {
    std::multimap<GameClock::time_point, std::string> due_;
public:
    template <typename Rep, typename Period> void after(chrono::duration<Rep, Period> d, std::string name) {
        due_.emplace(GameClock::now() + chrono::ceil<GameClock::duration>(d), std::move(name));
    }
    void run() {
        while (!due_.empty() && due_.begin()->first <= GameClock::now()) {
            std::cout << due_.begin()->first.time_since_epoch().count() << ' ' << due_.begin()->second << '\n';
            due_.erase(due_.begin());
        }
    }
};
template <typename Clock> static bool ticks() {
    const auto a = Clock::now();
    auto b = Clock::now();
    while (b == a) b = Clock::now();
    return b > a;
}
int main() {
    Timers timers;
    timers.after(1.5s, "door opens");
    timers.after(16667us, "frame");
    timers.after(1min, "night");
    timers.after(1500ms, "music");
    for (const auto step : {16ms, 1ms, 1483ms, 60000ms}) {
        GameClock::passed += step;
        timers.run();
    }
    constexpr chrono::time_point<GameClock, chrono::seconds> a(90s);
    constexpr GameClock::time_point b = a - 250ms;
    static_assert(b < a && a > b && b <= a && a >= b && a != b && !(a == b));
    static_assert(std::is_same_v<decltype(a - b), chrono::milliseconds>);
    std::cout << (a - b).count() << ' ' << (2h + a).time_since_epoch().count() << ' ' << chrono::floor<chrono::minutes>(b).time_since_epoch().count() << ' '
              << chrono::ceil<chrono::minutes>(b).time_since_epoch().count() << ' ' << chrono::round<chrono::seconds>(b).time_since_epoch().count() << ' '
              << chrono::time_point_cast<chrono::seconds>(b).time_since_epoch().count() << '\n';
    GameClock::time_point t;
    t += 5ms;
    t -= 7ms;
    std::cout << t.time_since_epoch().count() << (GameClock::time_point::min() < t) << (GameClock::time_point::max() > t) << '\n';
    static_assert(std::is_convertible_v<decltype(a), GameClock::time_point> && !std::is_convertible_v<GameClock::time_point, chrono::time_point<GameClock, chrono::seconds>>);
    static_assert(!std::is_convertible_v<chrono::system_clock::time_point, chrono::steady_clock::time_point>);
    static_assert(std::is_same_v<std::common_type_t<decltype(a), GameClock::time_point>, GameClock::time_point>);
    static_assert(chrono::steady_clock::is_steady && !chrono::system_clock::is_steady);
    static_assert(std::is_same_v<chrono::steady_clock::duration, chrono::nanoseconds> && std::is_same_v<chrono::system_clock::duration, chrono::microseconds>);
    static_assert(std::is_same_v<chrono::high_resolution_clock, chrono::steady_clock>);
    std::cout << ticks<chrono::steady_clock>() << ticks<chrono::system_clock>() << '\n';
    const std::time_t wall = std::time(nullptr);
    const auto gap = chrono::system_clock::now() - chrono::system_clock::from_time_t(wall);
    std::cout << (chrono::abs(gap) < 3s) << '\n';
    const std::time_t day = chrono::system_clock::to_time_t(chrono::system_clock::time_point(1000000000s));
    char text[40];
    std::strftime(text, sizeof text, "%Y-%m-%d %H:%M:%S", std::gmtime(&day));
    std::cout << text << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_variable_template_specs", title: "T313: Variable templates with specialised values",
        code: c`#include <cstdio>
#include <string>
#include <type_traits>
#include <vector>
namespace lib {
struct Point { int x, y; };
template <typename T> inline constexpr bool cheap = std::is_arithmetic_v<T>;
template <typename T> inline constexpr const char *name_of = "something";
template <typename T, typename = void> inline constexpr int rank = 0;
template <typename T> inline constexpr int rank<T, std::enable_if_t<std::is_pointer_v<T>>> = 1 + rank<std::remove_pointer_t<T>>;
template <typename... T> inline constexpr int total = 0;
template <typename T, typename... R> inline constexpr int total<T, R...> = sizeof(T) + total<R...>;
template <typename T, int N> int counter = N;
template <int N> int counter<char, N>{N * 100};
}
template <> inline constexpr bool lib::cheap<lib::Point> = true;
namespace lib {
template <> inline constexpr const char *name_of<int> = "int";
template <typename T> inline constexpr const char *name_of<std::vector<T>> = name_of<T>;
template <> inline constexpr auto name_of<char> = 'c';
template <> inline const std::string name_of<std::string> = std::string("str") + "ing";
}
struct Box {
    template <typename T> static constexpr int size = 1;
    template <typename T> static constexpr int size<T[]> = -1;
    template <typename T, std::size_t N> static constexpr int size<T[N]> = int(N) * size<T>;
};
template <typename T> const char *speed() {
    if constexpr (lib::cheap<T>) return "copy";
    else return "refer";
}
int main() {
    std::printf("%s %s %s\n", speed<int>(), speed<lib::Point>(), speed<Box>());
    std::printf("%s %s %s %c %s\n", lib::name_of<int>, lib::name_of<double>, lib::name_of<std::vector<std::vector<int>>>, lib::name_of<char>, lib::name_of<std::string>.c_str());
    std::printf("%d %d %d\n", lib::rank<int>, lib::rank<int **>, lib::rank<const char *>);
    std::printf("%d %d\n", lib::total<>, lib::total<char, int, double>);
    lib::counter<char, 3>++;
    std::printf("%d %d %d\n", lib::counter<int, 3>, lib::counter<char, 3>, lib::counter<char, 4>);
    std::printf("%d %d %d\n", Box::size<int>, Box::size<int[]>, Box::size<int[2][3]>);
    return 0;
}
`,
    }),
    tut({
        id: "t_every_engine", title: "T314: Every random engine: seeds, skipping and saving",
        code: c`#include <cstdint>
#include <iostream>
#include <random>
#include <sstream>
#include <type_traits>
#include <vector>
using namespace std;

template <typename Engine> void check(const char *name) {
    using Number = typename Engine::result_type;
    static_assert(is_unsigned_v<Number>);
    Engine a, b(Number(77)), c;
    cout << name << ' ' << a() << ' ' << b() << ' ' << uint64_t(Engine::min()) << ' ' << uint64_t(Engine::max());
    seed_seq words{ 5, -6, 7 };
    Engine d(words);
    cout << ' ' << d();
    a.seed(words);
    cout << ' ' << (a == d);
    d.seed(words);
    cout << (a == d) << (a != c);
    a.discard(37);
    for (int i = 0; i < 37; ++i) d();
    cout << (a == d);
    stringstream text;
    text << a << ' ' << 12;
    Engine e;
    int after = 0;
    text >> e >> after;
    cout << (a == e) << (a() == e()) << ' ' << after;
    a.seed();
    cout << (a == c);
    a.seed(Number(0));
    cout << ' ' << a();
    istringstream bad("oops");
    Engine kept = a;
    bad >> a;
    cout << ' ' << bad.fail() << (a == kept) << '\n';
}

using hexbits = independent_bits_engine<mt19937, 5, unsigned>;
using widebits = independent_bits_engine<minstd_rand0, 64, unsigned long long>;
using narrow = independent_bits_engine<mt19937_64, 13, unsigned short>;
using odd_table = shuffle_order_engine<mt19937_64, 7>;
using even_table = shuffle_order_engine<mt19937_64, 16>;
using small_table = shuffle_order_engine<mt19937, 3>;
using thrifty = discard_block_engine<minstd_rand, 10, 3>;
using drand = linear_congruential_engine<uint64_t, 25214903917ull, 11, 281474976710656ull>;
using full = linear_congruential_engine<uint32_t, 1664525, 1013904223, 0>;
using knuth = linear_congruential_engine<uint64_t, 6364136223846793005ull, 1442695040888963407ull, 18446744073709551557ull>;
using tiny = linear_congruential_engine<unsigned short, 75, 74, 65521>;

int main() {
    check<minstd_rand0>("minstd_rand0");
    check<minstd_rand>("minstd_rand");
    check<mt19937>("mt19937");
    check<mt19937_64>("mt19937_64");
    check<ranlux24_base>("ranlux24_base");
    check<ranlux48_base>("ranlux48_base");
    check<ranlux24>("ranlux24");
    check<ranlux48>("ranlux48");
    check<knuth_b>("knuth_b");
    check<default_random_engine>("default");
    check<hexbits>("hexbits");
    check<widebits>("widebits");
    check<narrow>("narrow");
    check<odd_table>("odd_table");
    check<even_table>("even_table");
    check<small_table>("small_table");
    check<thrifty>("thrifty");
    check<drand>("drand");
    check<tiny>("tiny");
    full f(1);
    cout << f() << ' ' << f() << ' ' << (full(3) == full(3)) << '\n';
    knuth k(99);
    cout << k() << ' ' << k() << ' ' << k() << '\n';
    cout << minstd_rand::multiplier << ' ' << minstd_rand::increment << ' ' << minstd_rand::modulus << ' ' << minstd_rand::default_seed << '\n';
    cout << mt19937::word_size << ' ' << mt19937::state_size << ' ' << mt19937::shift_size << ' ' << mt19937::mask_bits << ' ' << mt19937::xor_mask
         << ' ' << mt19937::tempering_u << ' ' << mt19937::tempering_d << ' ' << mt19937::tempering_s << ' ' << mt19937::tempering_b << ' '
         << mt19937::tempering_t << ' ' << mt19937::tempering_c << ' ' << mt19937::tempering_l << ' ' << mt19937::initialization_multiplier << '\n';
    cout << ranlux24_base::word_size << ' ' << ranlux24_base::short_lag << ' ' << ranlux24_base::long_lag << ' ' << ranlux24_base::default_seed
         << ' ' << ranlux24::block_size << ' ' << ranlux24::used_block << ' ' << knuth_b::table_size << '\n';
    ranlux24 lux;
    lux();
    ranlux24_base inside = lux.base();
    cout << inside() << ' ' << (knuth_b().base() == minstd_rand0()) << '\n';
    thrifty from_copy(minstd_rand(8)), from_seed(8);
    cout << (from_copy == from_seed) << ' ' << from_copy() << '\n';

    vector<int> given{ 1, 2, 3, 4, 5 };
    seed_seq s1(given.begin(), given.end()), s2;
    vector<uint32_t> out(6);
    for (size_t n : { 1, 2, 6, 8, 40, 70, 630 }) {
        out.assign(n, 0);
        s1.generate(out.begin(), out.end());
        cout << n << ' ' << out.front() << ' ' << out.back() << " | ";
        s2.generate(out.begin(), out.end());
        cout << out.front() << ' ' << out.back() << '\n';
    }
    s1.param(ostream_iterator<unsigned>(cout, ","));
    cout << s1.size() << s2.size() << '\n';
    cout << generate_canonical<double, 53>(k) << ' ' << generate_canonical<float, 24>(f) << ' ';
    minstd_rand m;
    cout << generate_canonical<double, 10>(m) << ' ' << generate_canonical<double, 53>(m) << '\n';
}
`,
    }),
    tut({
        id: "t_every_distribution", title: "T315: Every distribution, saved and restored",
        code: c`#include <array>
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <vector>
using namespace std;

/* Prints results, their mean, and whether a saved copy goes on in the same way. */
template <typename Dist> void check(const char *name, Dist d) {
    mt19937 engine(12345);
    minstd_rand other(9);
    cout << left << setw(18) << name << right;
    for (int i = 0; i < 5; ++i) cout << ' ' << +d(engine);
    cout << " |";
    for (int i = 0; i < 3; ++i) cout << ' ' << +d(other);
    double sum = 0;
    for (int i = 0; i < 1000; ++i) sum += double(d(engine));
    cout << " | " << sum / 1000;
    stringstream text;
    text << d;
    Dist e;
    text >> e;
    mt19937 same = engine;
    bool equal = d == e && !(d != e) && !text.fail();
    for (int i = 0; i < 4; ++i) equal = equal && d(engine) == e(same);
    typename Dist::param_type p = d.param();
    Dist f(p), g;
    g.param(p);
    equal = equal && f.param() == g.param() && !(p != g.param()) && f == g;
    d.reset();
    f.reset();
    same = engine;
    for (int i = 0; i < 4; ++i) equal = equal && d(engine, p) == f(same);
    static_assert(is_same_v<typename Dist::param_type::distribution_type, Dist>);
    cout << ' ' << equal << '\n';
}

int main() {
    check("int", uniform_int_distribution<int>(-5, 5));
    check("int default", uniform_int_distribution<>());
    check("short", uniform_int_distribution<short>(1, 1000));
    check("unsigned", uniform_int_distribution<unsigned>());
    check("long long", uniform_int_distribution<long long>(-4000000000LL, 9000000000LL));
    check("uint64", uniform_int_distribution<unsigned long long>());
    check("one value", uniform_int_distribution<int>(7, 7));
    check("real", uniform_real_distribution<>(2.5, 7.5));
    check("float", uniform_real_distribution<float>(-1, 1));
    check("bernoulli", bernoulli_distribution(0.8));
    check("binomial", binomial_distribution<int>(40, 0.25));
    check("binomial all", binomial_distribution<int>(9, 1.0));
    check("binomial none", binomial_distribution<short>(9, 0.0));
    check("geometric", geometric_distribution<int>(0.05));
    check("negative few", negative_binomial_distribution<int>(3, 0.4));
    check("negative many", negative_binomial_distribution<int>(30, 0.4));
    check("poisson small", poisson_distribution<int>(2.5));
    check("poisson large", poisson_distribution<long long>(250));
    check("poisson ten", poisson_distribution<int>(10.5));
    check("exponential", exponential_distribution<double>(0.25));
    check("gamma below 1", gamma_distribution<double>(0.5, 3));
    check("gamma 1", gamma_distribution<double>(1, 2));
    check("gamma above 1", gamma_distribution<float>(4.5f, 2));
    check("weibull", weibull_distribution<double>(2, 5));
    check("extreme value", extreme_value_distribution<double>(1, 2));
    check("normal", normal_distribution<double>(-3, 0.5));
    check("normal float", normal_distribution<float>(10, 2));
    check("lognormal", lognormal_distribution<double>(1.5, 0.25));
    check("chi squared", chi_squared_distribution<double>(6));
    check("cauchy", cauchy_distribution<double>(5, 1));
    check("fisher f", fisher_f_distribution<double>(5, 9));
    check("student t", student_t_distribution<double>(4));
    check("discrete", discrete_distribution<int>({ 40, 10, 0, 50 }));
    check("discrete one", discrete_distribution<>({ 3 }));
    check("discrete rule", discrete_distribution<int>(5, 0, 10, [](double x) { return x * x; }));
    const array<double, 4> edges{ 0, 1, 5, 10 };
    const vector<int> weights{ 5, 1, 3, 2 };
    check("steps", piecewise_constant_distribution<double>(edges.begin(), edges.end(), weights.begin()));
    check("steps list", piecewise_constant_distribution<double>({ -1.0, 0.0, 4.0 }, [](double x) { return 5 - x; }));
    check("steps rule", piecewise_constant_distribution<float>(4, 0, 8, [](float x) { return x; }));
    check("steps default", piecewise_constant_distribution<>());
    check("slopes", piecewise_linear_distribution<double>(edges.begin(), edges.end(), weights.begin()));
    check("slopes list", piecewise_linear_distribution<double>({ -1.0, 0.0, 4.0 }, [](double x) { return 5 - x; }));
    check("slopes rule", piecewise_linear_distribution<float>(4, 0, 8, [](float x) { return x; }));
    check("slopes default", piecewise_linear_distribution<>());
}
`,
    }),
    tut({
        id: "t_distribution_parts", title: "T316: Limits, parameters and saved form of distributions",
        code: c`#include <iomanip>
#include <iostream>
#include <limits>
#include <random>
#include <vector>
using namespace std;

template <typename Dist> void limits_of(const char *name, const Dist &d) {
    cout << name << ' ' << +d.min() << " to " << +d.max() << " saved as " << d << '\n';
}

template <typename T> void show(const char *name, const vector<T> &values) {
    cout << name;
    for (T v : values) cout << ' ' << v;
    cout << '\n';
}

int main() {
    uniform_int_distribution<int> die(1, 6);
    limits_of("die", die);
    cout << die.a() << die.b() << ' ' << (die == uniform_int_distribution<int>(1, 6)) << (die != uniform_int_distribution<int>(1, 7)) << '\n';
    limits_of("real", uniform_real_distribution<double>(0.1, 2));
    limits_of("bernoulli", bernoulli_distribution(0.3));
    binomial_distribution<int> tries(12, 0.1);
    limits_of("binomial", tries);
    cout << tries.t() << ' ' << tries.p() << '\n';
    limits_of("geometric", geometric_distribution<short>(0.2));
    negative_binomial_distribution<int> failures(4, 0.7);
    limits_of("negative", failures);
    cout << failures.k() << ' ' << failures.p() << '\n';
    limits_of("poisson", poisson_distribution<int>(3.3));
    limits_of("exponential", exponential_distribution<double>(1.7));
    gamma_distribution<double> gamma(2, 3);
    limits_of("gamma", gamma);
    cout << gamma.alpha() << ' ' << gamma.beta() << ' ' << exponential_distribution<>().lambda() << ' ' << poisson_distribution<>(6).mean() << '\n';
    limits_of("weibull", weibull_distribution<double>());
    limits_of("extreme", extreme_value_distribution<double>());
    limits_of("normal", normal_distribution<double>(4, 2));
    lognormal_distribution<double> log(4, 2);
    limits_of("lognormal", log);
    cout << log.m() << ' ' << log.s() << ' ' << normal_distribution<>().mean() << normal_distribution<>().stddev() << '\n';
    limits_of("chi", chi_squared_distribution<double>(2));
    limits_of("cauchy", cauchy_distribution<double>());
    limits_of("fisher", fisher_f_distribution<double>(2, 7));
    cout << fisher_f_distribution<>(2, 7).m() << fisher_f_distribution<>(2, 7).n() << student_t_distribution<>(3).n() << '\n';
    limits_of("student", student_t_distribution<double>());

    discrete_distribution<int> loot{ 1, 2, 5 };
    limits_of("discrete", loot);
    show("chances", loot.probabilities());
    show("chances", discrete_distribution<>().probabilities());
    piecewise_constant_distribution<double> steps({ 0.0, 1.0, 3.0 }, [](double x) { return x + 1; });
    limits_of("steps", steps);
    show("intervals", steps.intervals());
    show("densities", steps.densities());
    const vector<double> single{ 4 };
    piecewise_linear_distribution<double> slopes(2, 0, 4, [](double x) { return 4 - x; }), plain(single.begin(), single.end(), single.begin());
    limits_of("slopes", slopes);
    show("intervals", slopes.intervals());
    show("densities", slopes.densities());
    show("plain", plain.intervals());

    /* A normal distribution makes two numbers at a time and keeps one. */
    mt19937 engine(4);
    normal_distribution<double> bell(0, 1);
    double first = bell(engine);
    cout << (bell == normal_distribution<double>(0, 1)) << ' ' << first << ' ' << bell << '\n';
    bell.reset();
    cout << (bell == normal_distribution<double>(0, 1)) << '\n';

    /* The same distribution object, used with other limits for one call. */
    using Limits = uniform_int_distribution<int>::param_type;
    for (int sides : { 4, 6, 20, 100 }) cout << die(engine, Limits(1, sides)) << ' ';
    cout << die.max() << '\n' << hex << setfill('*') << setw(6) << die << '/' << setw(4) << 255 << '\n';
}
`,
    }),
    tut({
        id: "t_random_programs", title: "T317: Dice, a bank queue and an engine of your own",
        code: c`#include <algorithm>
#include <functional>
#include <iomanip>
#include <iostream>
#include <map>
#include <numeric>
#include <queue>
#include <random>
#include <string>
#include <vector>

/* A source of random numbers with the calls a small game needs. */
class Random {
    std::mt19937 engine_;
public:
    explicit Random(unsigned seed) : engine_(seed) {}
    int between(int low, int high) { return std::uniform_int_distribution(low, high)(engine_); }
    double real(double low, double high) { return std::uniform_real_distribution(low, high)(engine_); }
    bool chance(double p) { return std::bernoulli_distribution(p)(engine_); }
    template <typename Items> const auto &pick(const Items &items) { return items[between(0, int(items.size()) - 1)]; }
    std::mt19937 &engine() { return engine_; }
};

/* An engine written by hand works with the distributions of the library. */
struct Counter {
    using result_type = unsigned char;
    static constexpr result_type min() { return 0; }
    static constexpr result_type max() { return 99; }
    result_type next = 0;
    result_type operator()() { return next = result_type((next + 37) % 100); }
};

struct Bank {
    double waited = 0, idle = 0;
    int served = 0;
};

static Bank run_bank(Random &random, double minutes) {
    std::exponential_distribution<double> gap(1 / 3.0);
    std::normal_distribution<double> service(2.5, 0.5);
    std::queue<double> line;
    Bank bank;
    double next = gap(random.engine()), free_at = 0;
    while (next < minutes) {
        line.push(next);
        next += gap(random.engine());
        while (!line.empty() && std::max(free_at, line.front()) < next) {
            const double start = std::max(free_at, line.front());
            bank.idle += std::max(0.0, line.front() - free_at);
            bank.waited += start - line.front();
            free_at = start + std::max(0.1, service(random.engine()));
            line.pop();
            ++bank.served;
        }
    }
    return bank;
}

int main() {
    std::cout << std::fixed << std::setprecision(3);
    Random random(2024);
    std::vector<int> deck(52);
    std::iota(deck.begin(), deck.end(), 0);
    std::shuffle(deck.begin(), deck.end(), random.engine());
    for (int i = 0; i < 5; ++i) std::cout << "A23456789TJQK"[deck[i] % 13] << "SHDC"[deck[i] / 13] << ' ';
    std::cout << '\n';

    const std::vector<std::string> names{ "Ada", "Bo", "Cy" };
    std::map<std::string, int> wins;
    for (int i = 0; i < 300; ++i) ++wins[random.pick(names)];
    for (const auto &[name, count] : wins) std::cout << name << '=' << count << ' ';
    std::cout << random.real(0, 10) << ' ' << random.chance(1.0) << random.chance(0.0) << '\n';

    const Bank bank = run_bank(random, 480);
    std::cout << bank.served << " served, " << bank.waited / bank.served << " waited, " << bank.idle << " idle\n";

    auto roll = std::bind(std::uniform_int_distribution<int>(1, 6), std::mt19937(5));
    std::map<int, int> totals;
    for (int i = 0; i < 2000; ++i) {
        const int a = roll(), b = roll();
        ++totals[a + b];
    }
    for (const auto &[total, count] : totals) std::cout << std::setw(2) << total << ' ' << std::string(count / 20, '*') << '\n';

    Counter counter;
    std::uniform_int_distribution<int> digit(0, 9), wide(0, 100000);
    std::cout << digit(counter) << digit(counter) << digit(counter) << ' ' << wide(counter) << ' '
              << std::generate_canonical<double, 53>(counter) << '\n';

    double sum = 0, squares = 0;
    std::normal_distribution bell(10.0, 2.0);
    for (int i = 0; i < 20000; ++i) {
        const double x = bell(random.engine());
        sum += x;
        squares += x * x;
    }
    const double mean = sum / 20000;
    std::cout << mean << ' ' << std::sqrt(squares / 20000 - mean * mean) << '\n';

    std::random_device device;
    std::seed_seq seeds{ device(), device(), device() };
    std::mt19937 unknown(seeds), clock(device());
    bool varied = false;
    for (int i = 0; i < 8; ++i) varied = varied || unknown() != clock();
    std::cout << varied << ' ' << (device.min() == 0) << ' ' << device.max() << ' ' << (device.entropy() >= 0) << '\n';
}
`,
    }),
    tut({
        id: "t_list_ctor_templates", title: "T318: Constructor templates that take a list",
        code: c`#include <cstdio>
#include <initializer_list>
#include <type_traits>
struct A {
    int n;
    template <typename T> A(std::initializer_list<T> l) : n(int(l.size())) {}
};
struct B {
    int n;
    template <typename T, typename = std::enable_if_t<std::is_integral_v<T>>> B(std::initializer_list<T> l) : n(int(l.size())) {}
};
struct C {
    int n;
    C() : n(0) {}
    template <typename T> C(std::initializer_list<T> l) : C(l.begin(), l.end()) {}
    template <typename I> C(I a, I b) : n(int(b - a) * 10) {}
};
int main() {
    A a{ 1, 2, 3 };
    A a2({ 1.5, 2.5 });
    B b{ 4, 5 };
    C c{ 1, 2, 3 }, c2{}, c3{ 7, 8 };
    std::printf("%d %d %d %d %d %d\n", a.n, a2.n, b.n, c.n, c2.n, c3.n);
}
`,
    }),
    tut({
        id: "t_step_operators", title: "T319: ++ and -- on every type, with values that wrap",
        code: c`#include <cstdio>
struct bits { unsigned a : 3; int b : 4; unsigned c : 5; unsigned long long d : 40; };
struct box { unsigned char c; short s; float f; double d; unsigned char *p; };
int calls = 0;
static box &use(box &b) { ++calls; return b; }
template <typename T> static T climb(T v) { v++; T w = ++v; return T(w-- + --v); }
enum Small : unsigned char { one = 1 };
int main() {
    unsigned char u = 255;
    signed char s = 127;
    unsigned short h = 65535;
    int pre = ++u, post = s++;
    std::printf("%d %d %d %d %d\n", pre, u, post, s, h++);
    std::printf("%d %d\n", h, u-- == 0 ? u : -1);
    bits v = { 7, 7, 3, 0 };
    pre = ++v.a;
    post = v.c++;
    v.b++;
    v.d--;
    std::printf("%d %d %u %d %u %llu\n", pre, post, v.a, v.b, v.c, (unsigned long long)v.d);
    box b = { 254, 32767, 1.5f, 2.5, &u };
    ++use(b).c;
    use(b).c++;
    int old = use(b).s++;
    std::printf("%d %d %d %d\n", b.c, old, b.s, calls);
    float f = use(b).f++;
    double d = --use(b).d;
    (++b.f) += 2;
    (--b.d) *= 3;
    std::printf("%g %g %g %g %d\n", f, d, b.f, b.d, calls);
    unsigned char row[3] = { 255, 0, 255 };
    unsigned char *at = row;
    ++*at++;
    (*at)--;
    int &&r = ++row[2];
    std::printf("%d %d %d %d %d\n", row[0], row[1], row[2], r, int(at - row));
    unsigned char &ref = ++row[0];
    ref = 255;
    ref++;
    std::printf("%d %g %d %d\n", row[0], climb(1.25), climb<signed char>(126), climb<unsigned short>(65534));
    static unsigned char once = 255;
    static double total = 1;
    once++, ++total, total++;
    char16_t wide = 0xffff;
    wide++;
    int n = 0;
    for (unsigned char i = 250; i != 4; ++i) ++n;
    for (float x = 0; x < 3; x++) ++n;
    std::printf("%d %g %d %d\n", once, total, wide, n);
}
`,
    }),
    tut({
        id: "t_bit_field_values", title: "T320: The value of an assignment to a bit-field",
        code: c`#include <cstdio>
struct Bits {
    unsigned a : 3;
    int b : 4;
    unsigned c : 5;
    bool on : 1;
};
static int calls = 0;
static Bits kept = { 7, 7, 3, false };
static Bits &use() { ++calls; return kept; }
static int next(int v) { return ++calls + v; }

int main() {
    unsigned char u = 255;
    signed char s = 127;
    float f = 1.5f;
    Bits v = { 7, 7, 3, true };
    int a = (u += 1), b = (s += 1), c = int(v.a += 1), d = (v.b += 1);
    f += 1;
    std::printf("%d %d %d %d %d %d %d %d %g\n", a, u, b, s, c, v.a, d, v.b, f);
    int e = int(use().a = 9u), g = (use().b = next(20)), h = int(use().c -= 5);
    std::printf("%d %d %d %d %d %d calls %d\n", e, kept.a, g, kept.b, h, kept.c, calls);
    int i = use().a++, j = --use().b, k = use().on = next(5);
    std::printf("%d %d %d %d %d %d calls %d\n", i, kept.a, j, kept.b, k, kept.on, calls);
    Bits *at = &v;
    unsigned x = (at->a = at->c = 31);
    std::printf("%u %d %d %d\n", x, v.a, v.c, v.b);
    int rounds = 0;
    for (at->a = 0; at->a != 7; ++at->a) ++rounds;
    std::printf("%d\n", rounds);
}
`,
    }),
    tut({
        id: "t_complex_types", title: "T321: std::complex of every number type: operators, literals, reading and printing",
        code: c`#include <complex>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <type_traits>
#include <vector>
using namespace std;
using namespace std::complex_literals;

template <typename T> static void arithmetic(const char *name) {
    using C = complex<T>;
    C a(3, -4), b(1, 2), none, whole = T(5);
    const T k = 2;
    cout << name << ": " << a + b << a - b << a * b << a / b << +a << -a << none << whole << '\n';
    cout << a + k << a - k << a * k << a / k << k + a << k - a << k * a << (C(k) / b == k / b) << '\n';
    C c = a;
    c += b, c -= T(1), c *= b, c /= T(5);
    cout << c;
    c = T(7);
    cout << c;
    c *= c;
    c.imag(-3);
    c.real(c.real() + 1);
    cout << c << ' ' << real(c) << ' ' << imag(c) << ' ' << (a == b) << (a != b) << (whole == T(5)) << (T(5) == whole) << (whole != k) << (k != whole) << '\n';
    static_assert(is_same_v<typename C::value_type, T>);
    static_assert(sizeof(C) == 2 * sizeof(T));
}

struct Counter {
    int v = 0;
    Counter(int n = 0) : v(n) {}
    Counter &operator+=(const Counter &o) { v += o.v; return *this; }
};

int main() {
    arithmetic<double>("double");
    arithmetic<float>("float");
    arithmetic<long double>("long double");
    complex<float> f = { 1.5f, 2.5f };
    complex<double> d = f;
    complex<float> narrow(d);
    d += f;
    d = f;
    d *= complex<long double>(2, 0);
    cout << d << narrow << complex<double>(complex<long double>(1, 2)) << '\n';
    cout << 2i + 1.5 << 1.5i * 2i << 3if << 2.5if << (3.0L + 4il == complex<long double>(3, 4)) << 1.25il << '\n';
    static_assert(is_same_v<decltype(1i), complex<double>> && is_same_v<decltype(1if), complex<float>> && is_same_v<decltype(1.0il), complex<long double>>);
    static_assert(is_same_v<decltype(conj(3)), complex<double>> && is_same_v<decltype(real(2.0f)), float> && is_same_v<decltype(norm(3)), double>);
    static_assert(is_same_v<decltype(pow(complex<float>(), 2)), complex<double>> && is_same_v<decltype(pow(2.0f, complex<float>())), complex<float>>);
    static_assert(is_convertible_v<complex<float>, complex<double>> && !is_convertible_v<complex<double>, complex<float>>);
    constexpr complex<double> fixed_one(1, -1);
    static_assert(fixed_one.real() == 1 && fixed_one.imag() == -1 && fixed_one == complex<double>(1, -1));
    cout << real(4) << imag(4) << ' ' << arg(-1.0) << ' ' << arg(2) << ' ' << norm(3) << ' ' << conj(2.5) << proj(-1.5) << '\n';

    complex<int> grid(2, 3), step(0, 1);
    for (int i = 0; i < 4; ++i) cout << (grid *= step);
    cout << grid + step << grid - 1 << grid / complex<int>(1, 1) << norm(grid) << '\n';
    complex<Counter> counts(1, 2);
    counts += complex<Counter>(3, 4);
    cout << counts.real().v << counts.imag().v << '\n';

    cout << fixed << setprecision(2) << setw(16) << d << '|' << left << setw(16) << setfill('*') << d << '|' << showpos << d << noshowpos << '\n';
    double parts[2] = { 1, 2 };
    reinterpret_cast<complex<double> &>(parts) *= 2.0;
    cout << parts[0] << ' ' << parts[1] << ' ' << reinterpret_cast<double (&)[2]>(d)[1] << '\n';

    for (const char *text : { "(1,2)", " ( 3 , 4 ) x", "5.5", "(6)", "(7,8", "(9;1)", "(,1)", "abc", "" }) {
        istringstream in(text);
        complex<double> v(-1, -1);
        in >> v;
        cout << v << (in.fail() ? " fail" : " ok") << (in.eof() ? " eof" : "") << "; ";
    }
    cout << '\n';
    wostringstream wide;
    wide << complex<double>(1, 2);
    cout << wide.str().size() << '\n';
}
`,
    }),
    tut({
        id: "t_complex_functions", title: "T322: Every function of std::complex, with infinities and NaN",
        code: c`#include <cmath>
#include <complex>
#include <iomanip>
#include <iostream>
#include <limits>
using C = std::complex<double>;

static void part(double v) {
    if (std::isnan(v)) std::cout << "nan";
    else std::cout << (v == 0 && !std::signbit(v) ? 0.0 : v);
}
template <typename T> static void show(const std::complex<T> &z) {
    std::cout << " (";
    part(double(z.real()));
    std::cout << ',';
    part(double(z.imag()));
    std::cout << ')';
}
/* Shows parts that are almost 0 as 0. */
template <typename T> static void near(const std::complex<T> &z) {
    const T re = z.real(), im = z.imag();
    show(std::complex<T>(std::abs(re) < T(1e-7) ? T(0) : re, std::abs(im) < T(1e-7) ? T(0) : im));
}
template <typename T> static void all(const std::complex<T> &z) {
    const bool far = std::isinf(z.real()) != std::isinf(z.imag()) && !std::isnan(z.real()) && !std::isnan(z.imag());
    near(sqrt(z)), near(exp(z)), show(log(z)), show(log10(z)), show(proj(z)), show(conj(z));
    std::cout << "\n ";
    if (!far) near(sin(z)), near(cos(z));
    near(tan(z)), near(asin(z)), near(acos(z)), near(atan(z));
    std::cout << "\n ";
    if (!far) near(sinh(z)), near(cosh(z));
    near(tanh(z)), show(asinh(z)), show(acosh(z)), show(atanh(z));
    std::cout << "\n  ";
    part(double(abs(z)));
    std::cout << ' ';
    part(double(arg(z)));
    std::cout << ' ';
    part(double(norm(z)));
    std::cout << '\n';
}

int main() {
    const double inf = std::numeric_limits<double>::infinity(), nan = std::nan("");
    std::cout << std::setprecision(10);
    for (C z : { C(1.5, -2), C(-0.3, 0.7), C(-4, 0), C(-4, -0.0), C(0, 1), C(1, 0), C(-1, 0), C(20, 3) }) {
        std::cout << z << ':';
        all(z);
    }
    std::cout << std::setprecision(4);
    for (std::complex<float> z : { std::complex<float>(1.5f, -2), std::complex<float>(-0.25f, 0.5f) }) {
        std::cout << z << ':';
        all(z);
    }
    std::cout << "special\n";
    const double odd[] = { 0, -0.0, 1, -1, inf, -inf, nan };
    for (double re : odd) for (double im : odd) {
        part(re);
        std::cout << ',';
        part(im);
        std::cout << ':';
        all(C(re, im));
    }
    std::cout << "products and quotients\n";
    for (double re : odd) for (double im : odd) {
        const C z(re, im);
        show(z * C(2, -1)), show(z * C(inf, 1)), show(z * C(nan, inf)), show(z / C(2, 0)), show(z / C(0, 0)), show(z / C(1, -inf)), show(C(1, 2) / z);
        std::cout << '\n';
    }
    show(C(1e300, 1e300) / C(1e300, -1e300)), show(C(1e-300, 2e-300) / C(3e-300, 1e-300)), show(C(1e200, 1) * C(1e200, 1));
    std::cout << "\npow";
    show(pow(C(1, 2), C(0.5, -1))), show(pow(C(1, 2), 3)), show(pow(2.0, C(0, 1))), show(pow(C(0, 1), 2.0)), show(pow(C(-8, 0), 1.0 / 3));
    std::cout << "\npolar";
    show(std::polar(2.0)), show(std::polar(2.0, 1.0)), show(std::polar(-1.0, 1.0)), show(std::polar(inf, 0.0)), show(std::polar(inf, nan)), show(std::polar(1.0, inf)), show(std::polar(0.0, 5.0));
    std::cout << '\n';
}
`,
    }),
    tut({
        id: "t_valarray_all", title: "T323: Constructors, operators and members of std::valarray",
        code: c`#include <algorithm>
#include <iostream>
#include <iterator>
#include <numeric>
#include <string>
#include <type_traits>
#include <utility>
#include <valarray>
using namespace std;

template <typename T> static void show(const char *name, const valarray<T> &v) {
    cout << name << " [" << v.size() << "]:";
    for (const T &x : v) cout << ' ' << x;
    cout << '\n';
}
static int twice(int x) { return 2 * x; }
static int minus_one(const int &x) { return x - 1; }

int main() {
    const int raw[] = { 4, 8, 15, 16, 23, 42 };
    valarray<int> none, zeros(3), filled(7, 2), from(raw, 6), list = { 1, 2, 3 }, copy = from, moved = std::move(copy);
    show("none", none), show("zeros", zeros), show("filled", filled), show("from", from), show("list", list), show("moved", moved);
    valarray guessed(raw, 4);
    static_assert(is_same_v<decltype(guessed), valarray<int>> && is_same_v<valarray<int>::value_type, int>);
    show("guessed", guessed);

    const valarray<int> a = { 12, 7, -5, 9 }, b = { 3, 2, 4, 1 };
    show("a + b", valarray<int>(a + b)), show("a - b", valarray<int>(a - b)), show("a * b", valarray<int>(a * b));
    show("a / b", valarray<int>(a / b)), show("a % b", valarray<int>(a % b)), show("a ^ b", valarray<int>(a ^ b));
    show("a & b", valarray<int>(a & b)), show("a | b", valarray<int>(a | b)), show("a << b", valarray<int>((a + 5) << b)), show("a >> b", valarray<int>(a >> b));
    show("a + 1", valarray<int>(a + 1)), show("20 - a", valarray<int>(20 - a)), show("100 / b", valarray<int>(100 / b)), show("9 % b", valarray<int>(9 % b));
    show("1 << b", valarray<int>(1 << b)), show("-a", valarray<int>(-a)), show("+a", valarray<int>(+a)), show("~a", valarray<int>(~a));
    show("!(a > 8)", valarray<bool>(!(a > 8)));
    show("a == b", valarray<bool>(a == b)), show("a != 7", valarray<bool>(a != 7)), show("a < b", valarray<bool>(a < b)), show("3 <= b", valarray<bool>(3 <= b));
    show("a >= b", valarray<bool>(a >= b)), show("and", valarray<bool>(a > 0 && b > 1)), show("or", valarray<bool>(a < 0 || b == 1)), show("and one", valarray<bool>((a > 0) && true));

    valarray<int> c = a;
    c += b, c -= 1, c *= b, c /= 2, c %= 50, c ^= b, c |= 1, c &= 63, c <<= 2, c >>= b;
    show("changed", c);
    c += 1, c *= 2, c /= b, c -= b, c %= b, c ^= 5, c |= b, c &= b, c <<= b, c >>= 1;
    show("changed again", c);
    cout << a.sum() << ' ' << a.min() << ' ' << a.max() << ' ' << (a * b).sum() << ' ' << (a - b).max() << '\n';

    show("shift 1", a.shift(1)), show("shift -2", a.shift(-2)), show("shift 9", a.shift(9)), show("shift 0", a.shift(0));
    show("cshift 1", a.cshift(1)), show("cshift -1", a.cshift(-1)), show("cshift 6", a.cshift(6)), show("cshift -7", a.cshift(-7));
    show("apply", a.apply(twice)), show("apply ref", a.apply(minus_one)), show("apply lambda", a.apply([](int x) { return x * x; }));

    c = { 5, 1, 4 };
    show("list again", c);
    c = 9;
    show("all 9", c);
    c = a;
    c = c;
    show("a again", c);
    c.resize(2);
    show("resized", c);
    c.resize(3, 6);
    show("sixes", c);
    c.swap(list);
    swap(c, zeros);
    show("swapped", c), show("list", list), show("zeros", zeros);
    c = std::move(zeros);
    show("taken", c);

    valarray<int> s = { 5, 2, 9, 1 };
    sort(begin(s), end(s));
    cout << accumulate(begin(as_const(s)), end(as_const(s)), 0) << ' ' << *begin(s) << ' ' << s[3] << '\n';
    s[0] = 100;
    ++s[1];
    show("sorted", s);
    valarray<string> words = { "wasm", "icc" };
    words += string("!");
    show("words", valarray<string>(words + words)), show("long word", valarray<string>(words.sum(), 1));
    valarray<valarray<int>> nested(valarray<int>{ 1, 2 }, 2);
    nested[1] = nested[0] * 10;
    show("row", nested[1]);
}
`,
    }),
    tut({
        id: "t_valarray_parts", title: "T324: Slices, masks and chosen elements of a valarray, and its functions",
        code: c`#include <cmath>
#include <complex>
#include <iomanip>
#include <iostream>
#include <valarray>
using namespace std;

template <typename T> static void show(const char *name, const valarray<T> &v) {
    cout << name << ':';
    for (const T &x : v) cout << ' ' << x;
    cout << '\n';
}
static valarray<int> count(int n) {
    valarray<int> v(n);
    for (int i = 0; i < n; ++i) v[i] = i;
    return v;
}

int main() {
    const slice part(1, 3, 2), none;
    cout << part.start() << part.size() << part.stride() << none.size() << '\n';
    const valarray<int> fixed_v = count(24);
    valarray<int> v = fixed_v;
    show("const slice", valarray<int>(fixed_v[part])), show("slice", valarray<int>(v[slice(20, 3, -4)]));
    const valarray<size_t> sizes = { 2, 3 }, strides = { 12, 4 };
    const gslice block(1, sizes, strides), empty_block;
    cout << block.start() << ' ' << block.size().sum() << ' ' << block.stride().max() << ' ' << empty_block.size().size() << '\n';
    show("const gslice", valarray<int>(fixed_v[block])), show("gslice", valarray<int>(v[block]));
    show("cube", valarray<int>(fixed_v[gslice(0, { 2, 2, 2 }, { 12, 4, 1 })]));
    show("const mask", valarray<int>(fixed_v[fixed_v % 7 == 0])), show("mask", valarray<int>(v[v > 20]));
    const valarray<size_t> at = { 9, 3, 3, 0 };
    show("const picked", valarray<int>(fixed_v[at])), show("picked", valarray<int>(v[at]));

    v[slice(0, 4, 1)] = 7;
    v[slice(4, 4, 1)] = valarray<int>{ 40, 41, 42, 43 };
    v[slice(8, 2, 1)] = v[slice(4, 2, 1)];
    show("set", v);
    v[slice(0, 4, 2)] += valarray<int>{ 1, 2, 3, 4 }, v[slice(0, 4, 2)] -= valarray<int>{ 1, 1, 1, 1 }, v[slice(0, 4, 2)] *= valarray<int>{ 2, 2, 2, 2 };
    v[slice(0, 2, 1)] /= valarray<int>{ 2, 3 }, v[slice(0, 2, 1)] %= valarray<int>{ 5, 5 }, v[slice(0, 2, 1)] ^= valarray<int>{ 1, 1 };
    v[slice(0, 2, 1)] |= valarray<int>{ 8, 8 }, v[slice(0, 2, 1)] &= valarray<int>{ 12, 15 }, v[slice(0, 2, 1)] <<= valarray<int>{ 1, 2 }, v[slice(0, 2, 1)] >>= valarray<int>{ 0, 1 };
    show("slices", v);
    v = fixed_v;
    v[block] = 0, v[block] += valarray<int>{ 1, 2, 3, 4, 5, 6 }, v[block] *= valarray<int>{ 1, 1, 1, 2, 2, 2 };
    v[v > 20] = -1, v[v == 0] += valarray<int>{ 50 }, v[v % 5 == 0] = valarray<int>(9, 24);
    v[at] = 60, v[at] -= valarray<int>{ 1, 2, 3, 4 };
    show("blocks", v);
    valarray<int> u(v[slice(2, 5, 1)]);
    show("from slice", u);
    u = v[slice(1, 5, 4)], u[2] = -8;
    show("slice into 5", u);
    valarray<int> w(5);
    w = fixed_v[fixed_v < 5];
    show("from mask", w);
    u[valarray<bool>{ true, false, true, false, false }] = valarray<int>(u[valarray<bool>{ false, false, false, true, true }]);
    show("mask to mask", u);

    const valarray<double> x = { 0.25, 0.5, 1 }, y = { 2, -1, 0.5 };
    cout << setprecision(6);
    show("abs", valarray<double>(abs(-y))), show("sqrt", valarray<double>(sqrt(x))), show("exp", valarray<double>(exp(x)));
    show("log", valarray<double>(log(x))), show("log10", valarray<double>(log10(x * 10))), show("sin", valarray<double>(sin(x)));
    show("cos", valarray<double>(cos(x))), show("tan", valarray<double>(tan(x))), show("asin", valarray<double>(asin(x)));
    show("acos", valarray<double>(acos(x))), show("atan", valarray<double>(atan(x))), show("sinh", valarray<double>(sinh(x)));
    show("cosh", valarray<double>(cosh(x))), show("tanh", valarray<double>(tanh(x)));
    show("atan2", valarray<double>(atan2(x, y))), show("atan2 one", valarray<double>(atan2(x, 1.0))), show("one atan2", valarray<double>(atan2(1.0, y)));
    show("pow", valarray<double>(pow(x, y))), show("pow one", valarray<double>(pow(x, 2.0))), show("one pow", valarray<double>(pow(2.0, y)));
    show("mixed", valarray<double>((x * 2.0 + y) / (1.0 + x * x) - 0.5)), show("not zero", valarray<bool>(x != y && x > 0.25));
    valarray<complex<double>> z = { { 1, 2 }, { 0, -1 } };
    z *= complex<double>(0, 1);
    show("complex", z), show("complex sum", valarray<complex<double>>(z.sum(), 1)), show("complex sqrt", valarray<complex<double>>(sqrt(z)));
}
`,
    }),
    tut({
        id: "t_valarray_programs", title: "T325: A matrix, the game of life and the Mandelbrot set",
        code: c`#include <complex>
#include <cstddef>
#include <iomanip>
#include <iostream>
#include <string>
#include <valarray>

/* A matrix whose rows and columns are slices of one valarray. */
class Matrix {
    std::size_t rows_, cols_;
    std::valarray<double> cells_;
public:
    Matrix(std::size_t rows, std::size_t cols) : rows_(rows), cols_(cols), cells_(rows * cols) {}
    Matrix(std::size_t rows, std::size_t cols, std::initializer_list<double> v) : rows_(rows), cols_(cols), cells_(v) {}
    std::slice_array<double> row(std::size_t r) { return cells_[std::slice(r * cols_, cols_, 1)]; }
    std::slice_array<double> col(std::size_t c) { return cells_[std::slice(c, rows_, cols_)]; }
    std::valarray<double> row(std::size_t r) const { return cells_[std::slice(r * cols_, cols_, 1)]; }
    std::valarray<double> col(std::size_t c) const { return cells_[std::slice(c, rows_, cols_)]; }
    Matrix operator*(const Matrix &o) const {
        Matrix res(rows_, o.cols_);
        for (std::size_t r = 0; r < rows_; ++r)
            for (std::size_t c = 0; c < o.cols_; ++c) res.cells_[r * o.cols_ + c] = (row(r) * o.col(c)).sum();
        return res;
    }
    Matrix turned() const {
        Matrix res(cols_, rows_);
        for (std::size_t r = 0; r < rows_; ++r) res.col(r) = row(r);
        return res;
    }
    void print() const {
        for (std::size_t r = 0; r < rows_; ++r) {
            for (double v : row(r)) std::cout << std::setw(7) << v;
            std::cout << '\n';
        }
    }
};

/* Game of life on a ring-shaped board, one row at a time. */
static std::valarray<int> next(const std::valarray<int> &board, int width) {
    std::valarray<int> around(board.size());
    for (int dy : { -width, 0, width })
        for (int dx : { -1, 0, 1 })
            if (dy != 0 || dx != 0) around += board.cshift(dy + dx);
    std::valarray<int> res(board.size());
    res[around == 3 || (around == 2 && board == 1)] = 1;
    return res;
}

int main() {
    const Matrix a(2, 3, { 1, 2, 3, 4, 5, 6 });
    Matrix t = a.turned();
    t.print();
    (a * t).print();
    t.row(0) *= std::valarray<double>{ 10, 100 };
    t.print();

    std::valarray<int> board(30);
    const std::valarray<std::size_t> glider = { 1, 8, 12, 13, 14 };
    board[glider] = 1;
    for (int step = 0; step < 3; ++step) {
        for (std::size_t i = 0; i < board.size(); ++i) std::cout << (board[i] ? '#' : '.') << (i % 6 == 5 ? "\n" : "");
        std::cout << "alive " << board.sum() << '\n';
        board = next(board, 6);
    }

    const std::string shades = " .:-=+*#%@";
    for (double im = -1.2; im <= 1.2; im += 0.3) {
        std::string line;
        for (double re = -2.1; re <= 0.7; re += 0.07) {
            const std::complex<double> c(re, im);
            std::complex<double> z;
            std::size_t n = 0;
            while (n < 27 && std::norm(z) <= 4) z = z * z + c, ++n;
            line += shades[n / 3];
        }
        std::cout << line << '|' << '\n';
    }
}
`,
    }),
    tut({
        id: "t_assert_everywhere", title: "T326: assert in constant, member and template functions, switched off and on",
        code: c`#include <cassert>
#include <iostream>
#include <memory>
#include <vector>
struct Handle {
    int id;
    explicit operator bool() const { return id != 0; }
};
constexpr int root(int n) {
    assert(n >= 0);
    int r = 0;
    while ((r + 1) * (r + 1) <= n) ++r;
    return r;
}
static_assert(root(50) == 7);
template <typename T> T last(const std::vector<T> &v) {
    assert(!v.empty() && "a last element needs one");
    return v.back();
}
class Stack {
    std::vector<int> items;
public:
    ~Stack() { assert(items.size() < 3); }
    void push(int v) { items.push_back(v), assert(last(items) == v); }
    int pop() {
        assert(!items.empty());
        int v = items.back();
        return items.pop_back(), v;
    }
};
#define NDEBUG
#include <cassert>
static int without(int n) {
    assert(++n == 100);
    assert(this is not even code);
    return n;
}
#undef NDEBUG
#include <assert.h>
static int with(int n) {
    assert(++n == 2);
    return n;
}
int main() {
    const Handle h = { 4 };
    const auto p = std::make_unique<int>(3);
    int value = 5, *raw = &value;
    assert(h);
    assert(p), assert(raw), assert(value);
    int steps = 0;
    assert(++steps == 1);
    if (steps) assert(steps == 1);
    else assert(steps == 0);
    auto half = [](int n) { assert(n % 2 == 0); return n / 2; };
    Stack s;
    s.push(8), s.push(half(6));
    std::cout << steps << ' ' << s.pop() << ' ' << s.pop() << ' ' << root(17) << '\n';
    std::cout << without(steps) << ' ' << with(steps) << '\n';
    return 0;
}
`,
    }),
    tut({
        id: "t_func_names", title: "T327: __func__ in every kind of function",
        code: c`#include <cstdio>
static void show(const char *f) { std::puts(f); }
struct Kind {};
struct A {
    int v = 0;
    A() { show(__func__); }
    A(int);
    ~A();
    A &operator=(int) { show(__func__); return *this; }
    int operator()(int) { show(__func__); return 1; }
    int operator[](int);
    bool operator==(const A &) const { show(__func__); return true; }
    A operator-() { show(__func__); return *this; }
    A &operator++() { show(__func__); return *this; }
    A &operator<<=(int) { show(__func__); return *this; }
    operator int() const { show(__func__); return 1; }
    operator unsigned long long **() const { show(__func__); return nullptr; }
    operator const Kind &() const { show(__func__); static Kind k = {}; return k; }
    explicit operator const char *() const { show(__func__); return ""; }
    static void *operator new(std::size_t n) { show(__func__); return ::operator new(n); }
    static void operator delete(void *p) { show(__func__); ::operator delete(p); }
};
A::A(int) { show(__func__); }
A::~A() { show(__func__); }
int A::operator[](int) { show(__func__); return 1; }
template <typename T> struct B {
    B() { show(__func__); }
    ~B() { show(__func__); }
    template <typename U> void call(U) { show(__func__); }
    struct In { In() { show(__func__); } ~In() { show(__func__); } } in;
};
namespace n {
int operator""_km(unsigned long long) { show(__func__); return 1; }
template <typename T> T same(T v) { show(__func__); return v; }
struct Out { friend void operator+(Out, int) { show(__func__); } friend void pal(Out) { show(__func__); } };
}
int main() {
    show(__func__);
    A a, b(1);
    a = 1, a(1), a[1], (void)(a == b), -a, ++a, a <<= 1, (void)int(a), (void)static_cast<const char *>(a);
    (void)a.operator unsigned long long **(), (void)a.operator const Kind &();
    delete new A;
    B<int> c;
    c.call(1.5);
    using namespace n;
    1_km, same(2);
    n::Out() + 1, pal(n::Out());
    [] { show(__func__); }();
    std::printf("%d %d\n", int(sizeof __func__), int(__func__[0]));
}
`,
    }),
    tut({
        id: "t_reference_casts", title: "T328: Casts to reference types, written in every way",
        code: c`#include <cstdio>
#include <cstring>
#include <utility>
struct Text { char s[8]; };
struct Box {
    long long pad = -1;
    int v = 5;
    Text t = { "box" };
    double half = 0.5;
    operator int &() { std::puts("int &"); return v; }
    operator const int &() const { std::puts("const int &"); return v; }
    explicit operator Text &() { std::puts("Text &"); return t; }
    operator double() const { std::puts("double"); return half; }
};
struct Base { int b = 1; };
struct Kid : Base { int k = 2; operator char &() { static char c = 'c'; return c; } };
enum Color { red, green };
int main() {
    Box x;
    const Box y;
    static_cast<int &>(x) = 7;
    ((int &)static_cast<int &>(x))++;
    std::printf("%d %d %d\n", x.v, static_cast<const int &>(y), static_cast<const int &>(x));
    std::printf("%s %s\n", static_cast<Text &>(x).s, static_cast<Text &&>(static_cast<Text &>(x)).s);
    std::printf("%g %g\n", static_cast<const double &>(x), static_cast<double &&>(y));
    (int &)x = 70;
    std::printf("%d %s %g\n", (const int &)x, ((Text &)x).s, (double)x);
    Kid k;
    Base &b = static_cast<Base &>(k);
    b.b = 10;
    static_cast<Kid &>(b).k = 20;
    ((Kid &)b).k += 1;
    ((Base &)k).b += 1;
    std::printf("%d %d %c\n", k.b, k.k, static_cast<char &>(k));
    int n = 3;
    static_cast<int &>(n) = 4;
    (int &)n += 1;
    long big = 0x01020304;
    unsigned char &low = (unsigned char &)big;
    low = 9;
    std::printf("%d %lx %d\n", n, big, reinterpret_cast<unsigned char &>(big));
    Color c = green;
    std::printf("%d %d\n", (int &)c, reinterpret_cast<int &>(c));
    const int fixed[2] = { 1, 2 };
    std::printf("%d %g\n", ((const int (&)[2])fixed)[1], (const double &)n);
    std::printf("%d\n", ((int &&)n) + static_cast<int &&>(n));
    float f = 1.0f;
    std::printf("%x\n", (unsigned &)f);
}
`,
    }),
    tut({
        id: "t_array_conversions", title: "T329: Conversion functions to references to arrays",
        code: c`#include <cstdio>
struct Box {
    int v[3] = { 1, 2, 3 };
    using Row = int (&)[3];
    using View = const int (&)[3];
    operator Row() { std::puts("row"); return v; }
    operator View() const { std::puts("view"); return v; }
};
static int sum(const int (&a)[3]) { return a[0] + a[1] + a[2]; }
template <int N> static int twice(int (&a)[N]) { for (int &x : a) x *= 2; return N; }
int main() {
    Box b;
    const Box c;
    int (&r)[3] = b;
    r[1] = 20;
    const int (&s)[3] = c;
    std::printf("%d %d\n", b.v[1], s[2]);
    Box::Row t = static_cast<Box::Row>(b);
    t[0] = 10;
    std::printf("%d %d %d\n", sum(b), sum(c), static_cast<Box::View>(c)[1]);
    std::printf("%d %d\n", twice(t), b.v[0]);
    int (&u)[3] = (Box::Row)b;
    (void)static_cast<Box::Row>(b);
    std::printf("%d\n", u[2]);
}
`,
    }),
    tut({
        id: "t_access_and_casts", title: "T330: access through friends, nested classes and private bases, and every kind of cast",
        code: c`#include <cstdio>
#include <memory>
#include <vector>

class Pool;
class Item {
    ~Item() { std::printf("item %d gone\n", id); }
    explicit Item(int i) : id(i) {}
    int id;
    friend class Pool;
    friend struct Freer;
    friend void drop(Item *i);
public:
    int number() const { return id; }
    static Item *make(int i) { return new Item(i); }
    void release() { delete this; }
};
struct Freer { void operator()(Item *i) const { delete i; } };
void drop(Item *i) { delete i; }
class Pool {
    Item a{1}, b{2};
public:
    int sum() const { return a.number() + b.number(); }
};
class Base {
protected:
    ~Base() { std::puts("base"); }
    enum { low = 3, high = 9 };
    using number = long;
    typedef int small;
    int kept = 4;
public:
    int common() const { return kept; }
};
class Kid : public Base {
public:
    number wide() const { return high; }
    small tight() const { return low; }
    int both(const Kid &o) const { return o.kept + kept; }
};
class Hidden : private Base {
public:
    using Base::common;
    using Base::low;
    const Base &as_base() const { return *this; }
    int read() const { const Base *b = this; return b->common() + static_cast<const Base &>(*this).common(); }
    friend int peek(const Hidden &h);
};
int peek(const Hidden &h) { const Base &b = h; return b.common() + h.kept; }
class Outer {
    enum class Mode { off, on };
    struct Node { int v; Node *next = nullptr; };
    enum { limit = 7 };
    static int count;
    using list = std::vector<Node>;
    list items;
    Mode mode = Mode::on;
    static Node first(int v);
    Node *find(int v);
public:
    struct View {
        const Outer &o;
        int size() const { return (int)o.items.size() + limit; }
        Node top() const { return o.items.back(); }
    };
    void add(int v) { items.push_back(Node{v}); count++; }
    bool on() const { return mode == Mode::on; }
    int find_value(int v) { Node *n = find(v); return n ? n->v : -1; }
    static int one() { return first(1).v; }
    static int total() { return count; }
    friend Node make_node(int v);
};
int Outer::count = Outer::limit;
Outer::Node Outer::first(int v) { return Node{v}; }
Outer::Node *Outer::find(int v) { for (Node &n : items) if (n.v == v) return &n; return nullptr; }
Outer::Node make_node(int v) { return Outer::Node{v}; }
template <typename T> class Box {
    struct Impl { T v; };
    Impl i;
    enum { tag = 5 };
public:
    explicit Box(T v) : i{v} {}
    Impl copy() const;
    int marked() const;
    T get() const { return copy().v; }
};
template <typename T> typename Box<T>::Impl Box<T>::copy() const { return i; }
template <typename T> int Box<T>::marked() const { return Box<T>::tag; }
class Shy {
    Shy() = default;
    ~Shy() = default;
public:
    static int use() { Shy s; (void)s; return 6; }
    static Shy &only() { static Shy s; return s; }
    int v = 8;
};
int main() {
    { std::unique_ptr<Item, Freer> p(Item::make(10)); std::printf("%d\n", p->number()); }
    Item::make(11)->release();
    drop(Item::make(12));
    { Pool p; std::printf("%d\n", p.sum()); }
    { Kid k; std::printf("%ld %d %d %d\n", k.wide(), k.tight(), k.both(k), k.common()); }
    { Hidden h; std::printf("%d %d %d %d %d\n", h.common(), (int)Hidden::low, h.read(), peek(h), h.as_base().common()); }
    Outer o;
    o.add(5);
    o.add(6);
    Outer::View w{o};
    auto n = w.top();
    std::printf("%d %d %d %d %d %d %d\n", w.size(), n.v, o.on(), o.find_value(5), Outer::one(), Outer::total(), make_node(3).v);
    Box<int> b(9);
    std::printf("%d %d\n", b.get(), b.marked());
    std::printf("%d %d\n", Shy::use(), Shy::only().v);
    double d = 2.75;
    const int c = 5;
    const char *text = "abc";
    long bits = reinterpret_cast<long>(&d);
    void *any = static_cast<void *>(&d);
    unsigned char *raw = reinterpret_cast<unsigned char *>(&d);
    const void *cv = static_cast<const void *>(text);
    std::printf("%d %d %d %d %d\n", static_cast<int>(d), *const_cast<int *>(&c), (int)d, raw[7], *static_cast<double *>(any) == d);
    std::printf("%d %d %s\n", bits != 0, bool(text), static_cast<const char *>(cv));
    std::printf("%d %d\n", (int)(char)c, reinterpret_cast<const unsigned char &>(c));
    std::printf("%d\n", static_cast<int &&>(3) + static_cast<const int &>(d) + (int &)c);
}
`,
    }),
    tut({
        id: "t_rvalue_conversion", title: "T331: static_cast to an rvalue reference passes over conversions to other references",
        code: c`#include <cstdio>
struct N {
    int v = 7;
    operator int &() { std::puts("int &"); return v; }
    operator double() const { std::puts("double"); return 2.5; }
};
int main() {
    N n;
    double &&d = static_cast<double &&>(n);
    std::printf("%.1f\n", d);
    int &r = static_cast<int &>(n);
    std::printf("%d\n", r);
}
`,
    }),
    tut({
        id: "t_repeated_names", title: "T332: declarations that may repeat or hide a name, and declarations after labels",
        code: c`#include <cstdio>
#include <string>
typedef void None;
typedef int Num;
typedef int Num;
using Num = int;
struct Point { int x = 1; };
typedef struct Point Point;
struct size { int v; };
int size(int n) { return n + 1; }
extern int total;
extern int total;
int total = 4;
extern int total;
extern int table[];
int table[3] = {5, 6, 7};
extern const int limit;
constexpr int limit = 9;
int plain(void) { return 1; }
int plain2(None) { return 2; }
int added(int a, int b = 3);
int added(int a, int b);
int added(int a = 2, int b);
int added(int a, int b) { return a * 10 + b; }
enum Level : int;
enum Level : int { low, high = 5 };
int first(int n) { return n; }
int second(int n) { return n * 2; }
int (*pick[2])(int) = {first, second};
int (*whole())[3] { return &table; }
int (&named())[3] { return table; }
int (*chosen(bool b))(int) { return b ? first : second; }
void fill(int a[2]) { int other[2] = {8, 9}; a = other; std::printf("%d\n", a[1]); }
struct Bits { unsigned b : 3; unsigned c : 5; };
int read(const int &n) { return n; }
unsigned copy(const unsigned &n) { return n; }
struct Holder {
    enum Kind { a, b };
    typedef int T;
    static constexpr int size = 2;
    mutable const char *text = "m";
    mutable int count = 0;
    int f(T a, T b = 1) const;
};
int Holder::f(T a, T b) const { ++count; text = "n"; return a + b + size; }
struct Loud {
    int id;
    explicit Loud(int n) : id(n) {}
    ~Loud() { std::printf("~%d\n", id); }
};
int labels(int n) {
    int sum = 0;
again:
    int step;
    step = n;
    sum += step;
    if (--n > 0) goto again;
    { goto end; }
    {
        int unused = 5;
        sum += unused;
    }
end:
    return sum;
}
int cases(int n) {
    switch (n) {
    case 1: {
        int x = 10;
        return x;
    }
    case 2:
        int y;
        y = 20;
        return y;
    case 3:
        using Local = long;
        return (int)sizeof(Local);
    default:
        std::string s = "four";
        Loud l(n);
        return (int)s.size();
    }
}
int leave(int n) {
    switch (n) {
    case 0: return 1;
    default:
    }
    return 2;
}
auto same(bool b) { if (b) return 1; return 2; }
int main() {
    std::printf("%d %d %d %d %d\n", total, table[2], limit, plain(), plain2());
    std::printf("%d %d %d\n", added(), added(1), added(1, 1));
    struct size s{size(1)};
    Point p;
    std::printf("%d %d %d %d\n", s.v, p.x, low, high);
    std::printf("%d %d %d %d\n", pick[1](4), (*whole())[0], named()[1], chosen(false)(5));
    int raw[2] = {1, 2};
    fill(raw);
    Bits bits{};
    bits.b = 6;
    bits.c = 9;
    const unsigned &seen = bits.b;
    bits.b = 1;
    std::printf("%u %d %u %u\n", seen, read(bits.c), copy(bits.c), (unsigned)bits.b);
    const Holder h;
    std::printf("%d %s %d\n", h.f(1), h.text, h.count);
    std::printf("%d\n", labels(4));
    for (int i = 1; i <= 4; ++i) std::printf("%d\n", cases(i));
    std::printf("%d %d\n", leave(0), leave(3));
    int n = 1;
    const int m = 2;
    auto a = 1, *q = &n, &r = n;
    const auto *c = &m, k = 3;
    r += 4;
    std::printf("%d %d %d %d %d\n", a, *q, *c, k, same(true) + same(false));
    int size = 3;
    { int size = 4; n += size; typedef long total; total t = size; n += (int)t; }
    if (n > 0) int size = 7;
    if (n > 100) Loud never(1); else Loud once(2);
    for (int i = 0; i < 2; ++i) Loud each(10 + i);
    auto add = [n = size](int x) { int y = n + x; { int x = 2; y += x; } return y; };
    std::printf("%d %d\n", n, add(1));
}
`,
    }),
    tut({
        id: "t_nested_captures", title: "T333: captures in nested lambdas, member functions and packs",
        code: c`#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <utility>
int twice(int n) { return n * 2; }
struct Counter {
    int n = 1;
    std::string name = "c";
    int bump(int by) { return n += by; }
    int run() {
        auto a = [this] { return [this] { return n + 1; }(); };
        auto b = [=] { return [=] { return this->n + 2; }(); };
        auto c = [&] { auto k = [&] { return bump(10); }; return k(); };
        auto d = [*this]() mutable { auto k = [this] { return n = 100; }; k(); return n; };
        auto e = [*this] { return [*this] { return n + (int)name.size(); }(); };
        auto f = [this](auto x) { return [=, this2 = this](auto y) { return this2->n * x * y; }; };
        int r = a() * 1000000 + b() * 10000;
        r += c();
        std::printf("%d %d %d %d\n", r, d(), e(), f(2)(3));
        return n;
    }
};
template <class... T> void show(const T &...t) {
    auto each = [&](auto f) { (f(t), ...); };
    each([](const auto &x) { std::printf("%s;", std::to_string(x).c_str()); });
    auto count = [=] { return sizeof...(t); };
    std::printf("%d\n", (int)count());
}
template <class F, class... T> auto bind_all(F f, T... t) {
    return [f, t...](auto... more) mutable { return f(t..., more...); };
}
template <class... T> int nested(T... t) {
    auto outer = [t...] { return [=] { return [&t...] { return (0 + ... + t); }(); }(); };
    return outer();
}
template <class... T> int each_one(T... t) {
    int sum = 0;
    (..., [&, t] { sum = sum * 10 + t; }());
    (..., [=, &sum] { sum += t; }());
    int k = 0;
    int parts[] = {[t] { return t * 2; }()...};
    for (int p : parts) k += p;
    return sum * 100 + k;
}
template <class... T> int by_ref(T &...t) {
    auto f = [&t...] { ((t += 1), ...); };
    f();
    return (0 + ... + t);
}
template <class... S> std::string glue(S... s) {
    auto f = [s...]() mutable { return (std::string() + ... + s); };
    return f() + f();
}
int main() {
    Counter c;
    std::printf("%d\n", c.run());
    show(1, 2.5, 3L);
    show();
    std::printf("%d\n", bind_all([](int a, int b, int d, int e) { return a * 1000 + b * 100 + d * 10 + e; }, 1, 2)(3, 4));
    std::printf("%d %d\n", nested(1, 2, 3), nested());
    std::printf("%d\n", each_one(1, 2, 3));
    int x = 1, y = 2;
    std::printf("%d %d %d\n", by_ref(x, y), x, y);
    std::printf("%s\n", glue(std::string("ab"), "c", std::string("d")).c_str());
    auto p = std::make_unique<int>(7);
    auto own = [p = std::move(p)] { return [&p] { return *p; }(); };
    std::printf("%d\n", own());
    int table[3] = {1, 2, 3};
    auto arr = [table] { return [=] { return table[0] + table[2]; }(); };
    table[0] = 50;
    std::printf("%d\n", arr());
    int (&fn)(int) = twice;
    auto call = [fn] { return fn(4); };
    auto init = [v{3}, w(4)] { return v * w; };
    std::printf("%d %d\n", call(), init());
    std::function<int(int)> fact = [&fact](int n) { return n < 2 ? 1 : n * [&] { return fact(n - 1); }(); };
    std::printf("%d\n", fact(6));
    const int limit = 3;
    auto plain = [] { return [] { return limit; }(); };
    auto shadow = [=](auto x) { int y = 5; return x + y; };
    std::printf("%d %d\n", plain(), shadow(1));
    auto make = [n = 10] { return [=]() mutable { return ++n; }; };
    auto counter = make();
    counter();
    std::printf("%d\n", counter());
    return 0;
}
`,
    }),
    tut({
        id: "t_pack_captures", title: "T334: lambdas that capture a whole parameter pack",
        code: c`#include <cstdio>
template <class... T> int a(T... t) { auto f = [&] { return (0 + ... + t); }; return f(); }
template <class... T> int b(T... t) { auto f = [=] { return (0 + ... + t); }; return f(); }
template <class... T> int c(const T &...t) { auto g = [](auto... x) { return (0 + ... + x); }; auto f = [&] { return g(t...); }; return f(); }
int main() { std::printf("%d %d %d\n", a(1, 2, 3), b(1, 2, 3), c(1, 2)); return 0; }
`,
    }),
    tut({
        id: "t_outer_constants", title: "T335: constants and statics of a function used in its lambdas and local classes",
        code: c`#include <cstdio>
struct P { int x, y; constexpr int sum() const { return x + y; } };
enum class E { a, b = 4 };
template <int N> int tmpl() { return N; }
int main() {
    const int k = 3;
    constexpr long big = 1L << 20;
    constexpr double d = 2.5;
    constexpr P p{4, 5};
    constexpr E e = E::b;
    const bool yes = true;
    constexpr int arr[3] = {7, 8, 9};
    auto a = [] { return k; };
    auto b = [] { return [] { return k + 1; }(); };
    auto c = [] { return big; };
    auto g = [](auto n) { return k + n; };
    auto h = [] { return (int)e + (yes ? 1 : 0); };
    auto i = [] { return tmpl<k>(); };
    auto j = [] { int t[k] = {}; return (int)sizeof t; };
    auto m = [=] { return d + p.sum() + arr[1]; };
    auto n = [] { return d * 2; };
    auto o = [] { return p.x + arr[2]; };
    struct Local { int f() { return k; } static int g() { return k * 2; } };
    std::printf("%d %d %ld %d %d\n", a(), b(), c(), g(1), h());
    std::printf("%d %d %g %g %d\n", i(), j(), m(), n(), o());
    static int s = 2;
    static const char *const word = "word";
    constexpr const char *text = "text";
    static constexpr P sp{1, 2};
    constexpr char name[] = "name";
    auto q = [] { ++s; return s + (int)word[0] + (int)text[1] + sp.sum() + name[2]; };
    auto r = [] { return [] { struct In { int f() { return s + k; } }; return In().f(); }(); };
    const int run = a() + 1;
    auto t = [run] { return run; };
    const float half = 0.5f;
    auto u = [half](int v) { return v * half; };
    std::printf("%d %d %d %g\n", q(), r(), t(), u(3));
    std::printf("%d %d\n", Local().f(), Local::g());
}
`,
    }),
    tut({
        id: "t_member_specs", title: "T336: specialised member functions with a body in the class template",
        code: c`#include <cstdio>
template <class T> struct S { int f() { return 1; } int k() { return 1; } };
template <> int S<int>::f() { return 2; }
template <class T> struct R { int f() { return 1; } int k(); template <class U> int g() { return 1; } };
template <class T> int R<T>::k() { return 1; }
template <> int R<int>::f() { return 2; }
template <> int R<int>::k() { return 3; }
template <> template <> int R<int>::g<long>() { return 4; }
namespace n { template <class T> struct Q { int f() { return 1; } }; }
template <> int n::Q<int>::f() { return 5; }
int main() {
    std::printf("%d %d\n", S<int>().f(), S<int>().k());
    std::printf("%d %d %d %d\n", R<int>().f(), R<int>().k(), R<int>().g<long>(), R<int>().g<int>());
    std::printf("%d\n", n::Q<int>().f());
}
`,
    }),
    tut({
        id: "t_namespace_specs", title: "T337: specialisations declared, defined and used across namespaces",
        code: c`#include <cstdio>
namespace n { template <class T> struct S { int f() { return 1; } template <class U> int g() { return 1; } }; template <class T> int h(T) noexcept { return 1; } template <class T> constexpr int v = 1; }
template <> int n::S<int>::f() { return 2; }
template <> template <> int n::S<int>::g<long>() { return 3; }
template <> int n::h<int>(int) noexcept { return 4; }
namespace n { template <> int h(long) noexcept; template <> int h(long) noexcept { return 5; } template <> constexpr int v<int> = 6; template <class T> constexpr int v<T *> = 7; template <> constexpr int v<char *> = 8; template <> struct S<char>; template <class T> struct S<T *> { int f() { return 9; } }; template <> struct S<char> { int f() { return 10; } }; template <> struct S<int *>; template <> struct S<int *> { int f() { return 11; } }; }
int main() { std::printf("%d %d %d %d %d %d %d %d %d %d\n", n::S<int>().f(), n::S<int>().g<long>(), n::h(1), n::h(1L), n::v<int>, n::v<int *>, n::v<char *>, n::S<char>().f(), n::S<long *>().f(), n::S<int *>().f()); }
`,
    }),
    tut({
        id: "t_member_var_templates", title: "T338: variable templates that are members of classes and class templates",
        code: c`#include <cstdio>
struct A { template <class U> static constexpr int v = sizeof(U); template <class U> static const int w; };
template <class U> const int A::w = 7;
template <class T> struct S {
    template <class U> static constexpr int v = sizeof(U) + sizeof(T);
    int get() { return v<char> + S::v<short> + S<T>::template v<long long>; }
};
template <class T> int use() { return S<T>::template v<char> + A::v<T>; }
int main() {
    std::printf("%d %d\n", A::v<short>, A::w<int>);
    std::printf("%d %d %d\n", S<int>().get(), S<int>::v<char>, S<char>::v<double>);
    std::printf("%d\n", use<int>());
}
`,
    }),
    tut({
        id: "t_friend_specs", title: "T339: friends that name one specialisation of a function template",
        code: c`#include <cstdio>
template <class T> struct B;
template <class T> bool operator==(const B<T> &, const B<T> &);
template <class T> T get(const B<T> &);
template <class T> T both(const B<T> &, T);
template <class T> struct B {
    B(T x) : v(x) {}
    friend bool operator==<>(const B &, const B &);
    friend T get<>(const B<T> &);
    friend T both<T>(const B<T> &, T);
private:
    T v;
};
template <class T> bool operator==(const B<T> &a, const B<T> &b) { return a.v == b.v; }
template <class T> T get(const B<T> &b) { return b.v; }
template <class T> T both(const B<T> &b, T t) { return b.v + t; }
int main() {
    B<int> a(1), b(1), c(2);
    std::printf("%d %d %d %d\n", a == b, a == c, get(a), both(c, 3));
}
`,
    }),
    tut({
        id: "t_valid_members", title: "T340: valid declarations close to common mistakes in classes and overloads",
        code: c`#include <cstdio>
#include <cstddef>
#include <new>
#include <string>
#include <type_traits>
namespace arrow_star_ok {
struct P { int x; }; struct A { P *p; int &operator->*(int P::*m) const { return p->*m; } }; int run() { P p{3}; A a{&p}; return a->*&P::x - 3; }
}
namespace ctors_ok {
struct A { int v = 1; A (*make)(int) = nullptr; inline A() {} explicit inline constexpr A(int n) : v(n) {} inline ~A() {} constexpr inline explicit A(long n) : v((int)n) {} }; int run() { A a(1), b; return a.v - b.v; }
}
namespace deleted_const_ok {
struct A { const int n; A() = delete; A(int x) : n(x) {} }; struct B { const int n; }; struct C { int &r; C() = default; C(int &q) : r(q) {} }; int run() { A a(1); B b{2}; return a.n + b.n - 3; }
}
namespace friends_ok {
template <class T> struct B; template <class T> bool operator==(const B<T> &, const B<T> &); template <class T> struct B { T v; friend bool operator==<>(const B &, const B &); template <class U> friend struct B; template <class U> friend U get(const B<U> &); }; template <class T> bool operator==(const B<T> &a, const B<T> &b) { return a.v == b.v; } template <class U> U get(const B<U> &b) { return b.v; } int run() { B<int> a{1}, b{1}; return a == b ? get(a) - 1 : 5; }
}
namespace ops_ok {
struct A { int v; void *operator new(std::size_t n) { return ::operator new(n); } void *operator new(std::size_t, void *p) { return p; } void operator delete(void *p) { ::operator delete(p); } void operator delete(void *p, std::size_t) { ::operator delete(p); } static int s(int) { return 1; } A operator,(int n) const { return A{v + n}; } friend A operator~(const A &a) { return A{~a.v}; } template <class T> A operator+(const T &t) const { return A{v + (int)t}; } template <class T> friend A operator-(const A &a, const T &t) { return A{a.v - (int)t}; } template <class... T> int operator()(T... t) const { return v + (0 + ... + t); } }; long operator""_km(unsigned long long n) { return (long)n; } template <class T> T &operator<<(T &a, const A &x) { a += x.v; return a; } enum E { e }; int operator+(E, int) { return 7; } int run() { A *p = new A{1}; int r = (*p, 2).v + (*p + 1).v + (*p - 1).v + (*p)(1, 2) + (e + 1); r << *p; delete p; return r - 17; }
}
namespace overload_tmpl_ok {
template <class T> int f(T) { return 1; } template <class T> int f(T *) { return 2; } template <class T, int N> int f(T (&)[N]) { return 3; } template <int N> int f() { return 4; } template <class T> int f() { return 5; } int run() { int x = 0, a[2] = {}; return f(x) + f(&x) + a[1] + f<1>() + f<int>() - 12; }
}
namespace overloads_ok {
int f(const char *) { return 1; } int f(const std::string &) { return 2; } int g(bool) { return 1; } int g(const std::string &) { return 2; } int h(void *) { return 1; } int h(const void *) { return 2; } int k(unsigned) { return 1; } int k(int) { return 2; } int m(char *) { return 1; } int m(...) { return 2; } struct A { explicit operator bool() const { return true; } operator int() const { return 3; } }; int q(int) { return 1; } int q(double) { return 2; } int run() { int x = 0; const int *p = &x; return f("a") + f(std::string()) + g("x") + h(&x) + h(p) + k('a') + m(0) + m(1) + q(A()) + q(1.5f) - 15; }
}
namespace redecl_ok {
template <class T> int f(T, int = 1); template <typename U> int f(U, int) { return 1; } template <class T> struct S; template <class T> struct S; template <class T> struct S {}; template <class T> struct S; template <class T> using A = T; template <class T> using A = T; int run() { S<int> s; A<int> a = f(1); return a - 1; }
}
namespace same_names_ok {
template <class T> struct K { int T1; }; template <class A, class B> struct S { B v; A f(A a, B b) { A x = a; const B y = b; return x + (A)y; } struct I { A i; }; enum { N = 1 }; static A mk(const A &p) { return p; } }; template <typename Tp, class C = K<Tp>> struct Z : C { typedef Tp value_type; using type = Tp; Tp *q = nullptr; friend class W; }; class W {}; int run() { S<int, long> s{1}; Z<int> z; z.T1 = 1; return s.f(1, 2) + S<int, long>::mk(1) + z.T1 - 5; }
}
namespace sfinae_ok {
template <class T, std::enable_if_t<std::is_integral<T>::value, int> = 0> int f(T) { return 1; }
template <class T, std::enable_if_t<!std::is_integral<T>::value, int> = 0> int f(T) { return 2; }
template <class T> typename std::enable_if<(sizeof(T) > 4), int>::type g(T) { return 1; }
template <class T> typename std::enable_if<(sizeof(T) <= 4), int>::type g(T) { return 2; }
int run() { return f(1) + f(1.5) + g(1) + g(1.5) - 6; }
}
namespace specs_ok {
namespace n { template <class T> struct S { int f() { return 1; } template <class U> int g() { return 1; } }; template <class T> int h(T) noexcept { return 1; } template <class T> constexpr int v = 1; } template <> int n::S<int>::f() { return 2; } template <> template <> int n::S<int>::g<long>() { return 3; } template <> int n::h<int>(int) noexcept { return 4; } namespace n { template <> int h(long) noexcept; template <> int h(long) noexcept { return 5; } template <> constexpr int v<int> = 6; template <class T> constexpr int v<T *> = 7; template <> constexpr int v<char *> = 8; template <> struct S<char>; template <class T> struct S<T *> { int f() { return 9; } }; template <> struct S<char> { int f() { return 10; } }; template <> struct S<int *>; template <> struct S<int *> { int f() { return 11; } }; } int run() { return n::S<int>().f() + n::S<int>().g<long>() + n::h(1) + n::h(1L) + n::v<int> + n::v<int *> + n::v<char *> + n::S<char>().f() + n::S<long *>().f() + n::S<int *>().f() - 65; }
}
namespace static_ok {
struct P { int x; }; enum class E { a }; struct A { static const int i = 1; static const E e = E::a; static constexpr double d = 1.5; inline static P p{2}; static const bool b = true; static constexpr P q{3}; static int (*fn)(int); static int m[2][2]; static const char *const names[]; }; int (*A::fn)(int) = nullptr; int A::m[2][2] = {{1, 2}, {3, 4}}; const char *const A::names[] = {"a", "b"}; const int A::i; int run() { return A::i + (int)A::d + A::p.x + A::b + A::q.x + A::m[1][1] + (A::fn != nullptr) - 12; }
}
namespace union_parts_ok {
struct S { union { struct { int a, b; }; long c; }; int d; S() : a(1), b(2), d(3) {} }; int run() { S s; return s.a + s.b + s.d - 6; }
}
namespace values_ok {
struct D { int x; D() : x(1) {} }; struct E {}; struct A { const int n = 2; const D d; const int m; int &r; A(int &q) : m(3), r(q) {} A(int &q, int) : A(q) {} }; struct G { const int k; int &r; }; template <class T> struct H { const T v; H(T t) : v(t) {} }; int run() { int z = 4; A a(z, 1); G g{5, z}; H<int> h(6); return a.n + a.d.x + a.m + a.r + g.k + g.r + h.v - 25; }
}
namespace var_tmpl_ok {
template <class T> struct S { template <class U> static constexpr int v = sizeof(U); static T a; static const T b; }; template <class T> T S<T>::a = 2; template <class T> const T S<T>::b = 3; template <> int S<int>::a = 4; template <class T> inline T w = T(1); template <class T> extern const int e; template <class T> const int e = 5; int run() { return S<int>::v<char> + S<int>::a + S<long>::a + S<int>::b + w<int> + e<int> - 16; }
}
namespace virtual_ok {
struct A { virtual ~A() = default; virtual int f() const = 0; virtual int g() { return 1; } static int s() { return 2; } int h() { return 3; } }; struct B : A { ~B() override {} int f() const override { return 4; } int g() final { return 5; } static int s() { return 6; } virtual int h() { return 7; } }; struct C final : B { int f() const final { return 8; } int h() override { return 9; } int g(int) { return 1; } }; int run() { C c; A &a = c; return a.f() + a.g() + a.h() + C::s() + c.h() - 31; }
}
int main() {
    std::printf("arrow_star %d\n", arrow_star_ok::run());
    std::printf("ctors %d\n", ctors_ok::run());
    std::printf("deleted_const %d\n", deleted_const_ok::run());
    std::printf("friends %d\n", friends_ok::run());
    std::printf("ops %d\n", ops_ok::run());
    std::printf("overload_tmpl %d\n", overload_tmpl_ok::run());
    std::printf("overloads %d\n", overloads_ok::run());
    std::printf("redecl %d\n", redecl_ok::run());
    std::printf("same_names %d\n", same_names_ok::run());
    std::printf("sfinae %d\n", sfinae_ok::run());
    std::printf("specs %d\n", specs_ok::run());
    std::printf("static %d\n", static_ok::run());
    std::printf("union_parts %d\n", union_parts_ok::run());
    std::printf("values %d\n", values_ok::run());
    std::printf("var_tmpl %d\n", var_tmpl_ok::run());
    std::printf("virtual %d\n", virtual_ok::run());
}
`,
    }),
    tut({
        id: "t_valid_specs", title: "T341: valid declarations close to common mistakes in specialisations and operators",
        code: c`#include <cstdio>
namespace bool_exact_ok {
void f(bool) {} void f(int) {} void f(double) {}
int run() {
f(true); f(1); f('a'); f(1.5f);
return 0;
}
}
namespace bool_ptr_ok {
void f(bool) {} void f(void *) {} void g(bool) {} void g(const void *) {}
int run() {
int x; f(&x); g(&x);
return 0;
}
}
namespace captures_ok {
int g = 1; enum E { e }; struct A { int x = 1; int f() { int n = 1; static int s = 2; auto a = [this] { return x; }; auto b = [*this] { return x; }; auto c = [=] { return n + x + s + g + e; }; auto d = [&, n] { return n + x; }; auto k = [=, &n] { return n + x; }; auto m = [n = n + 1, &r = n] { return n + r; }; auto h = [n] { return [n] { return n; }(); }; auto q = [&n](int s) { return n + s; }; return a() + b() + c() + d() + k() + m() + h() + q(1); } };
template <class... T> int sum(T... t) { auto f = [t...] { return (0 + ... + t); }; auto k = [&t...] { return (0 + ... + t); }; return f() + k(); }
int run() { A a; return a.f() + sum(1, 2) > 100; }
}
namespace ctor_named_param_ok {
struct A { int a; A(int A) : a(A) {} };
int run() { return 0; }
}
namespace derived_ok {
struct A {}; struct M : A {}; struct D : M {}; void f(A *) {} void f(M *) {} void f(void *) {} void f(bool) {} void g(A &) {} void g(M &) {}
int run() {
D d; f(&d); g(d);
return 0;
}
}
namespace dflt_fn_ok {
template <class T = int, class U> void f(U) {}
int run() {
f(1);
return 0;
}
}
namespace dflt_merge_ok {
template <class T, class U = int> struct S; template <class T = char, class U> struct S {};
int run() {
S<> s;
return 0;
}
}
namespace dflt_pack_ok {
template <class T = int, class... U> struct S {};
int run() {
S<> s; S<int, long> t;
return 0;
}
}
namespace member_values_ok {
struct D { D() {} int x; }; int g; struct A { const int r = 1; int &q = g; const D d; union { int a; const long b; }; A() : a(1) {} A(int n) : r(n), a(n) {} A(long) : A() {} };
int run() { return 0; }
}
namespace members_ok {
struct A { virtual ~A() {} static int f() { return 1; } virtual int g() const { return 2; } explicit A(int) {} constexpr explicit operator bool() const { return true; } };
int run() { return 0; }
}
namespace null_ok {
void f(char *) {} void f(long) {} void g(int) {} void g(char *) {}
int run() {
f(nullptr); g(0);
return 0;
}
}
namespace ops_ok {
enum E { a }; struct A { int operator()() { return 1; } int operator()(int, int = 2) { return 1; } A &operator++() { return *this; } A operator++(int) { return *this; } int operator[](const char *) const { return 1; } A *operator->() { return this; } A &operator*() { return *this; } A operator*(int) { return *this; } A operator-() { return *this; } A &operator=(int) { return *this; } A operator,(A x) { return x; } bool operator&&(A) { return true; } void *operator new(unsigned long n) { return nullptr; } void operator delete(void *) {} static void *operator new[](unsigned long n) { return nullptr; } friend A operator+(int, A x) { return x; } }; E operator|(E x, E) { return x; } E operator~(E x) { return x; } A operator+(const A &x) { return x; } A operator-(const A &x, int) { return x; } A &operator--(A &x) { return x; } A operator--(A &x, int) { return x; } int operator""_k(unsigned long long n) { return (int)n; } template <class T> T operator<<(T x, A) { return x; }
int run() { return 0; }
}
namespace pack_fn_ok {
template <class... T, class U> void f(U) {}
int run() {
f<int, long>(1);
return 0;
}
}
namespace spec_candidate_ok {
template <class T> int f(T) { return 1; }
template <class T> int f(T *) { return 2; }
int g(int *p) { return f(p); }
template <> int f<int *>(int *) { return 3; }
int h(int *p) { return f<int *>(p); }
int run() { return 0; }
}
namespace spec_declared_ok {
template <class T> struct S { int v = 1; };
template <> struct S<int>;
S<int> *p;
template <> struct S<int> { int v = 2; };
int g() { S<int> s; return s.v; }
int run() { return 0; }
}
namespace spec_decltype_ok {
template <class T> int f(T) { return 1; }
decltype(f(1)) x = 1;
template <> int f(int) { return 2; }
int run() { return 0; }
}
namespace spec_fn_declared_ok {
template <class T> int f(T) { return 1; }
template <> int f(int);
int g() { return f(1); }
template <> int f(int) { return 2; }
int run() { return 0; }
}
namespace spec_in_template_ok {
template <class T> int f(T) { return 1; }
template <class T> int g(T t) { return f(t); }
template <> int f(int) { return 2; }
int h() { return g(1); }
int run() { return 0; }
}
namespace spec_other_ok {
template <class T> struct S { int v = 1; };
int g() { S<int> s; return s.v; }
template <> struct S<long> { int v = 2; };
int run() { return 0; }
}
namespace spec_ptr_ok {
template <class T> struct S { int v = 1; };
S<int> *p;
S<int> &f(S<int> &);
template <> struct S<int> { int v = 2; };
int run() { return 0; }
}
namespace static_ok_ok {
struct A { static int x; static int t[]; static const int c = 1; static const char *const s; typedef int I; static I y; static A a; }; int A::x = 1; int A::t[3] = {1, 2, 3}; const int A::c; const char *const A::s = "s"; A::I A::y = 2; A A::a; template <class T> struct S { static T x; static T a[2]; static const typename T::K k; }; template <class T> T S<T>::x{}; template <class T> T S<T>::a[2]; template <class T> const typename T::K S<T>::k = 1; struct Z { typedef int K; }; int z() { return S<Z>::k; }
int run() { return 0; }
}
namespace tparam_uses_ok {
struct K { int T; }; template <class T, int N> struct S { T v[N];  void f(const T &t) { T u = t; (void)u; int n = N; v[0] = n; for (T k = 0; k < N; ++k) {} (void)sizeof(T); } template <class U> T g(U T2) { return T(T2); } }; template <class T> void f(T T1) { K k; k.T = T1; }
int run() {
S<int, 3> s; s.f(2); f<int>(3);
return 0;
}
}
namespace union_ok {
int g; union U { int x; long y; static int &r; int f() { return x; } U() : x(1) {} ~U() {} }; int &U::r = g;
int run() { return 0; }
}
int main() {
    std::printf("bool_exact %d\n", bool_exact_ok::run());
    std::printf("bool_ptr %d\n", bool_ptr_ok::run());
    std::printf("captures %d\n", captures_ok::run());
    std::printf("ctor_named_param %d\n", ctor_named_param_ok::run());
    std::printf("derived %d\n", derived_ok::run());
    std::printf("dflt_fn %d\n", dflt_fn_ok::run());
    std::printf("dflt_merge %d\n", dflt_merge_ok::run());
    std::printf("dflt_pack %d\n", dflt_pack_ok::run());
    std::printf("member_values %d\n", member_values_ok::run());
    std::printf("members %d\n", members_ok::run());
    std::printf("null %d\n", null_ok::run());
    std::printf("ops %d\n", ops_ok::run());
    std::printf("pack_fn %d\n", pack_fn_ok::run());
    std::printf("spec_candidate %d\n", spec_candidate_ok::run());
    std::printf("spec_declared %d\n", spec_declared_ok::run());
    std::printf("spec_decltype %d\n", spec_decltype_ok::run());
    std::printf("spec_fn_declared %d\n", spec_fn_declared_ok::run());
    std::printf("spec_in_template %d\n", spec_in_template_ok::run());
    std::printf("spec_other %d\n", spec_other_ok::run());
    std::printf("spec_ptr %d\n", spec_ptr_ok::run());
    std::printf("static_ok %d\n", static_ok_ok::run());
    std::printf("tparam_uses %d\n", tparam_uses_ok::run());
    std::printf("union %d\n", union_ok::run());
}
`,
    }),
    tut({
        id: "t_hidden_class_names", title: "T342: template parameters with the names of the user's own classes",
        code: c`#include <cstdio>
#include <map>
#include <string>
#include <vector>
struct A { int k = 1; double pad[4]; };
struct T { int n = 3; };
struct storage { char big[100]; };
struct Rules { int r[9]; };
enum Mode { on, off };
constexpr int three(int a) { return a + 1; }
template <typename A> struct one : A { explicit one(const A &b) : A(b) {} };
template <typename Mode> struct held { Mode m; Mode twice() { return m + m; } };
struct user { using A = T; A a; struct inner : A {}; };
template <typename A> int members(int A::*p, const A &a) { return a.*p; }
template <int N> struct num { char c[N]; };
int main() {
    std::vector<int> v{1, 2, 3};
    std::map<std::string, int> m{{"a", 1}};
    one<T> h{T()};
    held<int> x{4};
    user::inner i;
    std::printf("%d %d %d\n", (int)sizeof(v), (int)sizeof(m) < 64, (int)sizeof(std::string) < 40);
    std::printf("%d %d %d %d\n", h.n, x.twice(), i.n, members(&T::n, T()));
    std::printf("%d %d\n", (int)sizeof(char[three(2)]), (int)sizeof(num<three(4)>));
    std::printf("%d\n", (int)sizeof(decltype(num<three(6)>())));
}
`,
    }),
    tut({
        id: "t_values_in_decltype", title: "T343: template arguments worked out by calls inside decltype",
        code: c`#include <cstddef>
#include <cstdio>
#include <type_traits>
#include <utility>

template <std::size_t... S>
constexpr std::size_t sum_with(std::size_t a, std::size_t b) { return (S + ... + (a * 10 + b)); }
template <std::size_t N>
struct number { static constexpr std::size_t value = N; };
template <std::size_t N, typename T>
constexpr number<N> tag(T) { return {}; }

template <typename... T>
struct names { static constexpr std::size_t count = sizeof...(T); };

template <typename P, typename S>
struct table;
template <std::size_t... Place, std::size_t... Size>
struct table<std::index_sequence<Place...>, std::index_sequence<Size...>> {
    template <std::size_t Cell, typename... V>
    static std::size_t direct(V... v) { return (0 + ... + decltype(tag<sum_with<Size...>(Cell, Place)>(v))::value); }
    template <std::size_t Cell, typename... V>
    static std::size_t listed(V... v) {
        static_assert(std::is_same<names<decltype(tag<sum_with<Size...>(Cell, Place)>(v))...>, names<decltype(tag<sum_with<Size...>(Cell, Place)>(static_cast<V>(v)))...>>::value, "same");
        return names<decltype(tag<sum_with<Size...>(Cell, Place)>(static_cast<V>(v)))...>::count;
    }
};

int main() {
    using t = table<std::index_sequence<0, 1>, std::index_sequence<3, 4, 5>>;
    std::printf("%zu\n", t::direct<2>('a', 1.5));
    std::printf("%zu\n", t::listed<2>('a', 1.5));
}
`,
    }),
    tut({
        id: "t_assign_by_name", title: "T344: generated assignment operators called by name",
        code: c`#include <cstdio>
#include <string>
#include <type_traits>
struct Point { int x, y; };
struct Named : Point {
    char tag = 'n';
    Named(int a, int b, char t) : Point{a, b}, tag(t) {}
    Named(const Named &o) = default;
    Named &operator=(const Named &o) { Point::operator=(o); tag = o.tag; return *this; }
};
struct Shape {
    int sides = 0;
    virtual int id() const { return 1; }
    virtual ~Shape() {}
};
struct Box : Shape {
    int w = 0;
    int id() const override { return 2; }
    Box &operator=(const Box &o) { this->Shape::operator=(o); w = o.w; return *this; }
};
union Cell { int i; char c[8]; };
struct Text { std::string s; };
template <class T> struct Wrap : T {
    Wrap &operator=(const T &t) { T::operator=(t); return *this; }
};
struct Self { int v; void take(const Self &o) { operator=(o); } };
int main() {
    Named a(1, 2, 'a'), b(3, 4, 'b');
    a = b;
    std::printf("%d %d %c\\n", a.x, a.y, a.tag);
    Box p, q;
    q.sides = 4;
    q.w = 9;
    p = q;
    std::printf("%d %d %d\\n", p.sides, p.w, p.id());
    Point u{1, 1}, v{5, 6};
    (u.operator=(v)).x += 1;
    Point *w = &v;
    w->operator=({7, 8});
    std::printf("%d %d %d %d\\n", u.x, u.y, v.x, v.y);
    Cell c1, c2;
    c1.c[7] = 'z';
    c2.operator=(c1);
    std::printf("%c\\n", c2.c[7]);
    Text s{"one"}, t{"two"};
    s.operator=(t);
    s.operator=(Text{"three"});
    std::printf("%s %s\\n", s.s.c_str(), t.s.c_str());
    Wrap<Point> wp;
    wp = Point{10, 11};
    Self m{1}, n{2};
    m.take(n);
    std::printf("%d %d %d\\n", wp.x, wp.y, m.v);
    std::printf("%d %d\\n", (int)std::is_trivially_copyable<Point>::value, (int)std::is_trivially_copyable<Cell>::value);
}
`,
    }),
    tut({
        id: "t_never_returns", title: "T345: functions that never return, and switches over a whole enum",
        code: c`#include <cstdio>
#include <cstdlib>
[[noreturn]] void stop(int code) { std::printf("stop %d\\n", code); std::exit(code); }
template <class T> [[noreturn]] void fail(T v) { stop((int)v); }
struct Log { [[noreturn]] static void quit(int c) { stop(c); } };
enum class Kind { low, mid, high };
int weight(Kind k) {
    switch (k) {
    case Kind::low: return 1;
    case Kind::mid: return 5;
    case Kind::high: return 9;
    }
}
int positive(int v) { if (v > 0) return v; Log::quit(3); }
double half(double v) { if (v > 1) return v / 2; fail(4.5); }
int main() {
    std::printf("%d %d %d\\n", weight(Kind::low), weight(Kind::mid), weight(Kind::high));
    std::printf("%d %.1f\\n", positive(2), half(5));
    half(0.5);
}
`,
    }),
    tut({
        id: "t_words_of_missing_features", title: "T346: names that later versions or missing features use, and throw()",
        code: c`#include <cstdio>
#include <string>
#include <vector>
void plain() throw();
void plain() throw() { std::printf("plain\n"); }
struct Base {
    int v = 1;
    Base() throw() {}
    virtual ~Base() throw() {}
    virtual int get() const throw() = 0;
};
struct Derived final : Base {
    int get() const throw() override { return v + 1; }
    int more() throw();
};
int Derived::more() throw() { return 5; }
template <class T> T twice(T v) throw() { return v * 2; }

// Words that only later versions of C++ or missing features reserve.
struct thread { int id; };
namespace mine { struct mutex { int locks = 0; void lock() { ++locks; } }; }
int import(int module) { return module + 1; }
template <class concept> concept pass(concept requires_) { return requires_; }
struct requires { int co_return = 3; };
int terminate() { return 8; }
template <class... T> struct Last : T... { };
struct Single { int s = 6; };

int main() {
    plain();
    Derived d;
    auto f = [](int x) throw() { return x + 1; };
    std::printf("%d %d %d %d\n", d.get(), d.more(), twice(4), f(1));
    thread t{7};
    mine::mutex m;
    m.lock();
    int future = 2, atomic = 3, exception = 4;
    std::printf("%d %d %d %d %d %d\n", t.id, m.locks, import(1), future, atomic, exception);
    std::printf("%d %d %d\n", pass(9), requires{}.co_return, terminate());
    Last<Single> one;
    std::printf("%d\n", one.s);
    std::string text = "try { throw 1; } catch (int) {}";
    std::printf("%s\n", text.c_str());
}
`,
    }),
    tut({
        id: "t_attributes_after_names",
        title: "T347 attributes after the names of variables, members, parameters, functions and enumerators",
        code: c`#include <cstdio>
struct [[nodiscard]] P {
    int x [[maybe_unused]] = 1;
    [[maybe_unused]] int y = 2;
    int z [[maybe_unused]], w [[maybe_unused]];
    int f [[nodiscard]] () const { return x; }
};
int g [[maybe_unused]] = 4, h [[maybe_unused]] (5);
int add [[nodiscard]] (int a [[maybe_unused]], int b) { return b; }
enum E { one [[maybe_unused]] = 1, two [[maybe_unused]] };
int main() {
    [[maybe_unused]] int a = 1;
    int b __attribute__((unused)) = 2;
    __attribute__((unused)) int c = 3;
    int d [[maybe_unused]] = 3;
    int e [[maybe_unused]]{4}, k [[maybe_unused]] = 5;
    int r [[maybe_unused]][2] = {1, 2};
    for (int i [[maybe_unused]] : r) std::printf("x");
    auto l = [](int v [[maybe_unused]]) { return 1; };
    std::printf("%d %d %d %d %d\n", P().f(), g, h, add(1, 2), l(1) + two);
}
`,
    }),
    tut({
        id: "t_constructor_templates_and_defaults",
        title: "T348 classes whose base or member has a constructor template, with and without a default",
        code: c`#include <cstdio>
struct Needs {
    int n;
    Needs(int v) : n(v) {}
    template <class T> Needs(T *v) : n(int(*v)) {}
    virtual int twice() const { return 2 * n; }
};
struct Inherits : Needs { using Needs::Needs; };
struct Holds { Needs part; virtual int f() const { return part.n; } Holds(int v) : part(v) {} };
struct Unused { Needs part; virtual int f() const { return part.n; } };
struct Optional {
    int n;
    template <class T = int> Optional(T v = 7) : n(int(v)) {}
};
struct Pack {
    int n;
    template <class... A> Pack(A...) : n(int(sizeof...(A))) {}
};
struct Below : Optional { Pack p; int extra = 1; };
template <class T> struct Box { T part; Box() : part(3) {} };
int main() {
    double half = 2.5;
    Inherits a(3), b(&half);
    std::printf("%d %d\\n", a.twice(), b.twice());
    std::printf("%d %d\\n", Holds(4).f(), Box<Needs>().part.n);
    Below c;
    Optional d[2];
    std::printf("%d %d %d %d\\n", c.n, c.p.n, c.extra, d[1].n);
}
`,
    }),
    tut({
        id: "t_stream_exceptions", title: "T349: Stream exceptions() and functions that take positions",
        code: c`#include <bitset>
#include <deque>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>
int main() {
    std::cin.exceptions(std::ios::badbit);
    std::cout << (std::cin.exceptions() == std::ios::badbit) << (std::cout.exceptions() == std::ios::goodbit) << '\n';
    std::istringstream in("4 5 end");
    in.exceptions(std::istream::badbit);
    int a = 0, b = 0, c = 0;
    in >> a >> b >> c;
    std::cout << a << b << c << in.fail() << '\n';
    in.clear();
    in.exceptions(std::ios::failbit | std::ios::badbit);
    std::string word;
    std::cout << bool(in >> word) << word << in.eof() << '\n';
    std::ostringstream first, second;
    first.exceptions(std::ios::eofbit);
    second.copyfmt(first);
    std::cout << (second.exceptions() == std::ios::eofbit);
    std::ostringstream third(std::move(second));
    std::ostringstream fourth;
    fourth.swap(third);
    std::cout << (fourth.exceptions() == std::ios::eofbit) << (third.exceptions() == std::ios::goodbit) << '\n';
    std::string s("position");
    const std::string_view v("compare");
    s.assign(v, 3).append(v, 0, 3).insert(1, v, 6).replace(0, 1, v, 2, 2).resize(12, '.');
    std::cout << s << ' ' << s.compare(0, 2, v, 2, 2) << ' ' << (v.compare(7, 1, v) < 0) << ' ' << std::string(v, 7, 2).size() << '\n';
    std::vector<bool> bits(3, true);
    bits.assign(70, false);
    bits.insert(bits.begin(), 2, true);
    std::deque<int> d(3, 4);
    d.insert(d.begin() + 1, 600, 7);
    d.resize(900, 1);
    d.assign(5, 2);
    std::cout << bits.size() << ' ' << d.size() << ' ' << d.at(4) << ' ' << std::bitset<8>(s = "x0110", 1).count() << '\n';
}
`,
    }),
    tut({
        id: "t_deep_declarations", title: "T350: Declarations with many parts",
        code: c`#include <cstdio>
int cube[1][1][1][1][1][1][1][1][1][1][1][1][1][1][1][1][1][1][1][1][3];
namespace n0::n1::n2::n3::n4::n5::n6::n7::n8::n9::n10::n11::n12::n13::n14::n15::n16::n17::n18::n19 {
int f() { return 7; }
struct S { int v; int g(); };
enum class E { a, b = 5 };
template <typename T> T twice(T x) { return x + x; }
}
namespace other {
namespace n0::n1::n2::n3::n4::n5::n6::n7::n8::n9::n10::n11::n12::n13::n14::n15::n16::n17::n18::n19 {
int f() { return 8; }
}
}
int n0::n1::n2::n3::n4::n5::n6::n7::n8::n9::n10::n11::n12::n13::n14::n15::n16::n17::n18::n19::S::g() { return v; }
struct Many { int a0 = 0, a1 = 1, a2 = 2, a3 = 3, a4 = 4, a5 = 5, a6 = 6, a7 = 7, a8 = 8, a9 = 9, a10 = 10, a11 = 11, a12 = 12, a13 = 13, a14 = 14, a15 = 15, a16 = 16, a17 = 17, a18 = 18, a19 = 19, a20 = 20, a21 = 21, a22 = 22, a23 = 23, a24 = 24, a25 = 25, a26 = 26, a27 = 27, a28 = 28, a29 = 29, a30 = 30, a31 = 31, a32 = 32, a33 = 33, a34 = 34, a35 = 35, a36 = 36, a37 = 37, a38 = 38, a39 = 39; };
int main() {
    int v = 7, *p0 = &v;
    int **p1 = &p0;
    int ***p2 = &p1;
    int ****p3 = &p2;
    int *****p4 = &p3;
    int ******p5 = &p4;
    int *******p6 = &p5;
    int ********p7 = &p6;
    int *********p8 = &p7;
    int **********p9 = &p8;
    int ***********p10 = &p9;
    int ************p11 = &p10;
    int *************p12 = &p11;
    int **************p13 = &p12;
    int ***************p14 = &p13;
    int ****************p15 = &p14;
    int *****************p16 = &p15;
    int ******************p17 = &p16;
    int *******************p18 = &p17;
    int ********************p19 = &p18;
    int *********************p20 = &p19;
    cube[0][0][0][0][0][0][0][0][0][0][0][0][0][0][0][0][0][0][0][0][2] = 9;
    std::printf("%d %d %d\n", *********************p20, cube[0][0][0][0][0][0][0][0][0][0][0][0][0][0][0][0][0][0][0][0][2], static_cast<int>(sizeof(cube) / sizeof(int)));
    auto grid = new int[2][1][1][1][1][1][1][1][1][1][1][1][1][1][1][1][1][1][1][1][1][3];
    grid[1][0][0][0][0][0][0][0][0][0][0][0][0][0][0][0][0][0][0][0][0][2] = 4;
    std::printf("%d\n", grid[1][0][0][0][0][0][0][0][0][0][0][0][0][0][0][0][0][0][0][0][0][2]);
    delete[] grid;
    n0::n1::n2::n3::n4::n5::n6::n7::n8::n9::n10::n11::n12::n13::n14::n15::n16::n17::n18::n19::S s{ 3 };
    std::printf("%d %d %d %d %d\n", n0::n1::n2::n3::n4::n5::n6::n7::n8::n9::n10::n11::n12::n13::n14::n15::n16::n17::n18::n19::f(), other::n0::n1::n2::n3::n4::n5::n6::n7::n8::n9::n10::n11::n12::n13::n14::n15::n16::n17::n18::n19::f(), s.g(),
        static_cast<int>(n0::n1::n2::n3::n4::n5::n6::n7::n8::n9::n10::n11::n12::n13::n14::n15::n16::n17::n18::n19::E::b), n0::n1::n2::n3::n4::n5::n6::n7::n8::n9::n10::n11::n12::n13::n14::n15::n16::n17::n18::n19::twice(21));
    auto [b0, b1, b2, b3, b4, b5, b6, b7, b8, b9, b10, b11, b12, b13, b14, b15, b16, b17, b18, b19, b20, b21, b22, b23, b24, b25, b26, b27, b28, b29, b30, b31, b32, b33, b34, b35, b36, b37, b38, b39] = Many();
    std::printf("%d %d\n", b0 + b1 + b2 + b3 + b4 + b5 + b6 + b7 + b8 + b9 + b10 + b11 + b12 + b13 + b14 + b15 + b16 + b17 + b18 + b19 + b20 + b21 + b22 + b23 + b24 + b25 + b26 + b27 + b28 + b29 + b30 + b31 + b32 + b33 + b34 + b35 + b36 + b37 + b38 + b39, b39);
}
`,
    }),
    tut({
        id: "t_explicit_instantiation", title: "T351: Explicit instantiation and extern templates in several files",
        files: {
            "stack.h": c`#pragma once
#include <cstddef>
namespace box {
template <typename T, std::size_t N = 4>
class Stack {
public:
    Stack();
    explicit Stack(T first);
    ~Stack();
    void push(const T& v);
    T pop();
    std::size_t size() const;
    const T& operator[](std::size_t i) const;
    explicit operator bool() const;
    static int made;
    struct Mark {
        std::size_t at;
        std::size_t next() const;
    };
    Mark mark() const;
    template <typename U> U top_as() const;
private:
    T items[N];
    std::size_t count = 0;
};
template <typename T> T twice(T v);
template <typename T> T twice(T v, int times);
template <typename T> T biggest(const T* v, int n);
template <typename T> struct Pair {
    T a, b;
    T sum() const;
    T diff() const;
    Pair& swap();
    Pair(T x, T y);
    ~Pair();
    static T zero;
};
extern template class Stack<int>;
extern template class Stack<double, 2>;
extern template int twice<int>(int);
extern template int twice(int, int);
}
extern template double box::biggest<double>(const double*, int);
template <typename T> extern const T unit;
`,
            "stack.cpp": c`#include "stack.h"
#include <cstdio>
#include <vector>
namespace box {
template <typename T, std::size_t N> int Stack<T, N>::made = 0;
template <typename T, std::size_t N> Stack<T, N>::Stack() { ++made; }
template <typename T, std::size_t N> Stack<T, N>::Stack(T first) : Stack() { push(first); }
template <typename T, std::size_t N> Stack<T, N>::~Stack() { std::printf("~%d\n", (int)count); }
template <typename T, std::size_t N> void Stack<T, N>::push(const T& v) { if (count < N) items[count++] = v; }
template <typename T, std::size_t N> T Stack<T, N>::pop() { return items[--count]; }
template <typename T, std::size_t N> std::size_t Stack<T, N>::size() const { return count; }
template <typename T, std::size_t N> const T& Stack<T, N>::operator[](std::size_t i) const { return items[i]; }
template <typename T, std::size_t N> Stack<T, N>::operator bool() const { return count > 0; }
template <typename T, std::size_t N> std::size_t Stack<T, N>::Mark::next() const { return at + 1; }
template <typename T, std::size_t N> typename Stack<T, N>::Mark Stack<T, N>::mark() const { return {count}; }
template <typename T, std::size_t N> template <typename U> U Stack<T, N>::top_as() const { return (U)items[count - 1]; }
template <typename T> T twice(T v) { return v + v; }
template <typename T> T twice(T v, int times) { while (times-- > 0) v = twice(v); return v; }
template <typename T> T biggest(const T* v, int n) { T m = v[0]; for (int i = 1; i < n; ++i) if (v[i] > m) m = v[i]; return m; }
template <typename T> T Pair<T>::sum() const { return a + b; }
template <typename T> T Pair<T>::diff() const { return a - b; }
template <typename T> Pair<T>& Pair<T>::swap() { T t = a; a = b; b = t; return *this; }
template <typename T> Pair<T>::Pair(T x, T y) : a(x), b(y) {}
template <typename T> Pair<T>::~Pair() { std::printf("pair gone\n"); }
template <typename T> T Pair<T>::zero = T(7);

template class Stack<int>;
template class Stack<double, 2>;
template char Stack<int>::top_as<char>() const;
template int twice<int>(int);
template int twice(int, int);
template double twice<>(double);
template long Pair<long>::sum() const;
template long Pair<long>::diff() const;
template Pair<long>& Pair<long>::swap();
template Pair<long>::Pair(long, long);
template Pair<long>::~Pair();
template long Pair<long>::zero;
}
template double box::biggest<double>(const double*, int);
template <typename T> extern const T unit = T(1);
template const int unit<int>;
template class std::vector<short>;
class Hidden { class Secret {}; };
template <typename T> struct Any { int size() { return sizeof(T); } };
template struct Any<Hidden::Secret>;
`,
        },
        code: c`#include "stack.h"
#include <cstdio>
template <typename T> extern const T ratio;
template <typename T> extern const T ratio = T(6);
static int early() { return ratio<int> * 10; }
template <typename T> constexpr int width = sizeof(T);
template const int width<short>;
struct Maker {
    int got;
    template <typename U> Maker(U v);
};
template <typename U> Maker::Maker(U v) : got((int)v) {}
template Maker::Maker(double);
int main() {
    box::Stack<int> s(5);
    s.push(66);
    std::printf("%d %d %c %d\n", (int)s.size(), s[0], s.top_as<char>(), (int)s.mark().next());
    std::printf("%d %d\n", s.pop(), s ? 1 : 0);
    box::Stack<double, 2> d;
    d.push(1.5);
    d.push(2.5);
    d.push(3.5);
    std::printf("%.1f %d %d %d\n", d.pop(), (int)d.size(), box::Stack<int>::made, box::Stack<double, 2>::made);
    double v[3] = {1.0, 9.5, 3.0};
    std::printf("%d %d %.1f %.1f\n", box::twice(4), box::twice(3, 3), box::twice(1.25), box::biggest(v, 3));
    box::Pair<long> p(9, 4);
    std::printf("%ld %ld %ld %ld\n", p.sum(), p.diff(), p.swap().diff(), box::Pair<long>::zero);
    std::printf("%d\n", unit<int>);
    std::printf("%d %d %d\n", early(), width<short>, Maker(8.5).got);
}
`,
    }),
];
