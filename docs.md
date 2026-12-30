# wasmicc documentation

This file is the project's documentation. The web version of the docs is meant to be this file,
rendered.

- [1. Overview](#1-overview)
- [2. Getting started](#2-getting-started)
- [3. Command line](#3-command-line)
- [4. Language support](#4-language-support)
- [5. C++ support](#5-c-support)
- [6. C library](#6-c-library)
- [7. Environment headers](#7-environment-headers)
- [8. Power pack: SIMD and GPU](#8-power-pack-simd-and-gpu)
- [9. Using it from a web page](#9-using-it-from-a-web-page)
- [10. Host ABI](#10-host-abi)
- [11. Debugging](#11-debugging)
- [12. Compatibility with GCC and Clang](#12-compatibility-with-gcc-and-clang)
- [13. Sizes and speed](#13-sizes-and-speed)
- [14. Building and testing](#14-building-and-testing)
- [15. Known limitations](#15-known-limitations)

Numbers in this file were measured on 31 Dec 2026.

---

## 1. Overview

A small C and C++ compiler that runs in the browser.

### Why

<!-- lead -->
The first hour of learning C is spent on setup, not on C.

To run a C program today you install a compiler, add it to `PATH`, and find an editor that knows
where the compiler is. On Windows that starts with a choice between MinGW, MSYS2, Cygwin and
Visual Studio, each installed differently. Then it breaks in ways a beginner cannot fix:

- an IDE bundle that ships an old compiler;
- a `PATH` that finds a different `gcc` from the one the editor uses;
- antivirus software that quarantines the program you just built;
- a space or non-ASCII letter in the user folder;
- a lab machine where students cannot install anything, with a compiler version that differs from
  the one at home, so code that builds in one place fails in the other.

Compiling in the browser should fix this. The existing ways to do it are too heavy or change what
you are learning:

<!-- rows -->
| Approach | Problem |
| --- | --- |
| Clang and LLVM in WebAssembly | They work, but the download is tens of megabytes. |
| Emscripten | Good output, but it is a large toolchain made to be installed, not to run in a page. |
| Online compile services | They need a server and a network connection, and they send your code to someone else. |
| C interpreters | Programs run much slower than compiled code. |
| Fantasy consoles | They solve setup with an environment of their own, often with another language. |

wasmicc is a compiler small enough to ship with a web page and fast enough to recompile while you
type.

### What it is

wasmicc is two compilers built from one source tree:

<!-- cards -->
- `wasmicc` — Compiles C: C99, C11 and C17, and some of C23.
- `wasmicc++` — Compiles C and C++17, with the C++ standard library: classes, templates, lambdas,
  containers and streams. Exceptions, RTTI, multiple inheritance and C++20 are not supported
  ([details](#5-c-support)).

Both turn source code directly into WebAssembly. No LLVM, Clang, Emscripten or server is involved.
Both are written in plain C99 with no third-party code, and the C compiler can compile itself.

The same compiler runs inside a web page or Web Worker as a `.wasm` file, and on the command line
as a normal native program. Given the same files and flags, both produce byte-identical output.

Around the compilers ship:

- a C library: `malloc`, stdio over virtual files, `string.h`, all of C99 `math.h`, correctly
  rounded `printf`, `scanf` and `strtod`, `time.h` with the host clock, and most other C17 headers
  (there is no `threads.h` or `signal.h`);
- a small set of headers for graphics, input, audio, time, storage and calling JavaScript
  (`wasm_gfx.h`, `wasm_input.h`, `wasm_audio.h`, `wasm_sys.h`, `wasm_mem.h`, `wasm_js.h`);
- an optional power pack with SIMD and GPU libraries;
- the C++17 standard library for `wasmicc++`, written for this project.

### What makes it different

<!-- features -->
- **No dialect.** The language is standard C and C++ with a short, listed set of GCC and Clang
  extensions, so correct programs also build with GCC and Clang.
- **Checked against Clang.** The tests compile each program with wasmicc and with Clang and
  compare the output. What is known not to work is in [Known limitations](#15-known-limitations).
- **GCC and Clang flags.** Accepts the flags build scripts commonly pass: `-c`, `-o`, `-I`, `-D`,
  `-std=`, `-O*`, `-W*`, `-g`, `-E`, `-M` and friends, `--sysroot`, `--target=wasm32`. Flags that
  mean nothing for WebAssembly are accepted and do nothing. Any other unknown flag is an error that
  names it.
- **Clang-compatible output.** Struct layout, padding, bitfields and the stack pointer follow the
  wasm32 C ABI Clang uses. The import and export macros in `<wasmicc.h>` expand to Clang's own
  attributes.
- **Small.** The compiler and the C library are small enough to load with a web page, and programs
  contain only the code they use.
- **Fast to compile.** Fast enough to recompile on every change in the browser.
- **Errors written for people.** Diagnostics point at the file, line and column, and suggest a fix
  where there is a likely one. The browser API also returns them as structured data, so editors can
  mark them.
- **Safety checks when you ask.** With `-g`, the program traps on null pointer use, out-of-bounds access to arrays of known size, stack overflow and use of a dead stack
  variable. `-ftrapv` adds signed overflow checks. Without these flags, none of the checks are in
  the output.
- **Runs offline.** The playground can be saved for use without a network. Nothing you write
  leaves your machine.
- **Ships as one file.** A program that uses the C library and `wasm_gfx.h` can be exported as a
  single HTML file that runs when opened from disk.

### How it works

<!-- pipeline -->
```
source files -> preprocessor -> C or C++ frontend -> lowering -> WebAssembly writer -> linker -> program.wasm -> host: browser or runner
```

- The compiler never touches the disk or network itself. Every `#include` goes through a file
  loader that the host supplies: memory or the browser's private file system in a page, the real
  disk on the command line.
- There is no large optimizer. wasmicc does cheap work (constant folding, keeping simple locals out
  of memory, removing unused code and data) and leaves the rest to the WebAssembly engine, so
  programs run slower than optimized native code. [Sizes and speed](#13-sizes-and-speed) has the
  measurements.
- Locals whose address is never taken live in WebAssembly locals. Everything else lives on a stack
  in linear memory, which grows down toward address 0, so a stack overflow traps instead of
  corrupting data. It has 64 KB; `-Wl,-z,stack-size=N` changes that.
- The linker drops every function and piece of data nothing uses.
- The C compiler contains no C++ code. `wasmicc++` adds the C++ frontend on top of the same core.

### Using it

#### Command line

```sh
wasmicc hello.c -o hello.wasm
wasmicc -std=c11 -Iinclude -DDEBUG=1 -c a.c -o a.o
wasmicc -c b.c -o b.o
wasmicc a.o b.o -lm -o app.wasm
```

Run the result with Node:

```sh
node platform/host_abi/wasmicc_run.mjs app.wasm
```

C++ with `wasmicc++`:

```sh
wasmicc++ main.cpp -o main.wasm
```

#### In a web page

```html
<script type="module">
  import { wasmiccCreateCompiler } from "./wasmicc/wasmicc_embed.mjs";
  import { wasmiccCreateHost, runMain } from "./wasmicc/wasmicc_host.mjs";

  // Loads wasmicc.wasm and packs/ from next to wasmicc_embed.mjs.
  const cc = await wasmiccCreateCompiler({ useWorker: true });

  const res = await cc.compile({
    files: { "/main.c": '#include <stdio.h>\nint main(void) { puts("hi"); return 0; }\n' },
    args: ["/main.c", "-o", "/out.wasm"],
  });
  if (!res.ok) throw new Error(res.stderr);

  const host = wasmiccCreateHost({ onStdout: (t) => console.log(t) });
  const { instance } = await WebAssembly.instantiate(res.wasm, host.importObject);
  host.bindMemory(instance.exports.memory);
  const status = runMain(instance); // runs main and atexit handlers, flushes stdout
</script>
```

Here `wasmicc/` is the `dist/` folder of the npm package
([section 9](#9-using-it-from-a-web-page)). Serve it as static files from any host: no special
server headers, no cross-origin isolation, no backend. If a source includes `wasm_simd.h`,
`wasm_gpu.h` or `webgpu.h`, `compile()` fetches the power pack first, once.

#### Exporting and importing functions

```c
#include <wasmicc.h>

WASMICC_IMPORT("env", "log_number") void log_number(int n);

WASMICC_EXPORT("add") int add(int a, int b) { return a + b; }
```

These expand to Clang's `import_module`, `import_name` and `export_name` attributes, so the same
file builds with `clang --target=wasm32`.

### Try it

The playground is a small IDE that runs in the browser. Write C or C++ in one file or across folders,
press Ctrl+Enter, and it compiles and runs in the tab. Projects download and import as `.zip`
files.

<!-- site-html: <a class="btn" href="playground/">Open the playground</a> -->

---

## 2. Getting started

### Requirements

- A C99 compiler. The project uses Zig's `zig cc`; MSVC also builds it through CMake.
- [xmake](https://xmake.io), or CMake 3.15 or newer.
- [Node.js](https://nodejs.org) for the build scripts, the runner and the tests.
- Zig is also needed to build the browser version of the compiler and the library packs.
- Optional: `wasm-tools` (validates output in the tests), `wasm-opt` from Binaryen (shrinks the
  browser build).

### Build the native compiler

With xmake:

```sh
xmake f -m release --toolchain=zigcc
xmake
```

The binaries land in `build/<platform>/<arch>/release/` (`wasmicc` and `wasmicc++`).

With CMake:

```sh
cmake -S . -B build/cmake
cmake --build build/cmake --config Release --target wasmicc wasmicc++
```

`CMakeLists.txt` is generated from `xmake.lua` by `node scripts/gen_cmakelists.mjs`. Regenerate it
after changing `xmake.lua`.

### Build the C library and the browser compiler

```sh
node scripts/build_packs.mjs
```

This compiles the C library with wasmicc and writes:

- `build/dist/sysroot/` — headers and libraries for the command line (and a Clang-compatible sysroot);
- `build/dist/packs/` — the same files packed for the browser, plus `manifest.json`;
- `build/dist/wasmicc.wasm` and `build/dist/wasmicc++.wasm` — the compilers built for the browser.

The native compiler finds the sysroot by itself when it sits under `build/`. Elsewhere, pass
`--sysroot <dir>` or set `WASMICC_SYSROOT`.

### First program

```c
/* hello.c */
#include <stdio.h>

int main(void) {
    printf("hello, %s\n", "world");
    return 0;
}
```

```sh
wasmicc hello.c -o hello.wasm
node platform/host_abi/wasmicc_run.mjs hello.wasm
```

The runner calls `main`, runs `atexit` handlers, flushes output and exits with the program's
status. Options: `--entry=<export>` to call another exported function, `--kv=<file>` for the file
that stores the key-value data of `wasm_sys.h` (default `.wasmicc_kv.json`). A program that reads
stdin gets the runner's standard input: `node platform/host_abi/wasmicc_run.mjs app.wasm < input.txt`.

---

## 3. Command line

The command line follows GCC and Clang. Flags a build script commonly passes are accepted; flags
that mean nothing for WebAssembly are accepted and do nothing; any other unknown flag is an error
that names the flag. Exit status is 0 on success and non-zero on any error.

### Accepted flags

<!-- rows -->
| Flag | Meaning |
| --- | --- |
| `-c` | Compile only; write an object file. |
| `-o FILE`, `-oFILE` | Output file. Default `a.out`. |
| `-I DIR`, `-isystem DIR`, `-iquote DIR`, `-idirafter DIR` | Add an include directory. |
| `-D NAME[=VALUE]`, `-U NAME`, `-include FILE` | Define, undefine, or include before the source. Applied in command-line order. |
| `-x c`, `-x c++` | Language of the following files. Otherwise: `.c` is C; `.cpp`, `.cc`, `.cxx`, `.C` are C++. |
| `-std=STD` | C: `c99`, `c11`, `c17`, `c23` and the GCC spellings (`c2x`, `gnu11`, `iso9899:1999`, ...). It sets `__STDC_VERSION__`, and all but `c23` turn the new C23 keywords off ([C](#c)). Without the flag: C17 with the C23 keywords. C++: always C++17. `c++98` to `c++23` and `gnu++XX` are accepted, but change only `__cplusplus`. A C++ standard on a C file (or the reverse) is ignored, like GCC. |
| `-E` | Preprocess only. With `-dM`, print the macro definitions. |
| `-fsyntax-only` | Check the source; write nothing. |
| `-g`, `-g0` ... `-g3` | Debug info and safety checks (`-g0` turns them off). See [section 11](#11-debugging). |
| `-ftrapv`, `-fsanitize=signed-integer-overflow` | Trap on signed integer overflow. |
| `-msimd128`, `-mno-simd128` | Allow or forbid SIMD instructions (needed for `wasm_simd.h`). |
| `-Wl,-z,stack-size=N`, `-z stack-size=N` | Size of the stack in bytes, as with Clang: a multiple of 16, at most 1 GB. Default: 65536. |
| `-l NAME`, `-L DIR` | Link a library, add a library directory. |
| `-nostdlib`, `-nodefaultlibs`, `-nolibc` | Do not link the C library by default. |
| `--sysroot DIR` | Use this directory for system headers and libraries. |
| `--target=wasm32*`, `-target wasm32*` | Accepted; any non-wasm32 target is an error. |
| `-M`, `-MM`, `-MD`, `-MMD`, `-MF FILE`, `-MT T`, `-MQ T`, `-MP` | Write Make dependency files, as GCC does. |
| `-ferror-limit=N`, `-fmax-errors=N` | Stop after N errors (default 20). |
| `-ftemplate-backtrace-limit=N` | C++: show at most N of the uses that led to an error in a template (default 3). `0` shows all of them, also those inside the library headers. |
| `-v` | Print the version and continue. |
| `--version`, `--help` | Print and exit. |

The C library is linked by default. `-lm`, `-lpthread`, `-ldl` and `-lrt` are accepted and refer
to it.

### Accepted, no effect

`-O*` (any level), `-W*` (any warning flag), `-w`, `-Werror`, `-pedantic`, `-pedantic-errors`,
`-fPIC`, `-fpic`, `-pipe`, `-ffreestanding`, `-fno-builtin`, `-fwrapv`, `-fno-exceptions`,
`-fno-rtti`, `-march=`, `-mcpu=` and similar code-generation flags.

> `-w`, `-Werror` and `-pedantic` do not change which diagnostics are shown or whether warnings fail the build.

### Refused

- `-fexceptions`, `-fcxx-exceptions`: "exceptions are not supported".
- Targets other than wasm32.
- Unknown flags that are not warning, optimization or code-generation flags.

### Separate compilation

```sh
wasmicc -c a.c -o a.o
wasmicc -c b.c -o b.o
wasmicc a.o b.o -lm -o app.wasm
```

Object files use a private format, readable only by the same wasmicc version. The linker reports
every unresolved or duplicate symbol and names the files involved. A definition in your own code
takes precedence over one in a library. The linker removes every function and object nothing uses.

---

## 4. Language support

Small programs check these features: each must print the same output with wasmicc as with Clang.
The programs are in `tests/features/corpus/`.

### C

- **C99:** designated initializers, compound literals, flexible array members, bitfields (Clang
  layout), structs passed and returned by value, K&R definitions, `goto` (not into a nested block),
  `switch`, varargs, hex float literals, universal character names, UTF-8 identifiers, `inline`,
  `restrict`, digraphs. An enum without negative values is unsigned, as with Clang. The value of a static
  variable must be a constant; a struct or the variables of one file may not need more than 4 GB.
- **Variable length arrays:** one-dimensional VLAs and VLA parameters (`int a[n]`). Only the first
  dimension may be a runtime value; `int a[n][m]` is rejected with an error.
- **C11/C17:** `_Static_assert`, `_Generic`, `_Alignas`/`_Alignof`, `_Noreturn`, anonymous structs
  and unions, `u8`/`u`/`U` literals. `_Atomic` and `_Thread_local` compile as ordinary objects
  (programs are single-threaded). There is no `<threads.h>`.
- **C23, with every `-std=`:** `#embed`, `__has_include`, `__has_embed` and `__has_c_attribute` in `#if`,
  `0b` literals, `1'000` digit separators, `[[...]]` attributes, `{}` initializers, `__VA_OPT__`,
  `#elifdef`/`#elifndef`, `#warning`.
- **C23, with `-std=c23` or no `-std=`:** `nullptr`, `bool`/`true`/`false` as keywords,
  `typeof`/`typeof_unqual`, `constexpr`, `auto` type inference. `nullptr_t` needs `-std=c23`.
- **Not there from C23:** `_BitInt`, enums with a chosen type, a label at the end of a block, `<stdckdint.h>`,
  `<stdbit.h>`, and `%b` in `printf`.
- **Preprocessor:** the C standard's macro examples (6.10.3.5) give the same result as Clang.
  `#if` uses `intmax_t`/`uintmax_t` arithmetic. `#line` changes `__LINE__` and `__FILE__`.
  `#pragma once`, `pack` (with `push`, `pop` and names), `push_macro` and `pop_macro` work, also as
  `_Pragma`; other pragmas are ignored. The GNU forms `args...` and `, ## __VA_ARGS__` work. Clang's wasm32 predefined
  macros are defined (`__wasm__`, `__wasm32__`, `__ILP32__`, `__SIZE_TYPE__`, `__INT_MAX__`, ...),
  plus `__WASMICC__`.
- **Attributes:** `packed`, `aligned`, `constructor`, `noreturn` and `weak` work. Attributes that would change
  what the program means and are not supported (`vector_size`, `mode`, `alias`, `cleanup`, `destructor` and others)
  are an error; the rest are ignored. Bit-fields in a packed struct are an error.
- **Builtins:** `__builtin_offsetof`, `__builtin_nan`/`inf`/`huge_val`, and
  `__builtin_sqrt`/`floor`/`ceil`/`trunc`/`rint`/`nearbyint`/`fabs`/`copysign` (and `f` forms),
  which become single WebAssembly instructions.
- **Not supported:** `_Complex` (clear error), inline `asm` (clear error), `setjmp`/`longjmp`.
- **Difference from Clang:** `long double` is 64-bit (Clang uses 128-bit on wasm32).
- **Conformance:** the tests also run the public
  [c-testsuite](https://github.com/c-testsuite/c-testsuite). Tests 00124, 00199, 00201 and 00209 are
  skipped because they fail (function-pointer declarators, `goto` into a nested block, a macro rescan
  case). Tests 00210, 00213, 00214 and 00216 are skipped because they use GNU extensions.

C++ has its own section: [C++ support](#5-c-support).

---

## 5. C++ support

`wasmicc++` compiles C++17 and C. The table below has the parts of C++17 that it leaves out, and
[Known limitations](#15-known-limitations) has the known faults. For C files it gives the same output as `wasmicc`.

```sh
wasmicc++ main.cpp shapes.cpp -o app.wasm
node platform/host_abi/wasmicc_run.mjs app.wasm
```

- `.cpp`, `.cc`, `.cxx` and `.C` files are C++; `.c` files are C, also when both are in one command.
- The language is always C++17. Another `-std=` changes only the value of `__cplusplus`.
- The C++ runtime (`-lstl_rt`) and the C library are linked by default.
- In a web page, ask for the C++ compiler with `language: "c++"` ([section 9](#9-using-it-from-a-web-page)).

### Not supported

<!-- rows -->
| Feature | What happens |
| :--- | :--- |
| Exceptions (`try`, `catch`, `throw`, `<stdexcept>`) | An error. The library prints a message and stops the program where the standard says it throws. |
| RTTI (`dynamic_cast`, `typeid`, `<typeinfo>`) | An error. |
| Multiple and virtual inheritance | An error. |
| Threads (`<thread>`, `<mutex>`, `<atomic>`, `<future>`) | An error at the `#include`. `thread_local` variables work as static ones. |
| `<regex>`, `<filesystem>`, `<locale>`, `<codecvt>`, `<memory_resource>`, `<execution>`, `<scoped_allocator>` | An error at the `#include`. |
| The `noexcept` operator, the `is_nothrow_*` traits and `move_if_noexcept` | An error. `noexcept` on a function is accepted. |
| C++20: concepts, coroutines, modules, `<=>`, `consteval`, designated initializers, `<ranges>`, `<format>` | An error. Of the C++20 headers only `<span>` is there. |
| The special math functions of `<cmath>` (`beta`, `legendre`, `riemann_zeta` and the rest) | An error. |
| Inline assembly | An error. |

<!-- site-html: <p><a href="cpp-checks.html">C++ checks</a> lists every program that is checked.</p> -->

### Language

- namespaces, references, `enum class`, casts, `auto`, `decltype`, `static_assert`, raw strings;
- classes: constructors, destructors, copy and move, `friend`, static members, operator overloading;
- single inheritance, virtual functions, abstract classes, pointers to members;
- `using Base::member` in a class, and inherited constructors (`using Base::Base`);
- function and class templates, specialisation, variadic templates, fold expressions, deduction guides;
- explicit instantiation (`template class Box<int>;`) and `extern template`, so template code can stay in one `.cpp` file;
- lambdas, also in constant expressions and as function pointers, range-based `for`, `if constexpr`, and structured bindings of arrays, members and tuple-like classes;
- class template arguments deduced from constructors and guides; `auto &`, `auto &&` and `decltype(auto)` results;
- `constexpr` functions and variables of any literal type, with loops, objects, arrays, pointers and
  references; overflow, a wrong index or division by zero in a constant is an error;
- temporaries, returned objects and aggregate members are made and destroyed when C++17 says;
- every form of `new` and `delete`: arrays, placement, `std::nothrow`, aligned, class-specific and replaced
  global functions; `alignas` and `alignof`;
- operator and conversion functions called by name;
- user-defined literals of every form: cooked, raw, template, string and character;
- members and namespace functions defined outside their class or namespace, including those of nested
  classes and class templates; a definition that matches no declaration is an error;
- global objects, C headers and `extern "C"`.

### Standard library

These headers work: `<algorithm>`, `<any>`, `<array>`, `<bitset>`, `<charconv>`, `<chrono>`, `<complex>`,
`<deque>`, `<forward_list>`, `<fstream>`, `<functional>`, `<initializer_list>`, `<iomanip>`, `<ios>`,
`<iosfwd>`, `<iostream>`, `<istream>`, `<iterator>`, `<limits>`, `<list>`, `<map>`, `<memory>`, `<new>`,
`<numeric>`, `<optional>`, `<ostream>`, `<queue>`, `<random>`, `<ratio>`, `<set>`, `<span>`, `<sstream>`,
`<stack>`, `<streambuf>`, `<string>`, `<string_view>`, `<system_error>`, `<tuple>`, `<type_traits>`,
`<unordered_map>`, `<unordered_set>`, `<utility>`, `<valarray>`, `<variant>`, `<vector>`, and the C wrapper
headers (`<cstdio>`, `<cmath>`, `<cwchar>` and so on) except `<csignal>`, `<ciso646>`, `<cstdalign>`, `<cstdbool>`,
`<ccomplex>` and `<ctgmath>`. `<cwctype>` works only after `<cwchar>` or a header that includes it, such as `<string>`.

**Where the standard library throws**, the program prints a message with the name of the function and what was wrong,
such as `vector at: index 7 out of range for size 5` or `stoi: the text does not start with a number`, and stops.
This holds with and without `-g`. `new` without enough memory prints `operator new: out of memory`.

#### Details and differences

- `long double`, `wchar_t`, `char16_t` and `char32_t` are types of their own, as C++ requires.
  `long double` still has the size and precision of `double`, and `std::numeric_limits` reports that.
- `<type_traits>` has every C++17 trait except the `is_nothrow_*` family.
- `<memory>` leaves out `bad_weak_ptr` (exceptions), `get_deleter` and `dynamic_pointer_cast` (RTTI), the
  atomic functions for `shared_ptr` (threads). Making a `shared_ptr`
  from an expired `weak_ptr` prints `shared_ptr constructor: the weak_ptr has expired` and stops the program.
- `<string>` and `<string_view>` have every C++17 member. A string keeps up to 10 characters inside the
  object and grows as in libc++. `std::pmr` is left out, and `std::getline` needs `<istream>` or `<iostream>`.
  `at` or `substr` with a bad position, and `stoi` and its relatives on bad input, print a message such as
  `string at: index 6 out of range for size 5` and stop the program.
- `<vector>`, including `vector<bool>`, and `<array>` have every C++17 member. `capacity()` grows as in libc++.
  When a vector grows, it moves its elements if they can be moved. libc++ copies them when the move constructor is
  not `noexcept`. `at` with a bad index prints a message and stops the program.
- `<deque>`, `<list>` and `<forward_list>` have every C++17 member. `at` of a deque with a bad index prints a
  message and stops the program. Sorting and merging lists compares elements in the same order as libc++.
- `<stack>` and `<queue>` have every C++17 member. `priority_queue` returns equal elements in the same order as libc++.
- `<map>` and `<set>`, with `multimap` and `multiset`, have every C++17 member, including node handles, `merge` and
  lookup with other types than the key. They compare keys as often as libc++. `at` with a missing key prints
  `map at: the key is not in the map` and stops the program.
- `<unordered_map>` and `<unordered_set>`, with the `multi` versions, have every C++17 member. Buckets grow as in
  libc++, so elements come in the same order there. `at` with a missing key prints
  `unordered_map at: the key is not in the map` and stops the program.
- `<bitset>` has every C++17 member. A position past the end, a wrong
  character in the text or a value too large for `to_ulong` prints a message such as
  `bitset set: position 9 out of range for size 8` and stops the program.
- `<optional>` has every C++17 name except `bad_optional_access` (exceptions). `value` of an empty one prints
  `optional value: the optional is empty` and stops the program.
- `<variant>` has every C++17 name except `bad_variant_access` (exceptions). `get` of another alternative prints
  `variant get: the variant holds another alternative` and stops the program. Assigning a value of another
  alternative builds it in place; libc++ may first make a temporary and move it.
- `<any>` has every C++17 name except `type()` (RTTI) and `bad_any_cast` (exceptions). `any_cast` to another type
  prints `any_cast: the any holds another type` and stops the program. Moving an `any` never moves the value inside it;
  libc++ does that for small types whose move is `noexcept`.
- `<tuple>` has every C++17 name.
- `<algorithm>` and `<numeric>` have every C++17 function except the forms that take an execution policy. `sort`, `nth_element`
  and the heap functions leave equal elements in the same order as libc++, and `shuffle` and `sample` pick the
  same elements.
- `<functional>` leaves out `bad_function_call` (exceptions), and `target` and `target_type` (RTTI). Calling an empty `std::function` prints `function: it is empty, so it cannot be called`
  and stops the program.
- `<iostream>` has `cout`, `cin`, `cerr` and `clog`. All files of a program share them, and they are ready before
  the first constructor of a global object runs. They write through `stdout`, `stdin` and `stderr`, so `printf` and
  `cout` can be mixed. Numbers print digit for digit as with libc++.
- A stream that reaches a state chosen with `exceptions` prints a message such as
  `ios clear: failbit was set, and exceptions() asks to stop then` and stops the program. The stream classes leave out
  `ios_base::failure` (exceptions) and `imbue` and `getloc` (locales). `wcout` and the other wide standard streams do not exist.
- An `iostream` is built on `istream` alone, because multiple inheritance is not supported. A `stringstream` or
  `fstream` can be passed as an `istream &` or an `ostream &`, but its address is not an `ostream *`.
- `<iomanip>` has every C++17 name. `put_money`, `get_money`, `put_time` and `get_time` follow the C locale, so
  amounts are whole numbers without a currency sign, and month and day names are English.
- `<fstream>` reads and writes the files that `fopen` does. A wide file stream stores each `wchar_t` as 4 bytes.
- `<charconv>` has every C++17 name, for all integer types, `float` and `double`. The shortest form reads back as the
  same number, and all forms match libc++. A number out of range sets the value to 0 or infinity as in libc++, for
  floating-point types only. A base outside 2 to 36 prints `to_chars: the base must be from 2 to 36` and stops the program.
  With `chars_format::fixed`, libc++ misreads some long digit strings that an exponent follows; `wasmicc++` does not.
- `<system_error>` has every C++17 name except the class `system_error` (exceptions). The numbers of `std::errc` are
  those of Linux.
- `<ratio>` has every C++17 name. A result that does not fit in `intmax_t` is an error.
- `<chrono>` has every C++17 name. `system_clock` counts microseconds, `steady_clock` counts nanoseconds and
  `high_resolution_clock` is `steady_clock`, as in libc++. How finely they tick depends on the host: its wall
  clock counts milliseconds, and browsers round the steady clock.
- `<random>` has every C++17 name. Engines and distributions give the same numbers as libc++ for the same seed.
  The last digit of a `float` result can differ where it goes through `log`, because `logf` rounds differently.
  `std::random_device` takes its numbers from the host (`sys_random`); `entropy()` returns 0.
- `<complex>` has every C++17 name. Products and quotients with infinities follow Annex G of the C standard.
  Results are as accurate as the functions of `math.h` ([section 6](#6-c-library)).
- `<valarray>` has every C++17 name. Operators return a `valarray`, where libc++ returns an expression object that
  points to its operands. Copying one masked part to another pairs up the elements that each mask chose; libc++
  uses the places of the target for both.
- A failed `assert` prints the same message as in C, `Assertion failed: n > 0 (main.cpp:5 in fill)`, and stops the
  program. Each `#include <cassert>` switches `assert` on or off again, as `NDEBUG` says at that point.
- The host headers (`wasm_sys.h`, `wasm_gfx.h` and the rest), `WASMICC_IMPORT` and `WASMICC_EXPORT` work in C++ as in C.
- `<span>` is a C++20 header that `wasmicc++` also offers in C++17 mode.
- `std::numeric_limits<float>::signaling_NaN()` gives a quiet NaN.
- Classes have the same size and layout as with Clang, including empty bases and reused padding.
- A class template is read only when a complete class is needed, so naming `C<int>` as a template
  argument, in a function declaration, or behind a pointer or reference, is not an error by itself.
- When there is no memory left, `new` prints `operator new: out of memory` and stops the program, unless a
  new-handler is set or the `std::nothrow` form is used.
- A local variable cannot be aligned to more than 16 bytes; globals and `new` objects can.
- `<csetjmp>` can be included, but `setjmp` and `longjmp` are not supported.
- Some functions of the C wrappers exist only in C++, because the C library lacks
  them: `tmpfile`, `tmpnam` (both report failure), `mblen`, `quick_exit`, `at_quick_exit`, `strcoll`,
  `strxfrm`, `asctime`, `ctime`, `timespec_get`, `wcstoimax`, `wcstoumax`, wide-character input and
  output (`wprintf`, `wscanf`, `fgetws` and the rest), and the less common `wcs*` functions.
- `printf`, `scanf` and `strftime` come from the C library ([section 6](#6-c-library)).

### Start and end of a program

- Global objects are made before `main` starts, in the order of the files on the command line.
- Global and static objects are destroyed, and `atexit` functions called, in the reverse order of their making,
  when `main` returns or `exit` is called. There is no limit to their number; C programs can have 32 `atexit` functions.
- In a program that draws with `sys_on_frame`, this happens when the frame loop ends
  ([section 9](#9-using-it-from-a-web-page)).

### Error messages

- a library name without its header or `std::` is reported once, with the header to include;
- calling a function that can change its object on a `const` object says so;
- warnings for: a condition that assigns, an unused `==`, copying only the base part of an object,
  deleting through a base class without a virtual destructor, a missing `return`, a variable used
  before it has a value, a returned address of a local variable, and a local variable that nothing uses
  (write `[[maybe_unused]]` to keep one without the warning);
- a lambda that does not fit a function pointer says why: captures, parameters or result type.

### Compile-time limits

They are the same in the native and the browser compiler.

| What | Limit | Clang |
| :--- | ---: | ---: |
| Templates that need each other (classes, variables, functions with an `auto` result) | 256 levels | 1024 |
| Function templates whose bodies call the next one | 1024 levels | 1024 |
| Nested blocks, statements and expressions in all of those levels together | 800 | none |
| Statements run by one constant evaluation (large objects count too) | 1,048,576 | 1,048,576 |
| Nested calls in a constant evaluation | 512 | 512 |
| Memory for one constant evaluation | 64 MB | none |

Past a limit there is one error. For a constant evaluation, a note shows the line where it stopped, such as
`the evaluation stopped here after 1048576 steps; it may never end`. The limits cannot be changed with an option.

---

## 6. C library

The C library is written in C, compiled by wasmicc, and builds with Clang from the same source.
In the browser it is a separate cached file (the `libc` pack).

Headers: `assert.h`, `complex.h` (error: not supported), `ctype.h`, `errno.h`, `fenv.h`,
`inttypes.h`, `locale.h` (`"C"` only), `math.h`, `setjmp.h` (declared, not implemented),
`stdatomic.h`, `stdio.h`, `stdlib.h`, `string.h`, `tgmath.h`, `time.h`, `uchar.h`, `wchar.h`,
`wctype.h`. Built into the compiler: `stdint.h`, `stddef.h`, `stdbool.h`, `stdarg.h`,
`stdalign.h`, `stdnoreturn.h`, `float.h`, `iso646.h`, `limits.h`, `wasmicc.h`.

Missing on purpose: processes, signals, threads, sockets. `getenv` returns `NULL`.

Missing so far: `tmpfile`, `tmpnam`, `mblen`, `mbtowc`, `wctomb`, `mbstowcs`, `wcstombs`, `quick_exit`, `strcoll`,
`strxfrm`, `asctime`, `ctime`, `timespec_get`, wide-character input and output (`wprintf`, `fgetwc` and the rest),
`wcstok`, `wcstof` and `wcsftime`.

- **Memory:** `malloc`, `calloc`, `realloc`, `free`, `aligned_alloc`; 16-byte alignment; `NULL`
  when memory runs out. The time of a call does not grow with the number of blocks in use.
- **stdio:** `stdout` is line-buffered and `stderr` unbuffered; both go to the host. `stdin` reads
  from the host (the runner's standard input, or the `stdin` option in a page). `fopen`
  reads and writes the virtual file system. Output is flushed at exit.
- **printf and scanf:** every C99 conversion, including `%a`, `%n`, `%[...]`, `%ls` and `%lc` (as UTF-8),
  field widths and length modifiers. `printf` prints the exact decimal value of a double, correctly rounded.
  `strtod`, `strtof` and `scanf` round correctly and accept hex floats, `inf` and `nan`.
  `scanf` leaves the character that ends a field in the stream for the next read.
- **math.h:** every C99 function, with `f` and `l` variants, and the classification macros.
  `sqrt`, `floor`, `ceil`, `trunc`, `fabs`, `fmod`, `remainder`, `remquo`, `rint`, `round`,
  `nextafter`, `ilogb`, `logb` and `scalbn` are exact. `exp`, `log`, `pow`, the trigonometric
  and hyperbolic functions, `erf` and the gamma functions are accurate to about 12 significant
  digits, not to the last bit, also for very large angles. Infinities, NaN and -0 give the values that C99 asks for.
  `fma` rounds the product before the sum.
- **inttypes.h:** all `PRI*` and `SCN*` macros. **wchar.h:** the common `wcs*` and `wmem*`
  functions, `wcstol`, `wcstod`, `btowc`, `wctob`, `mbsinit`.
- **time.h:** `time()` and `clock()` read the host's wall clock and monotonic clock.
  Local time is UTC. `strftime` has every C17 field, in the `"C"` locale.

---

## 7. Environment headers

Plain C headers for what a program needs from its surroundings. They are part of the base
download, add nothing to a program that does not include them, and declare WebAssembly imports
that the host provides ([section 10](#10-host-abi)).

<!-- rows -->
| Header | Covers |
| --- | --- |
| `wasm_mem.h` | Memory size and growth, heap and stack bounds. |
| `wasm_gfx.h` | A linear framebuffer and 2D canvas drawing. |
| `wasm_input.h` | Keyboard, pointer and gamepad state and events. |
| `wasm_audio.h` | A PCM sample buffer filled at a fixed rate. |
| `wasm_sys.h` | Monotonic and wall clocks, random bytes, the frame callback (`sys_on_frame`), key-value storage. |
| `wasm_js.h` | Calling page JavaScript and being called from it; passing UTF-8 strings and bytes. Not available in the command-line runner. |

The function lists are in the headers themselves, in `runtime/env/`.

`<wasmicc.h>` provides the import and export macros:

```c
#include <wasmicc.h>

WASMICC_IMPORT("env", "log_number") void log_number(int n);

WASMICC_EXPORT("add") int add(int a, int b) { return a + b; }
```

They expand to Clang's `import_module`, `import_name` and `export_name` attributes, so the same
file builds with `clang --target=wasm32`. `__attribute__((weak))` also works on functions and global variables.

---

## 8. Power pack: SIMD and GPU

One optional pack (17.5 KB gzipped) with:

- `wasm_simd.h` and `wasm_simd128.h` — 128-bit SIMD with the same names as Clang's
  `wasm_simd128.h`. Needs `-msimd128`.
- `wasm_gpu.h` — a small C GPU library. Built-in 2D and 3D pipelines run on WebGPU and on WebGL2;
  custom WGSL shaders and compute need WebGPU.
- `webgpu.h` — the standard C WebGPU header and implementation, for porting existing code.

In a web page the pack is fetched the first time a source includes one of these headers. On the
command line, add its folder: `-I runtime/simd`, `-I runtime/gpu` or `-I runtime/webgpu`
(with `runtime/webgpu/webgpu.c` as one of the sources). The command-line runner has no GPU and refuses GPU
imports with a message. GPU code has been tested in Chrome and Edge only.

---

## 9. Using it from a web page

### The package

`node scripts/build_npm.mjs` builds the npm package in `build/npm/package` and packs it to
`build/npm/wasmicc-<version>.tgz` (about 550 KB). It is not published to npm yet. Its `dist/`
folder holds everything a page needs:

```
dist/wasmicc.wasm           the C compiler
dist/wasmicc++.wasm         the C and C++ compiler
dist/packs/                 manifest.json, libc, env, stl-rt (C++ only) and power packs
dist/wasmicc_embed.mjs      the compiler API         (import "wasmicc")
dist/wasmicc_host.mjs       runs compiled programs   (import "wasmicc/host")
dist/wasmicc_gpu.mjs, dist/wasmicc_webgpu.mjs        GPU hosts ("wasmicc/gpu", "wasmicc/webgpu")
dist/wasmicc_run.mjs        command-line runner      (npx wasmicc-run program.wasm)
```

A page loads only the compiler it asks for, and `stl-rt` only with the C++ compiler. Serve the
`dist/` folder as it is from any static host; no special server headers and no backend are
needed. Keep the compiler and the packs from the same version: the manifest records each pack's
SHA-256 and version, and the compiler refuses packs that do not match.

### Compiling and running

```html
<script type="module">
  import { wasmiccCreateCompiler } from "./dist/wasmicc_embed.mjs";
  import { wasmiccCreateHost, runMain } from "./dist/wasmicc_host.mjs";

  // With no options, the compiler and packs are loaded from next to wasmicc_embed.mjs.
  const cc = await wasmiccCreateCompiler({ useWorker: true });

  const res = await cc.compile({
    files: { "/main.c": '#include <stdio.h>\nint main(void) { puts("hi"); return 0; }\n' },
    args: ["/main.c", "-o", "/out.wasm"],
  });
  if (!res.ok) throw new Error(res.stderr);

  const host = wasmiccCreateHost({ onStdout: (text) => console.log(text) });
  const { instance } = await WebAssembly.instantiate(res.wasm, host.importObject);
  host.bindMemory(instance.exports.memory);
  const status = runMain(instance); // runs main and atexit handlers, flushes stdout
</script>
```

`wasmiccCreateCompiler(options)`:

- `language` — `"c"` (the default) or `"c++"`. `"c++"` loads `wasmicc++.wasm`, which compiles C and C++ files,
  and the C++ runtime pack. With `wasmUrl` or `wasmBytes`, give the compiler that fits the language;
- `wasmUrl` or `wasmBytes` — the compiler;
- `manifestUrl` or `manifest` — the pack list (`baseUrl` overrides where packs are fetched from);
- if none of these last four is given, `wasmicc.wasm` (or `wasmicc++.wasm`) and `packs/manifest.json` next to
  `wasmicc_embed.mjs` are used. This works in browsers and in Node (where `file:` URLs are read
  from disk). If only some are given, nothing is assumed: a missing manifest means no packs;
- `useWorker` — compile in a Web Worker;
- `autoLoadPacks` — set to `false` to stop automatic loading of the power pack.

It returns `{ compile, loadPack, hasPack, terminate }`. `compile({ files, args })` returns
`{ ok, rc, wasm, diags, stderr }`. Each entry of `diags` has `severity`, `file`, `line`, `col`,
`length`, `message` and `fix`. One compiler instance can be reused for many compiles.

`wasmiccCreateHost(options)` takes `onStdout`, `onStderr`, `stdin` (a string or bytes the
program reads as its input, or a function `(maxBytes) => string | bytes | null` called
synchronously whenever the program needs more; `null` or empty means end of input), `canvas`, `kvStore`, `jsImports` and related options, and returns
`importObject`, `bindMemory` and `pushEvent`. `runMain(instance)` returns the exit status;
`exit()` inside the program ends it with that status. If the compiler itself fails, for example on a program that is
nested too deeply, `compile` rejects with an `Error`, and the next `compile` works again.

A program that draws calls `sys_on_frame(fn)` from `wasm_sys.h` and returns from `main`. The page
then calls `fn` once per display frame:

```js
const status = runMain(instance, host);
const loop = startFrameLoop(instance, host);   // from wasmicc_host.mjs; returns { stop, done }
const result = await loop.done;                // { status } when the program stops or calls exit()
```

With the host as its second argument, `runMain` leaves the `atexit` handlers, the destructors of global C++ objects
and the last flush of `stdout` to the end of the frame loop. Without it they run when `main` returns, and the
frames of a C++ program would use destroyed objects. Text without a newline shows during the loop only after
`fflush(stdout)` or `std::flush`.

`wasmiccAttachInput(canvas, host)` feeds keyboard and pointer events on the canvas to
`wasm_input.h`. The GPU hosts are separate modules: `wasmiccCreateGpuHost` (`wasm_gpu.h`) and
`wasmiccCreateWebGpuHost` (`webgpu.h`); add their `imports` to the import object as
`wasmicc_gpu` and `wasmicc_webgpu`.

To keep the page responsive, run the program in a Web Worker. Hand the canvas over with
`canvas.transferControlToOffscreen()` and pass the result to the host as `canvas`. The host's
`onResize(w, h)` option reports the canvas size. On the page, call
`wasmiccAttachInput(canvas, { pushEvent: (...args) => worker.postMessage(args) }, { size: () => [w, h] })`
and call `host.pushEvent(...args)` in the worker. `platform/playground/app.mjs` and
`runner.worker.mjs` show all of this in use.

`exportStandaloneHtml({ title, wasmBytes, entry, stdin })` returns one HTML file that contains
the program and runs when opened from disk. It works for C and C++ programs and supports the C and C++ libraries and `wasm_gfx.h`, including
frame callbacks; it does not include the GPU hosts or `wasm_js.h`.

### The playground

`platform/playground/` is the editor in the browser, and a worked example of the API above. It
compiles C and C++. `wasmicc++.wasm` is downloaded the first time C++ is used, so C
projects never load it.

- The editor is [CodeMirror 6](https://codemirror.net/) (MIT) with its C and C++ modes: syntax colours,
  bracket matching, auto-indent, search (Ctrl+F), undo per file and errors underlined in place.
  It is bundled into `platform/playground/vendor/codemirror.mjs` by
  `node scripts/vendor_codemirror.mjs`, with every bundled package's license next to it, so the
  page loads nothing from other sites. The bundle is about 135 KB gzipped and only the playground
  loads it.
- The switch at the top picks C or C++. Each has a project of its own, which starts as a hello world
  program and is kept when you switch.
- A project is a tree of files and folders, kept in the browser's private file system. Every `.c`
  and `.cpp` file in every folder is compiled and linked together, each in its own language. `#include "x.h"` looks next to the
  including file first, then from the project folder (`-I /project`), so `#include "lib/x.h"`
  works from anywhere.
- Files open in tabs. The file panel opens with the button at the top left or Ctrl+B. The menu beside a
  file or folder renames, moves, downloads or deletes it. Files with errors or warnings are marked in
  the tree and the tabs.
- The project menu starts a new project, imports files or a `.zip`, opens a local folder (Chromium
  only), downloads the project as a `.zip`, and exports the program as one HTML file. A `.zip` or a
  folder replaces the project. Dropping files, a folder or a `.zip` on the file list or the editor
  imports them too. Imports keep text files only and skip hidden folders, `node_modules` and `build`.
- Build options sets the C standard (C99, C11 or C17), the safety checks of `-g`, `-ftrapv` and
  `-msimd128`, or takes any `wasmicc` flags as text, such as `-std=c23`. C++ is always C++17.
- Output is a terminal, as on the command line: when the program reads input it waits, and you
  type into the Output panel. Enter sends the line, Ctrl+D ends input (`EOF`) and Ctrl+C stops
  the program. Pasting several lines sends each one. `stdout` is flushed before every read, so a
  prompt printed without a newline shows before the program waits.
- The other panels appear when there is something to show: Diagnostics (with a button for the fixes the
  editor can make), Canvas (when the program draws) and Memory (with `-g`). The line under the output
  gives the exit code; hover or press it for the compile time, the run time and the size.
- Settings has the theme, the place of the output (beside or below the editor), hot reload (compile and
  run again after each edit) and saving everything for offline use. Drag the line between the editor
  and the output to resize them; double-click it to reset.
- In a window up to 900 pixels wide the file panel slides over the editor, and the output sits below the
  editor, or beside it when the window is also short. Up to 600 pixels wide, two tabs switch between the
  code and the output.
- Every program runs in a Web Worker, so the page never freezes and Stop ends a program that
  never returns. Programs that draw get the canvas as an `OffscreenCanvas`.
- A program in a worker cannot receive messages while it runs, so it cannot simply wait for a
  line from the page. To read input it makes a synchronous request to `__stdin`, which the
  playground's service worker (`sw.js`) holds open until you press Enter. This needs no special
  server headers, so it works on GitHub Pages. Until the service worker has started (the first
  seconds of a first visit) a program reads an empty input.
- The C compiler and the packs C needs are cached on the first visit, and the C++ compiler when it is
  first used. "Save for offline use" caches both compilers and every pack.

### The site

`node scripts/build_site.mjs` builds the docs site and the playground into `build/site/`:

```
index.html, <section>.html   this file, one page per section, and the list of C++ checks
assets/                      site.css, theme.js, highlight.mjs, fonts/
playground/                  the playground
wasmicc/                     the npm package's dist/ folder: compiler, packs, host files
```

The site ships its own fonts, Inter and JetBrains Mono (Latin subset), in `platform/site/fonts/`
with their licenses (SIL Open Font License 1.1). It loads nothing from other sites.

Every URL in the site is relative, so it works at a domain root or under a sub-path such as
`https://<user>.github.io/wasmicc/`. To try it locally:

```sh
node scripts/serve_site.mjs --build    # http://127.0.0.1:8080/wasmicc/ (pass a port to change it)
```

`.github/workflows/pages.yml` publishes `build/site` to GitHub Pages on every push to `main` that
changes the docs or the sources the site is built from. It can also be run by hand.

---

## 10. Host ABI

A compiled program talks to its host through a fixed, versioned set of WebAssembly imports in four
groups: graphics, input, audio and system (clocks, frame callback, key-value storage), plus `env` for
stdin, stdout, stderr and `exit`. The GPU
libraries add optional groups. Values crossing the boundary are only integers, floats and pointers
into linear memory.

Hosts:

- the browser shim, `platform/host_abi/wasmicc_host.mjs`;
- the runner, `platform/host_abi/wasmicc_run.mjs`, which uses the same shim on Node or Bun.

A host that lacks a group the program imports refuses it with one message naming the library.

---

## 11. Debugging

- **Diagnostics** give file, line and column, show macro expansion steps, and suggest a fix where
  there is a likely one (for example a missing `;` on the right line). The compiler recovers and
  reports up to 20 errors by default. In C++ one mistake normally gives one error, which names your
  types, such as `cannot convert 'int' to 'P'` or `expected ';' after the class`.
- **`-g`** adds a `name` section and debug records, and makes the program trap on: null pointer use, out-of-bounds access to arrays of known size, stack overflow,
  and use of a stack variable after its function returned. The trap names the functions that were running,
  not the line. In C++, `[]` on `vector`, `string`, `array` and `span` checks the index and prints,
  for example, `vector []: index 7 out of range for size 5 (main.cpp:12:9)` before the trap.
- **Names of C++ functions** are written as in the program, for example `Shape::area() const` or
  `std::vector<int>::push_back(const int &)`, in the `name` section, the debug records and the linker's
  errors (`unresolved symbol 'Shape::area() const'`). After a trap in a program built with `-g`,
  `wasmicc_run.mjs` and the playground list the functions that were running, the innermost first;
  `trapCalls(err)` in `wasmicc_host.mjs` gives the same list to other hosts.
- **`-ftrapv`** traps on signed integer overflow.
- Without these flags none of the checks are in the output.
- With `-g`, the playground's Memory tab shows the program's global and static variables and, after a
  trap, the variables of each running function that are kept in memory. In C++ it opens `this`, classes,
  base classes, bit-fields and enums, the elements of `vector` and `string`, and what a pointer or
  `unique_ptr` points to, as the class the object was made as. For a `struct` in C it shows only the
  size. Below that are the size of memory, the stack pointer after the run and a hex view.
- C++ object files made with `-c -g` keep these records through linking; C object files keep only the
  names of functions and global variables.

---

## 12. Compatibility with GCC and Clang

- The same source builds with `clang --target=wasm32` using the sysroot in `build/dist/sysroot`.
- Struct layout, padding, bitfields, varargs and the stack pointer follow the wasm32 C ABI that
  Clang uses.
- Generated WebAssembly uses only: the 1.0 core, sign-extension, non-trapping float-to-int, bulk
  memory and mutable globals. SIMD only with `-msimd128`.
- Known differences: 64-bit `long double`; [flags accepted without effect](#accepted-no-effect); `math.h`
  accuracy ([section 6](#6-c-library)).

---

## 13. Sizes and speed

| File | Size (gzip) |
| --- | --- |
| `wasmicc.wasm` (C) | 69.5 KB (185,212 bytes raw) |
| `wasmicc++.wasm` (C and C++, C++ headers built in) | 381.4 KB (1,415,335 bytes raw) |
| `libc` pack | 51.1 KB |
| environment headers pack | 3.9 KB |
| `stl-rt` pack (C++ only) | 2.0 KB |
| `wasmicc_host.mjs` | 6.8 KB |
| `wasmicc_embed.mjs` | 5.9 KB |
| power pack (optional) | 17.5 KB |

The base download is about 137 KB gzipped for C and about 450 KB for C++.

Program sizes: an empty program is 80 bytes. A hello world with `puts` is 5,876 bytes; one that
calls `printf` is about 17.7 KB, because `printf` always includes the floating-point formatter.

C++ program sizes: an empty program is 80 bytes, and a hello world with `std::cout` is 11,198 bytes.
Template code that is not used is not in the program, and code that several files make from the same
template is there once.

Compile speed, with the browser build: loading the compiler takes under 5 ms; a 300-line program
compiles in 5–9 ms; `stb_image.h` takes 180–200 ms; throughput is about 45,000–56,000 lines per
second.

Run-time speed: C programs of the benchmark set take on average about 1.2 times as long as native code
from Clang `-O2` for a standard x86-64 processor. C++ programs take longer, about 4 times on average,
because each small function stays a call for the WebAssembly engine to remove: about 3 times for
sorting, 5 times for maps, 2 times for building strings and 9 times for a matrix class. The test
harness fails when either average is above 5.

---

## 14. Building and testing

Source layout:

<!-- rows -->
| Path | Contents |
| --- | --- |
| `core/` | Shared by C and C++: source and diagnostics, preprocessor, lowering, WebAssembly writer, linker, driver. No OS calls. |
| `lang/c/` | The C frontend. `c_build.h` builds typed C trees for any producer; `c_ast.h` lists what lowering needs from them. |
| `lang/cpp/` | The C++ frontend and the C++ standard library headers. |
| `cli/` | The native command line (the only code that touches the file system). |
| `runtime/` | C library, environment headers, `stl_rt`, SIMD, GPU and WebGPU libraries. |
| `platform/` | Browser embed, host shim and runner, playground, docs site styles, and unfinished Rust bindings that do not match the host yet. |
| `scripts/` | Browser build, packs, generators, guardrail checks. |
| `tests/` | `harness.mjs` runs the main suite. The rest is in folders: `unit/` (C test programs), `compiler/`, `runtime/`, `features/` (the feature suite and its programs), `platform/`, `perf/`, `external/` (the GCC and libc++ suites), `support/` and `fixtures/`. |

Tests:

```sh
node tests/harness.mjs                   # everything: unit tests, corpora, libc, linker, self-hosting, stb_image,
                                         # c-testsuite, diagnostics, debug checks, packs, feature suite, sizes
node tests/features/feature_tests.mjs    # the feature suite only; add a filter, e.g. "c23" or "pp_"
```

Changes to the C frontend that should not change its output are checked with
`node scripts/check_c_identical.mjs`. Run it with `--save` on a known-good build first: it compiles
every C program the tests use, libc, `stb_image.h` and a copy of the compiler's own sources, with and
without `-g`, and records a hash of each output and of the messages. Run it again after the change: it
lists every output that differs, and checks that `wasmicc++` compiles every C file to the same bytes as
`wasmicc`.

The harness needs `zig`, `wasm-tools` and Node on the path, and runs the c-testsuite cases only
if `tests/fixtures/c-testsuite` has been cloned from
[c-testsuite](https://github.com/c-testsuite/c-testsuite). The scripts find the compiler in
`build/<platform>/<arch>/release/`; set `WASMICC_BIN_DIR` to use another folder.

Browser tests need Playwright: `npm ci` and `npx playwright install chromium` in
`tests/platform/browser_deps/`. Then:

```sh
node tests/platform/platform_tests.mjs    # Rust bindings (needs cargo), the docs site and the playground under a sub-path in Chromium
node tests/platform/browser_tests.mjs     # embed API in Chromium
node tests/platform/gpu_tests.mjs         # GPU and WebGPU; needs a real GPU and Chrome (not run in CI)
node tests/platform/webgpu_tests.mjs
node tests/compiler/sanitizer_tests.mjs   # GCC or Clang ASan + UBSan build, run over every test program (set CC)
node tests/platform/npm_tests.mjs         # builds the npm package, installs it in a fresh project, uses it from Node and Chromium
```

CI (`.github/workflows/ci.yml`) runs on Windows (zig cc), Linux (GCC) and macOS on Apple silicon
(Apple Clang). Each job builds with warnings as errors, then runs the guardrails, the packs, the
harness, the platform and browser tests, the npm package test, and a CMake build. A separate Linux job runs the
sanitizer check. CI does not run the GPU tests.

Rules for contributions:

- The compiler and runtime: plain C99, no third-party code, no warnings with `-Wall -Wextra`.
- The site and the playground may ship third-party files only as committed copies with their
  licenses next to them (CodeMirror, the fonts), never loaded from other sites.
- No `<stdio.h>` or OS calls in `core/` or `lang/`.
- No C++ concepts in `core/` or `lang/c/`; the C-only build must contain no C++ code.
- The only spellings of the name are `wasmicc` and `WASMICC`.
- The C compiler compiles itself, and that build must give byte-identical output.

To add a feature check, add an entry to the matching `tests/features/corpus/feature_corpus_*.mjs` file with a
status. When something starts working, change its status from `limitation` to `supported` and
update this file in the same change.

---

## 15. Known limitations

- The C compiler does not check everything the standard asks for. Assigning to a `const`, a pointer
  assigned to an `int`, too many arguments in a call, and even calling an `int` compile without a message.
- `goto` into a nested block or loop compiles without a message, and the program does not load. This holds for C++ too.
- C++: no exceptions, RTTI, multiple or virtual inheritance, or C++20; see [section 5](#5-c-support).
- Only the first dimension of a VLA may be a runtime value.
- No `_Complex`, inline `asm`, `setjmp`/`longjmp` or threads.
- In C, a function that returns a function pointer needs a `typedef` for it, and `(**f)()` is refused.
- `#ifdef __has_include` is false, though `#if __has_include(...)` works.
- A local variable cannot be aligned to more than 16 bytes. There is no message.
- `fopen` with `"r+"` makes a missing file instead of failing.
- C++: a `std::tuple` of more than about 200 elements does not compile.
- More than about 1,000 nested blocks or parentheses stop the compiler.
- `-w`, `-Werror` and `-pedantic` have no effect.
- `math.h` transcendental functions: about 12 significant digits.
- Hello world programs are larger than they should be (about 6–18 KB).
- Large files compile slowly (`stb_image.h`: about a fifth of a second).
- Browser testing has covered Chromium and Edge only.
- The runner is a Node/Bun script, not a native binary.
