// T and E series, second part: programs that read and write through streams, files, clocks and number types.
import { REF_FILE_STREAMS } from "./cpp_corpus_numeric.mjs";

const c = String.raw;
const NOTE = "needs the finished stream and number headers";
const tut = (o) => ({ lang: "cpp", area: "C++ tutorial corpus (T series)", stage: 13, status: "limitation", note: NOTE, ...o });
const ex = (o) => ({ lang: "cpp", area: "C++ example corpus (E series)", stage: 13, status: "limitation", note: NOTE, ...o });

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
];
