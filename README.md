# wasmicc

wasmicc is a C and C++ compiler that turns source code into WebAssembly. It is small enough to run
inside a web page, so programs can be compiled and run in a browser tab with nothing installed
and no server involved. The same compiler also runs as a normal command-line program.

There are two builds:

- `wasmicc` compiles C (C99, C11 and C17, and some of C23).
- `wasmicc++` also compiles C++17, with its standard library. Exceptions, RTTI, multiple and
  virtual inheritance, and C++20 are not supported.

## What it does

- Reads C or C++ source and writes a `.wasm` file directly. There is no LLVM, Clang or Emscripten inside.
- Includes a small C library (stdio, stdlib, string, math and most other standard headers), a C++
  standard library, a linker, and headers for graphics, input, audio, time, storage and calling JavaScript.
- Runs in a browser through a small JavaScript wrapper, or on the command line. Both give the same
  output for the same input.

## How it is built

- The compiler is written in plain C99 with no third-party code. The compiler core does no file or
  OS calls; files reach it through a loader supplied by the host, which is how one codebase works
  in both the browser and the terminal.
- [xmake](https://xmake.io) is the build system (`xmake.lua`). `CMakeLists.txt` is generated from it
  by `scripts/gen_cmakelists.mjs` for people who prefer CMake.
- [Zig](https://ziglang.org)'s `zig cc` (Clang) builds the native and WebAssembly versions of the
  compiler and is the reference compiler the tests compare against.
- [Node.js](https://nodejs.org) runs the build scripts, the browser-side JavaScript and the tests.
  `wasm-tools` validates output; `wasm-opt` (Binaryen) shrinks the browser build when present.

## Trying it

See [docs.md](docs.md) for an overview, the API reference with examples, and the limitations.

Quick start, with xmake, Zig and Node installed:

```sh
xmake f -m release --toolchain=zigcc
xmake
node scripts/build_packs.mjs
```

Then compile and run a program:

```sh
build/windows/x64/release/wasmicc hello.c -o hello.wasm
node platform/host_abi/wasmicc_run.mjs hello.wasm
```

(The output folder is `build/<platform>/<arch>/release`.)

To try the docs site and the in-browser playground: `node scripts/serve_site.mjs --build`,
then open `http://127.0.0.1:8080/wasmicc/`.

## Tests

```sh
node tests/harness.mjs                    # the main suite; needs Zig and wasm-tools
node tests/features/feature_tests.mjs     # the feature programs only; add a filter, such as "c23"
node tests/platform/platform_tests.mjs    # the docs and the playground in Chromium
```

The last one needs Playwright: run `npm ci` and `npx playwright install chromium` in
`tests/platform/browser_deps/`. The c-testsuite cases run only if
[c-testsuite](https://github.com/c-testsuite/c-testsuite) is cloned into `tests/fixtures/c-testsuite`.

## License

MIT. See [LICENSE](LICENSE). `tests/fixtures/stb_image.h` is by Sean Barrett and keeps its own license (public domain or MIT).
