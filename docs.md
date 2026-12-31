# wasmicc documentation

- [1. Overview](#1-overview)
- [2. API reference](#2-api-reference)
- [3. Limitations](#3-limitations)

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
  containers and streams. [What it leaves out](#c-features-that-wasmicc-does-not-support-1).

Both turn source code directly into WebAssembly. No LLVM, Clang, Emscripten or server is involved.
Both are written in plain C99 with no third-party code, and the C compiler can compile itself.

The same compiler runs inside a web page as a `.wasm` file, and on the command line as a native
program. Given the same files and flags, both produce the same bytes.

### What makes it different

<!-- features -->
- **No dialect.** The language is standard C and C++, not a teaching version of them.
- **Checked against Clang.** The tests compile each program with wasmicc and with Clang and
  compare the output.
- **GCC and Clang flags.** Accepts the flags that build scripts commonly pass.
- **Small.** A page downloads about 140 KB for C, or 455 KB for C++, libraries included. Programs
  contain only the code they use.
- **Errors written for people.** Messages point at the file, line and column, and suggest a fix
  where there is a likely one.
- **Safety checks when you ask.** With `-g`, the program stops on null pointer use, out-of-bounds
  access to arrays of known size, stack overflow and use of a dead stack variable.
- **Runs offline.** The playground can be saved for use without a network. Nothing you write
  leaves your machine.

### How it works

<!-- pipeline -->
```
source files -> preprocessor -> C or C++ frontend -> lowering -> WebAssembly writer -> linker -> program.wasm -> host: browser or runner
```

The compiler never touches the disk or the network. The host gives it the source files and takes the
finished program. The program in turn reaches the screen, the keyboard and the clock through a small
JavaScript file, `wasmicc_host.mjs`.

### Try it

The playground is a small IDE that runs in the browser. Write C or C++, press Ctrl+Enter, and it
compiles and runs in the tab. To put the compiler in a page of your own, start with
[Compile and run](#compile-and-run).

<!-- site-html: <a class="btn" href="playground/">Open the playground</a> -->

---

## 2. API reference

How to compile and run programs from a web page, what a program can include, and the command line.

### Get the files

wasmicc is not on npm yet, so build it from the source. You need [xmake](https://xmake.io),
[Zig](https://ziglang.org) and [Node.js](https://nodejs.org).

```sh
xmake f -m release --toolchain=zigcc
xmake
node scripts/build_packs.mjs
node scripts/build_npm.mjs
```

The last command writes `build/npm/package/dist/`. Copy that folder into your site. The examples below
call it `wasmicc/`.

<!-- rows -->
| File | What it is |
| --- | --- |
| `wasmicc.wasm` | The C compiler. |
| `wasmicc++.wasm` | The C and C++ compiler. |
| `packs/` | The headers and libraries that programs use. |
| `wasmicc_embed.mjs` | Loads the compiler and compiles programs. |
| `wasmicc_host.mjs` | Runs compiled programs. |
| `wasmicc_gpu.mjs`, `wasmicc_webgpu.mjs` | Run programs that use the GPU. |
| `wasmicc_run.mjs` | Runs a compiled program with Node on the command line. |

Any static web server will do. No special headers and no backend are needed. Keep all files from the
same build: the compiler refuses packs that do not belong to it.

In a project that installs the package, import `wasmicc`, `wasmicc/host`, `wasmicc/gpu` and
`wasmicc/webgpu` instead of the file names.

### Compile and run

```html
<script type="module">
  import { wasmiccCreateCompiler } from "./wasmicc/wasmicc_embed.mjs";
  import { wasmiccCreateHost, runMain } from "./wasmicc/wasmicc_host.mjs";

  // Load the compiler. One compiler can be used many times.
  const cc = await wasmiccCreateCompiler({ useWorker: true });

  // Compile: files go in by name, and args are the command line.
  const res = await cc.compile({
    files: { "/main.c": '#include <stdio.h>\nint main(void) { puts("hi"); return 0; }\n' },
    args: ["/main.c", "-o", "/out.wasm"],
  });
  if (!res.ok) throw new Error(res.stderr);

  // Run: the host gives the program its output, input, clock and canvas.
  const host = wasmiccCreateHost({ onStdout: (text) => console.log(text) });
  const { instance } = await WebAssembly.instantiate(res.wasm, host.importObject);
  host.bindMemory(instance.exports.memory);
  const status = runMain(instance);
  console.log("exit status", status);
</script>
```

The same for C++ takes one option, `language: "c++"`:

```html
<script type="module">
  import { wasmiccCreateCompiler } from "./wasmicc/wasmicc_embed.mjs";
  import { wasmiccCreateHost, runMain } from "./wasmicc/wasmicc_host.mjs";

  const cc = await wasmiccCreateCompiler({ language: "c++", useWorker: true });
  const res = await cc.compile({
    files: {
      "/main.cpp": '#include <iostream>\n#include "twice.h"\nint main() { std::cout << twice(21) << "\\n"; }\n',
      "/twice.cpp": '#include "twice.h"\nint twice(int n) { return n * 2; }\n',
      "/twice.h": "int twice(int n);\n",
    },
    args: ["/main.cpp", "/twice.cpp", "-o", "/out.wasm"],
  });
  if (!res.ok) throw new Error(res.stderr);

  const host = wasmiccCreateHost({ onStdout: (text) => console.log(text) });
  const { instance } = await WebAssembly.instantiate(res.wasm, host.importObject);
  host.bindMemory(instance.exports.memory);
  runMain(instance);
</script>
```

### Draw a frame

An animated program sets a frame function and returns from `main`. The page then calls that function once
for every frame of the display.

```c
/* main.c: a ball that the arrow keys move. */
#include <wasm_gfx.h>
#include <wasm_input.h>
#include <wasm_sys.h>

static int x = 160;

static void frame(double ms) {
    (void)ms; /* the time since the start, in milliseconds */
    if (input_key_down(WASM_KEY_LEFT)) x -= 3;
    if (input_key_down(WASM_KEY_RIGHT)) x += 3;
    gfx_clear(wasm_rgba(20, 20, 30, 255));
    gfx_fill_circle(x, 120, 16, wasm_rgba(255, 200, 0, 255));
}

int main(void) {
    gfx_init(320, 240);
    sys_on_frame(frame);
    return 0;
}
```

```html
<canvas id="screen" width="320" height="240" tabindex="0"></canvas>
<script type="module">
  import { wasmiccCreateCompiler } from "./wasmicc/wasmicc_embed.mjs";
  import { wasmiccCreateHost, runMain, startFrameLoop, wasmiccAttachInput, wasmiccCreateAudio } from "./wasmicc/wasmicc_host.mjs";

  const cc = await wasmiccCreateCompiler({ useWorker: true });
  const source = await (await fetch("./main.c")).text();
  const res = await cc.compile({ files: { "/main.c": source }, args: ["/main.c", "-o", "/out.wasm"] });
  if (!res.ok) throw new Error(res.stderr);

  const canvas = document.getElementById("screen");
  const host = wasmiccCreateHost({ canvas, audio: wasmiccCreateAudio() });
  const { instance } = await WebAssembly.instantiate(res.wasm, host.importObject);
  host.bindMemory(instance.exports.memory);

  wasmiccAttachInput(canvas, host);           // keys, pointer and gamepads; click the canvas first
  runMain(instance, host);                    // main sets the frame function
  const loop = startFrameLoop(instance, host); // calls it once per frame
  // loop.stop() ends the program.
</script>
```

### wasmicc_embed.mjs

Loads the compiler and compiles programs. It works in browsers and in Node.

#### wasmiccCreateCompiler(options)

Loads a compiler with its headers and libraries, and returns a promise of a compiler object. Every option
can be left out.

<!-- api -->
| Option | Meaning |
| --- | --- |
| `language` | `"c"` (the default) or `"c++"`. The C++ compiler compiles C files too, but is a larger download. |
| `useWorker` | `true` compiles in a Web Worker, so that the page does not freeze. |
| `wasmUrl`, `wasmBytes` | Where the compiler is, or its bytes. Needed only if it is not next to `wasmicc_embed.mjs`. |
| `manifestUrl`, `manifest` | Where `packs/manifest.json` is, or its contents. If you set `wasmUrl` or `wasmBytes`, set one of these as well, or there are no headers and libraries. |
| `baseUrl` | The folder that holds `packs/`, if it is not where the manifest is. |
| `packs` | Packs that you have loaded already, by name. |
| `loadBase` | `false` skips the C library and the environment headers. |
| `autoLoadPacks` | `false` stops the loading of the power pack when a source includes a SIMD or GPU header. |
| `fetchImpl` | A function to use instead of `fetch`. |

#### The compiler object

<!-- api -->
| Member | Meaning |
| --- | --- |
| `compile({ files, args })` | Compiles and returns a promise of a result. `files` maps names to text or bytes. `args` is the [command line](#command-line) without the program name: list every source file, and the output with `-o`. |
| `loadPack(name)` | Loads a pack now, such as `"power"` for the SIMD and GPU headers. |
| `hasPack(name)` | Whether a pack is loaded. |
| `terminate()` | Ends the worker. The compiler cannot be used after this. |

#### The result of compile

<!-- api -->
| Field | Meaning |
| --- | --- |
| `ok` | `true` if there were no errors. |
| `rc` | The exit status of the compiler: 0 if there were no errors. |
| `wasm` | The output, as a `Uint8Array`: a program, an object file with `-c`, or text with `-E`. |
| `stderr` | All messages as text, as on the command line. |
| `diags` | The messages as a list, for an editor to show. |

A missing `;` gives this entry in `diags`:

```js
{
  severity: "error",         // or "warning" or "note"
  file: "/main.c",
  line: 4,
  col: 15,
  length: 1,                 // how many characters to underline
  message: "expected ';' after expression",
  fix: "insert ';'",         // a suggestion, if there is one
}
```

Mistakes in the program never throw; they are in the result. `compile` rejects with an `Error` only when the
compiler itself fails, for example when a program is nested too deeply. The compiler still works after that.

#### exportStandaloneHtml(options)

Returns the text of one HTML page that holds a compiled program and runs when opened from disk.

```js
import { exportStandaloneHtml } from "./wasmicc/wasmicc_embed.mjs";

const page = exportStandaloneHtml({ title: "My program", wasmBytes: res.wasm, stdin: "42\n" });
```

`title` is the heading, `wasmBytes` the program, `stdin` its input, and `entry` the function to call if it is not
`main`. The page shows the output and `wasm_gfx.h` drawing, with frames. It has no keyboard, pointer or sound, saves no
data, and cannot run programs that use the GPU or `wasm_js.h`.

### wasmicc_host.mjs

Runs compiled programs. It works in browsers, in Web Workers and in Node.

#### wasmiccCreateHost(options)

Makes the functions that a program imports. Every option can be left out.

<!-- api -->
| Option | Meaning |
| --- | --- |
| `onStdout(text)`, `onStderr(text)` | Called with what the program prints. `stdout` arrives a line at a time. |
| `stdin` | The input of the program: a string, bytes, or a function `(maxBytes)` that returns the next string or bytes, and `null` at the end. The program waits while the function runs, so it cannot be `async`. |
| `canvas` | A canvas or `OffscreenCanvas` for `wasm_gfx.h`. |
| `audio` | A player for `wasm_audio.h`, made with [`wasmiccCreateAudio`](#wasmicccreateaudiooptions). Without one, the program runs the same but is not heard. |
| `onResize(width, height)` | Called when the program sets the size of its picture. |
| `jsImports` | The JavaScript functions that the program calls through [`wasm_js.h`](#wasm_jsh). |
| `kvStore` | An object with `get(key)`, `set(key, bytes)` and `del(key)` that keeps the saved data of `wasm_sys.h`. `get` returns a `Uint8Array` or `null`. The default is `localStorage`, or memory where that does not exist. |
| `onHostError(message)` | Called when the program passes a bad pointer or size. The program itself gets an error value. |

#### The host object

<!-- api -->
| Member | Meaning |
| --- | --- |
| `importObject` | The second argument of `WebAssembly.instantiate`. |
| `bindMemory(memory)` | Gives the host the memory of the program. Call it before `runMain`. |
| `pushEvent(type, a, b)` | Sends an input event to the program. The types are those of [`wasm_input.h`](#wasm_inputh). `wasmiccAttachInput` does this for you. |
| `setGamepads(pads)` | Sets the state of the gamepads: a list with `{ buttons, axes }` for each, or `null` for none. `buttons` is a number made of the `WASM_GP_*` values. `wasmiccAttachInput` does this for you. |
| `getFramebuffer()` | The picture as `{ width, height, data }`, with four bytes per pixel. It works without a canvas. Text is not in it. |
| `getAudioStats()` | `{ rate, channels, queuedFrames }` for `wasm_audio.h`. `queuedFrames` is the sound that still waits to be played. |

#### runMain(instance, host)

Calls `main` and returns the exit status, also when the program calls `exit`. After `main` it runs the `atexit`
functions and prints what is left in `stdout`. For a program that draws frames, pass `host` too: the program then stays
alive until the frame loop ends. If the program crashes, `runMain` throws a `WebAssembly.RuntimeError`.

#### startFrameLoop(instance, host, options)

Calls the frame function that the program set with `sys_on_frame`, once per frame. It returns `{ stop, done }`.

<!-- api -->
| Name | Meaning |
| --- | --- |
| `stop()` | Ends the program after the current frame. |
| `done` | A promise of how the program ended: `{ status }`, `{ status, stopped: true }` after `stop()`, or `{ status: -1, error }` after a crash. |
| `options.beforeFrame`, `options.afterFrame` | Functions to call around each frame. |
| `options.requestFrame` | A function to use instead of `requestAnimationFrame`. |

#### wasmiccAttachInput(element, host, options)

Sends the keys and the pointer on an element, usually the canvas, and the gamepads to `wasm_input.h`. It returns a
function that stops this. The element gets keys only while it has the focus, so give it a `tabindex`. If the canvas
belongs to a worker, `options.size` must be a function that returns its `[width, height]`, and `host` can be an object of
your own with `pushEvent` and `setGamepads` that posts to the worker.

#### wasmiccCreateAudio(options)

Makes a player for [`wasm_audio.h`](#wasm_audioh). It works only on a page, not in a worker. Give it to
`wasmiccCreateHost` as `audio`. A browser stays silent until the user clicks the page or presses a key; the sound waits
and starts then.

<!-- api -->
| Member | Meaning |
| --- | --- |
| `close()` | Stops the sound at once. Call it when you stop a program. The sound of a program that ends by itself plays to its end. |
| `open(rate, channels)`, `submit(samples)`, `played()` | Called by the host. For a program in a worker, call `open` and `submit` with what the worker posts, as in [Run in a worker](#run-in-a-worker). |
| `options.onPlayed(frames)` | Called while sound plays, with the number of frames played so far. A worker needs it for `audio_queued_frames`. |

#### trapCalls(error)

Returns the names of the functions that were running when the program crashed, the innermost first. The program must be
compiled with `-g`.

```js
import { runMain, trapCalls } from "./wasmicc/wasmicc_host.mjs";

try {
  runMain(instance);
} catch (error) {
  console.log(error.message, "in", trapCalls(error).join(", called by "));
}
```

`trapFrames(error)` returns the same functions as `{ index, name }`.

#### validateModuleImports(module, options)

Throws an `Error` that names the first library a program needs and your host does not have. Set `options.allowJs` if you
give `jsImports`, and `options.extensions` to the GPU groups you offer, such as `["wasmicc_gpu"]`.

#### createJsMemoryHelpers(memory, alloc, free)

Reads and writes strings and bytes in the memory of a program, for use with [`wasm_js.h`](#wasm_jsh). `alloc` and `free`
are functions of the program, and are needed only for writing.

<!-- api -->
| Member | Meaning |
| --- | --- |
| `readUtf8(ptr, len)` | The text at `ptr`. |
| `readBytes(ptr, len)` | A copy of the bytes at `ptr`. |
| `writeUtf8(text)`, `writeBytes(bytes)` | Copies into new memory of the program and returns `{ ptr, len }`. |
| `free(ptr)` | Frees memory that `writeUtf8` or `writeBytes` made. |

### Run in a worker

A program that never ends freezes the page. In a Web Worker it does not, and the page can stop it. This page runs the
`main.c` of [Draw a frame](#draw-a-frame) in a worker:

```html
<canvas id="screen" width="320" height="240" tabindex="0"></canvas>
<button id="stop">Stop</button>
<script type="module">
  import { wasmiccCreateCompiler } from "./wasmicc/wasmicc_embed.mjs";
  import { wasmiccAttachInput, wasmiccCreateAudio } from "./wasmicc/wasmicc_host.mjs";

  const cc = await wasmiccCreateCompiler({ useWorker: true });
  const source = await (await fetch("./main.c")).text();
  const res = await cc.compile({ files: { "/main.c": source }, args: ["/main.c", "-o", "/out.wasm"] });
  if (!res.ok) throw new Error(res.stderr);

  const canvas = document.getElementById("screen");
  const worker = new Worker("./worker.mjs", { type: "module" });
  const audio = wasmiccCreateAudio({ onPlayed: (played) => worker.postMessage({ played }) });
  let size = [canvas.width, canvas.height];
  worker.onmessage = ({ data }) => {
    if (data.size) size = data.size;
    if (data.audio) audio[data.audio](...data.args); // only a page can play sound
    if (data.text) console.log(data.text);
  };

  const screen = canvas.transferControlToOffscreen();
  worker.postMessage({ wasm: res.wasm, screen }, [screen]);
  const input = {
    pushEvent: (...event) => worker.postMessage({ event }),
    setGamepads: (gamepads) => worker.postMessage({ gamepads }),
  };
  wasmiccAttachInput(canvas, input, { size: () => size });
  document.getElementById("stop").onclick = () => { worker.terminate(); audio.close(); };
</script>
```

```js
// worker.mjs
import { wasmiccCreateHost, runMain, startFrameLoop } from "./wasmicc/wasmicc_host.mjs";

let host, played = 0;
onmessage = async ({ data }) => {
  if (data.event) return host?.pushEvent(...data.event);
  if (data.gamepads) return host?.setGamepads(data.gamepads);
  if (data.played !== undefined) return void (played = data.played);
  host = wasmiccCreateHost({
    canvas: data.screen,
    audio: {
      open: (...args) => postMessage({ audio: "open", args }),
      submit: (...args) => postMessage({ audio: "submit", args }),
      played: () => played,
    },
    onStdout: (text) => postMessage({ text }),
    onResize: (width, height) => postMessage({ size: [width, height] }),
  });
  const { instance } = await WebAssembly.instantiate(data.wasm, host.importObject);
  host.bindMemory(instance.exports.memory);
  runMain(instance, host);
  await startFrameLoop(instance, host).done;
  postMessage({ text: "the program ended" });
};
```

There is no `localStorage` in a worker, so data saved with `wasm_sys.h` is lost when the program ends, unless you
give a `kvStore`.

### wasmicc.h

Connects a program to functions outside it. Clang understands the same two macros.

<!-- api -->
| Macro | Meaning |
| --- | --- |
| `WASMICC_IMPORT(module, name)` | The function declared after it comes from the host. |
| `WASMICC_EXPORT(name)` | The function defined after it can be called from JavaScript, as `instance.exports.name`. |

```c
#include <wasmicc.h>

WASMICC_IMPORT("env", "log_number") void log_number(int n);

WASMICC_EXPORT("add") int add(int a, int b) {
    log_number(a + b);
    return a + b;
}
```

```js
host.importObject.env.log_number = (n) => console.log(n);
const { instance } = await WebAssembly.instantiate(res.wasm, host.importObject);
instance.exports.add(2, 3);
```

Numbers pass as they are. A pointer arrives as a number, the position in `instance.exports.memory`. `long long` arrives
as a `BigInt`. A program without `main` links as long as it exports something.

### wasm_gfx.h

Draws on a canvas. The picture is 320 by 240 pixels until `gfx_init` changes it. Positions are in pixels from the top left
corner. A colour is `0xRRGGBBAA`, and `wasm_rgba` makes one. Functions that return an `int` give 0, or -1 for an error.

<!-- api -->
| Function | Meaning |
| --- | --- |
| `int gfx_init(int width, int height)` | Sets the size of the picture, at most 4096 by 4096, and clears it. |
| `int gfx_width(void)`, `int gfx_height(void)` | The size of the picture. |
| `void gfx_clear(uint32_t rgba)` | Fills the picture with one colour. |
| `void gfx_fill_rect(int x, int y, int width, int height, uint32_t rgba)` | Draws a filled rectangle. |
| `void gfx_stroke_rect(int x, int y, int width, int height, uint32_t rgba, int line_width)` | Draws the outline of a rectangle. |
| `void gfx_draw_line(int x0, int y0, int x1, int y1, uint32_t rgba, int line_width)` | Draws a line. |
| `void gfx_fill_circle(int cx, int cy, int radius, uint32_t rgba)` | Draws a filled circle around `cx`, `cy`. |
| `int gfx_draw_text(const char *text, int len, int x, int y, int size, uint32_t rgba)` | Draws `len` bytes of text in a fixed-width font. `y` is the line that the letters stand on. The smallest size is 8. |
| `int gfx_present(const uint32_t *fb, int width, int height)` | Shows a whole picture from an array of `width * height` pixels, the first row first. |
| `uint32_t wasm_rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a)` | A colour for the drawing functions. |
| `uint32_t wasm_rgba_le(uint8_t r, uint8_t g, uint8_t b, uint8_t a)` | A pixel for `gfx_present`, which has its bytes in another order. |

To set every pixel yourself, fill an array and present it:

```c
#include <wasm_gfx.h>

#define W 256
#define H 256

static uint32_t pixels[W * H];

int main(void) {
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            pixels[y * W + x] = wasm_rgba_le((uint8_t)x, (uint8_t)y, 128, 255);
    return gfx_present(pixels, W, H);
}
```

### wasm_input.h

Reads the keyboard, the pointer and gamepads. Input arrives between frames, so read it in the frame function. The page must
call `wasmiccAttachInput`.

<!-- api -->
| Function | Meaning |
| --- | --- |
| `int input_key_down(int code)` | 1 while a key is held down. |
| `int input_key_pressed(int code)` | 1 once for each time a key goes down. |
| `int input_pointer_x(void)`, `int input_pointer_y(void)` | The position of the pointer, in pixels of the picture. |
| `int input_pointer_buttons(void)` | The buttons held down: `WASM_MOUSE_LEFT`, `WASM_MOUSE_RIGHT` and `WASM_MOUSE_MIDDLE`, added together. |
| `int input_poll_events(wasm_input_event *out_events, int max_events)` | Takes the oldest waiting events, at most `max_events`, and returns how many. The host keeps up to 1024. |
| `int input_gamepad_buttons(int pad)` | The buttons held down on a gamepad, added together. The first gamepad is 0. A gamepad that is not there gives 0. |
| `float input_gamepad_axis(int pad, int axis)` | The position of a stick, from -1 (left or up) to 1 (right or down): `WASM_GP_AXIS_LX`, `WASM_GP_AXIS_LY`, `WASM_GP_AXIS_RX` or `WASM_GP_AXIS_RY`. A stick at rest is seldom exactly 0, so ignore small values. |

The keys are `WASM_KEY_A` to `WASM_KEY_Z`, `WASM_KEY_0` to `WASM_KEY_9`, `WASM_KEY_LEFT`, `WASM_KEY_RIGHT`, `WASM_KEY_UP`,
`WASM_KEY_DOWN`, `WASM_KEY_SPACE`, `WASM_KEY_ENTER` and `WASM_KEY_ESC`. Other keys have the number that browsers give as
`keyCode`.

The gamepad buttons are `WASM_GP_A`, `WASM_GP_B`, `WASM_GP_X`, `WASM_GP_Y`, `WASM_GP_UP`, `WASM_GP_DOWN`, `WASM_GP_LEFT`,
`WASM_GP_RIGHT`, `WASM_GP_LB` and `WASM_GP_RB` (the shoulder buttons), `WASM_GP_LT` and `WASM_GP_RT` (the triggers),
`WASM_GP_LSTICK` and `WASM_GP_RSTICK` (pressing a stick), `WASM_GP_BACK`, `WASM_GP_START` and `WASM_GP_GUIDE`. They follow the
layout that browsers call standard; an unusual gamepad may number them differently. Browsers show a gamepad only after
one of its buttons is pressed.

Each `wasm_input_event` has a `type`, a `code` and a `value`:

<!-- api -->
| Type | Meaning |
| --- | --- |
| `WASM_EVT_KEY_DOWN`, `WASM_EVT_KEY_UP` | `code` is the key. A key that is held down repeats. |
| `WASM_EVT_POINTER_MOVE` | `code` is x and `value` is y. |
| `WASM_EVT_POINTER_DOWN`, `WASM_EVT_POINTER_UP` | `code` is the button: 0 left, 1 right, 2 middle. |

```c
#include <stdio.h>
#include <wasm_input.h>
#include <wasm_sys.h>

static void frame(double ms) {
    wasm_input_event events[16];
    int n = input_poll_events(events, 16);
    (void)ms;
    for (int i = 0; i < n; i++)
        if (events[i].type == WASM_EVT_POINTER_DOWN)
            printf("button %d at %d, %d\n", events[i].code, input_pointer_x(), input_pointer_y());
}

int main(void) {
    sys_on_frame(frame);
    return 0;
}
```

### wasm_sys.h

Time, random numbers, frames and saved data.

<!-- api -->
| Function | Meaning |
| --- | --- |
| `void sys_on_frame(void (*fn)(double))` | Calls `fn` once per frame after `main` returns, with the milliseconds since the start. `NULL` ends the program. |
| `double sys_monotonic_ms(void)` | Milliseconds since the start. Use it to measure time. |
| `double sys_wall_time_ms(void)`, `int64_t sys_wall_time_sec(void)` | The time since 1 January 1970, in milliseconds or seconds. |
| `int sys_random(void *out, int size)` | Fills `size` bytes, at most 65536, with random bytes. Returns 0, or -1 for an error. |
| `int sys_kv_set(const char *key, int key_len, const void *val, int val_len)` | Saves up to 65536 bytes under a key. Returns 0, or -1 for an error. |
| `int sys_kv_get(const char *key, int key_len, void *val_out, int val_cap)` | Copies at most `val_cap` saved bytes to `val_out`. Returns the full length, or -1 if the key does not exist. |
| `int sys_kv_delete(const char *key, int key_len)` | Removes a key. |
| `int sys_abi_version(void)` | The version of the host, now 1. |

Saved data stays between runs. A page keeps it in `localStorage` as text, so save text and not raw bytes. The command-line
runner keeps it in a file.

```c
#include <stdio.h>
#include <stdlib.h>
#include <wasm_sys.h>

int main(void) {
    char text[16] = "0";
    int n = sys_kv_get("runs", 4, text, sizeof text - 1);
    if (n > 0) text[n < 15 ? n : 15] = '\0';

    int runs = atoi(text) + 1;
    printf("run number %d\n", runs);

    n = snprintf(text, sizeof text, "%d", runs);
    return sys_kv_set("runs", 4, text, n);
}
```

### wasm_js.h

Calls JavaScript from C and C from JavaScript, with strings.

<!-- api -->
| Macro or function | Meaning |
| --- | --- |
| `WASM_JS_IMPORT(type, name, (parameters))` | Declares a function that the page gives in `jsImports`. |
| `WASM_JS_EXPORT(name)` | The function defined after it can be called from JavaScript. |
| `size_t wasm_js_str_len(const char *s)` | The length of a string, or 0 for `NULL`. |

```c
/* main.c */
#include <stdlib.h>
#include <wasm_js.h>

WASM_JS_IMPORT(void, show, (const char *text, int len));

WASM_JS_EXPORT(js_alloc) void *js_alloc(int size) { return malloc((size_t)size); }
WASM_JS_EXPORT(js_free) void js_free(void *p) { free(p); }

/* Turns lower-case letters into capitals and shows the result. */
WASM_JS_EXPORT(shout) void shout(char *text, int len) {
    for (int i = 0; i < len; i++)
        if (text[i] >= 'a' && text[i] <= 'z') text[i] -= 'a' - 'A';
    show(text, len);
}

int main(void) {
    const char *hello = "hello from C";
    show(hello, (int)wasm_js_str_len(hello));
    return 0;
}
```

```html
<script type="module">
  import { wasmiccCreateCompiler } from "./wasmicc/wasmicc_embed.mjs";
  import { wasmiccCreateHost, runMain, createJsMemoryHelpers } from "./wasmicc/wasmicc_host.mjs";

  const cc = await wasmiccCreateCompiler({ useWorker: true });
  const source = await (await fetch("./main.c")).text();
  const res = await cc.compile({ files: { "/main.c": source }, args: ["/main.c", "-o", "/out.wasm"] });
  if (!res.ok) throw new Error(res.stderr);

  let strings;
  const host = wasmiccCreateHost({
    jsImports: { show: (ptr, len) => console.log(strings.readUtf8(ptr, len)) },
  });
  const { instance } = await WebAssembly.instantiate(res.wasm, host.importObject);
  const { memory, js_alloc, js_free, shout } = instance.exports;
  host.bindMemory(memory);
  strings = createJsMemoryHelpers(memory, js_alloc, js_free);

  runMain(instance);                       // hello from C
  const text = strings.writeUtf8("hello from JavaScript");
  shout(text.ptr, text.len);               // HELLO FROM JAVASCRIPT
  strings.free(text.ptr);
</script>
```

The command-line runner has no page, so it refuses these programs.

### wasm_mem.h

Shows how the memory of a program is laid out, and gives out memory in bulk.

<!-- api -->
| Function | Meaning |
| --- | --- |
| `uint32_t wasm_mem_pages(void)` | The size of memory, in pages of `WASM_PAGE_SIZE` (65536) bytes. |
| `int32_t wasm_mem_grow(uint32_t delta)` | Adds pages. Returns the old number of pages, or -1. `malloc` does this by itself. |
| `uintptr_t wasm_mem_stack_low(void)`, `uintptr_t wasm_mem_stack_high(void)` | The ends of the stack. It starts at the high end and grows down to 0. |
| `uintptr_t wasm_mem_data_end(void)` | The end of the global variables. |
| `uintptr_t wasm_mem_heap_base(void)` | Where the memory of `malloc` starts. |
| `void wasm_mem_arena_init(wasm_mem_arena *a, void *buf, size_t cap)` | Makes an arena: a block of `cap` bytes to hand out in pieces. |
| `void *wasm_mem_arena_alloc(wasm_mem_arena *a, size_t size, size_t align)` | The next piece, or `NULL` if the arena is full. `align` is a power of two. |
| `void wasm_mem_arena_reset(wasm_mem_arena *a)` | Takes all pieces back at once. |

```c
#include <stdio.h>
#include <wasm_mem.h>

static unsigned char block[1024];

int main(void) {
    wasm_mem_arena arena;
    wasm_mem_arena_init(&arena, block, sizeof block);
    int *squares = wasm_mem_arena_alloc(&arena, 10 * sizeof(int), _Alignof(int));
    for (int i = 0; i < 10; i++) squares[i] = i * i;
    printf("%d, %zu bytes used\n", squares[9], arena.offset);
    return 0;
}
```

### wasm_audio.h

Plays sound, given as `float` samples from -1 to 1. Hand over a little more in every frame, so that some is always
waiting. If none is, there is a gap.

```c
/* main.c: a tone of 440 Hz. */
#include <math.h>
#include <wasm_audio.h>
#include <wasm_sys.h>

static float block[441];
static double phase;

static void frame(double ms) {
    (void)ms;
    while (audio_queued_frames() < 4410) { /* keep a tenth of a second waiting */
        for (int i = 0; i < 441; i++) {
            block[i] = 0.2f * (float)sin(phase);
            phase += 2 * 3.14159265 * 440 / 44100;
        }
        if (audio_submit_pcm(block, 441) <= 0) return;
    }
}

int main(void) {
    audio_init(44100, 1, 0);
    sys_on_frame(frame);
    return 0;
}
```

The page gives the host a player:

```html
<button id="play">Play</button>
<script type="module">
  import { wasmiccCreateCompiler } from "./wasmicc/wasmicc_embed.mjs";
  import { wasmiccCreateHost, runMain, startFrameLoop, wasmiccCreateAudio } from "./wasmicc/wasmicc_host.mjs";

  const cc = await wasmiccCreateCompiler({ useWorker: true });
  const source = await (await fetch("./main.c")).text();
  const res = await cc.compile({ files: { "/main.c": source }, args: ["/main.c", "-o", "/out.wasm"] });
  if (!res.ok) throw new Error(res.stderr);

  document.getElementById("play").onclick = async () => {
    const audio = wasmiccCreateAudio();
    const host = wasmiccCreateHost({ audio });
    const { instance } = await WebAssembly.instantiate(res.wasm, host.importObject);
    host.bindMemory(instance.exports.memory);
    runMain(instance, host);
    const loop = startFrameLoop(instance, host);
    // loop.stop() ends the program, and audio.close() its sound.
  };
</script>
```

<!-- api -->
| Function | Meaning |
| --- | --- |
| `int audio_init(int sample_rate, int channels, int buffer_frames)` | Sets the format: 8000 to 192000 samples a second and 1 to 8 channels. `buffer_frames` is not used. Sound that is still waiting is dropped. Returns 0, or -1 for an error. |
| `int audio_submit_pcm(const float *pcm, int frames)` | Hands over up to 65536 frames. A frame is one sample for each channel. Returns the number taken, or -1. At most 60 seconds can wait; after that it takes fewer, or 0. |
| `int audio_sample_rate(void)` | The sample rate, 44100 unless `audio_init` changed it. |
| `int audio_queued_frames(void)` | How many frames still wait to be played. It changes only between frames, so do not wait for it in a loop. |

### wasm_gpu.h

Draws in 2D and 3D on the GPU. It uses WebGPU, or WebGL2 where a browser has no WebGPU. A page loads the header by itself
when a source includes it.

```c
/* main.c */
#include <wasm_gpu.h>
#include <wasm_sys.h>

static void frame(double ms) {
    float x = 160.0f + (float)((int)(ms / 10.0) % 100);
    wasm_gpu_begin_pass(0, 0x14141eff, 0);
    wasm_gpu_2d_rect(20.0f, 20.0f, 80.0f, 60.0f, 0xff5050ff);
    wasm_gpu_2d_tri(x, 60.0f, x - 40.0f, 140.0f, x + 40.0f, 140.0f, 0xffc800ff);
    wasm_gpu_end_pass();
}

int main(void) {
    if (wasm_gpu_backend() == WASM_GPU_BACKEND_NONE) return 1;
    sys_on_frame(frame);
    return 0;
}
```

The page needs one more file, `wasmicc_gpu.mjs`:

```html
<canvas id="screen" width="320" height="240"></canvas>
<script type="module">
  import { wasmiccCreateCompiler } from "./wasmicc/wasmicc_embed.mjs";
  import { wasmiccCreateHost, runMain, startFrameLoop } from "./wasmicc/wasmicc_host.mjs";
  import { wasmiccCreateGpuHost } from "./wasmicc/wasmicc_gpu.mjs";

  const cc = await wasmiccCreateCompiler({ useWorker: true });
  const source = await (await fetch("./main.c")).text();
  const res = await cc.compile({ files: { "/main.c": source }, args: ["/main.c", "-o", "/out.wasm"] });
  if (!res.ok) throw new Error(res.stderr);

  let instance;
  const host = wasmiccCreateHost();
  const gpu = wasmiccCreateGpuHost({
    canvas: document.getElementById("screen"),
    getMemory: () => instance.exports.memory,
    getTable: () => instance.exports.__indirect_function_table,
  });
  await gpu.init();                        // picks WebGPU or WebGL2
  ({ instance } = await WebAssembly.instantiate(res.wasm, { ...host.importObject, wasmicc_gpu: gpu.imports }));
  host.bindMemory(instance.exports.memory);
  runMain(instance, host);
  startFrameLoop(instance, host, { beforeFrame: () => gpu.beginFrame() });
</script>
```

`wasmiccCreateGpuHost` also takes `preferredBackend`, `"webgpu"` or `"webgl2"`, and `onStderr(text)`, which gets the
errors after `wasm_gpu_set_debug(1)`. A canvas belongs either to `wasm_gfx.h` or to the GPU, not to both.

Functions that return an `int` give 0, or -1 for an error. Functions that make something return its number, or 0 for an
error. `wasm_gpu_last_error` has the reason. Colours are `0xRRGGBBAA`.

**Passes and state**

<!-- api -->
| Function | Meaning |
| --- | --- |
| `int wasm_gpu_begin_pass(wasm_gpu_tex_t target, uint32_t clear_rgba, int clear_depth)` | Starts drawing on a texture, or on the canvas if `target` is 0, and clears it. Drawing works only between this and `wasm_gpu_end_pass`. 3D needs `clear_depth` 1. |
| `int wasm_gpu_end_pass(void)` | Ends the drawing and shows it. |
| `int wasm_gpu_viewport(int x, int y, int w, int h)` | Draws on a part of the target only. |
| `int wasm_gpu_backend(void)` | `WASM_GPU_BACKEND_WEBGPU`, `WASM_GPU_BACKEND_WEBGL2` or `WASM_GPU_BACKEND_NONE`. |
| `int wasm_gpu_has_compute(void)` | 1 if compute shaders work, which is with WebGPU. |
| `int wasm_gpu_last_error(char *buf, uint32_t cap)` | Copies the last error message to `buf` and returns its length. |
| `void wasm_gpu_set_debug(int enabled)` | Sends every error to `onStderr`. |
| `int wasm_gpu_is_lost(void)`, `void wasm_gpu_set_lost_cb(wasm_gpu_lost_cb_t cb)` | Whether the browser took the GPU away, and a function to call when it does. |
| `void wasm_gpu_release_all(void)` | Frees everything the program made. |

**2D**

<!-- api -->
| Function | Meaning |
| --- | --- |
| `int wasm_gpu_2d_rect(float x, float y, float w, float h, uint32_t rgba)` | A filled rectangle, in pixels from the top left. |
| `int wasm_gpu_2d_tri(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t rgba)` | A filled triangle. |
| `int wasm_gpu_2d_line(float x0, float y0, float x1, float y1, float width, uint32_t rgba)` | A line. |
| `int wasm_gpu_2d_tex_rect(wasm_gpu_tex_t tex, float x, float y, float w, float h, float u0, float v0, float u1, float v1, uint32_t tint_rgba)` | A texture, or the part from `u0`, `v0` to `u1`, `v1`, where 0 to 1 is all of it. `0xffffffff` keeps its colours. |

**3D**

<!-- api -->
| Function | Meaning |
| --- | --- |
| `int wasm_gpu_3d_set_view_proj(const float *mat4x4)` | Sets the camera: view and projection in one matrix of 16 numbers, column after column. |
| `int wasm_gpu_3d_set_light(float dx, float dy, float dz, uint32_t dir_rgba, uint32_t ambient_rgba)` | Sets the direction and colour of the light, and the colour of the light that is everywhere. |
| `int wasm_gpu_3d_draw_mesh(const wasm_gpu_3d_vertex_t *verts, uint32_t vert_count, const uint32_t *indices, uint32_t index_count, const float *model_mat4x4, wasm_gpu_tex_t tex)` | Draws triangles, three indices each. The matrix places the mesh; `NULL` leaves it where it is. `tex` can be 0. |

A `wasm_gpu_3d_vertex_t` has a position `pos`, a direction `norm` for the light, a texture position `uv` and a colour
`rgba`. The colour has its bytes in the order of `wasm_rgba_le` from `wasm_gfx.h`.

**Buffers and textures**

<!-- api -->
| Function | Meaning |
| --- | --- |
| `wasm_gpu_tex_t wasm_gpu_tex_create(uint32_t w, uint32_t h, uint32_t format, const void *rgba_or_float)` | Makes a texture. `WASM_GPU_TEX_RGBA8` has four bytes per pixel. `WASM_GPU_TEX_R32F` and `WASM_GPU_TEX_RGBA32F` need WebGPU. |
| `int wasm_gpu_tex_update(wasm_gpu_tex_t tex, uint32_t x, uint32_t y, uint32_t w, uint32_t h, const void *data)` | Replaces a part of a texture. |
| `wasm_gpu_buf_t wasm_gpu_buf_create(uint32_t usage, uint32_t size, const void *init_data)` | Makes a buffer for shaders. `usage` is `WASM_GPU_BUF_VERTEX`, `_INDEX`, `_UNIFORM` and `_STORAGE`, added together. |
| `int wasm_gpu_buf_update(wasm_gpu_buf_t buf, uint32_t offset, uint32_t size, const void *data)` | Replaces a part of a buffer. |
| `int wasm_gpu_tex_destroy(wasm_gpu_tex_t tex)`, `int wasm_gpu_buf_destroy(wasm_gpu_buf_t buf)` | Frees one. |

**Shaders (WebGPU only)**

<!-- api -->
| Function | Meaning |
| --- | --- |
| `wasm_gpu_shader_t wasm_gpu_shader_create(uint32_t stage, const char *wgsl, uint32_t len)` | Compiles WGSL. The stage is `WASM_GPU_STAGE_VERTEX` or `WASM_GPU_STAGE_FRAGMENT`. |
| `wasm_gpu_pipeline_t wasm_gpu_pipeline_create(wasm_gpu_shader_t vs, wasm_gpu_shader_t fs, uint32_t vertex_stride, const uint32_t *attr_formats, uint32_t attr_count, uint32_t prim, uint32_t blend, uint32_t depth)` | Joins two shaders. `attr_formats` has three numbers for each vertex input: its location, its offset, and its type (0 to 2 for two to four floats, 3 for a colour of four bytes). |
| `int wasm_gpu_bind_buffer(uint32_t slot, wasm_gpu_buf_t buf, uint32_t offset)` | Connects a buffer: a vertex buffer to a vertex slot, any other to `@group(0) @binding(slot)`. |
| `int wasm_gpu_draw(wasm_gpu_pipeline_t pipe, uint32_t vert_count, uint32_t index_count, wasm_gpu_buf_t index_buf)` | Draws with a pipeline. Without indices, the last two are 0. |
| `wasm_gpu_compute_t wasm_gpu_compute_create(const char *wgsl, uint32_t len, uint32_t wg_x, uint32_t wg_y, uint32_t wg_z)` | Compiles a compute shader. Its function must be called `main`, and `@workgroup_size` in the shader sets the size. |
| `int wasm_gpu_compute_dispatch(wasm_gpu_compute_t comp, uint32_t gx, uint32_t gy, uint32_t gz)` | Runs a compute shader. |
| `int wasm_gpu_shader_destroy(...)`, `int wasm_gpu_pipeline_destroy(...)`, `int wasm_gpu_compute_destroy(...)` | Frees one. |

**Reading back**

<!-- api -->
| Function | Meaning |
| --- | --- |
| `uint32_t wasm_gpu_readback_tex(wasm_gpu_tex_t tex, uint32_t x, uint32_t y, uint32_t w, uint32_t h, void *dst, wasm_gpu_readback_cb_t cb)` | Copies a part of a texture to memory. The data arrives in a later frame. |
| `uint32_t wasm_gpu_readback_buf(wasm_gpu_buf_t buf, uint32_t offset, uint32_t size, void *dst, wasm_gpu_readback_cb_t cb)` | The same for a buffer, with WebGPU only. |
| `int wasm_gpu_readback_poll(uint32_t req_id)` | `WASM_GPU_READBACK_PENDING`, `_DONE` or `_ERR` for the number that the two functions above return. Or pass a function `cb` to be called. |

### webgpu.h

The functions and types of the standard WebGPU header for C, for code that uses them already. It has the 56 functions
for buffers, shaders, bind groups, render and compute pipelines, and drawing on a canvas. For new programs `wasm_gpu.h` is
much shorter. Add `-lwebgpu` to the command line, after the source files. This program fills the canvas with one colour:

```c
/* main.c */
#include <wasm_sys.h>
#include <webgpu.h>

static WGPUInstance instance;
static WGPUSurface surface;
static WGPUDevice device;

static void on_device(WGPURequestDeviceStatus status, WGPUDevice d, WGPUStringView message, void *a, void *b) {
    (void)message; (void)a; (void)b;
    if (status != WGPURequestDeviceStatus_Success) return;
    device = d;
    WGPUSurfaceConfiguration config = { 0 };
    config.device = device;
    config.format = WGPUTextureFormat_BGRA8Unorm;
    config.usage = WGPUTextureUsage_RenderAttachment;
    config.width = 320;
    config.height = 240;
    config.alphaMode = WGPUCompositeAlphaMode_Premultiplied;
    config.presentMode = WGPUPresentMode_Fifo;
    wgpuSurfaceConfigure(surface, &config);
}

static void on_adapter(WGPURequestAdapterStatus status, WGPUAdapter adapter, WGPUStringView message, void *a, void *b) {
    (void)message; (void)a; (void)b;
    if (status != WGPURequestAdapterStatus_Success) return;
    WGPURequestDeviceCallbackInfo info = { 0, WGPUCallbackMode_AllowProcessEvents, on_device, 0, 0 };
    wgpuAdapterRequestDevice(adapter, 0, info);
}

static void frame(double ms) {
    (void)ms;
    wgpuInstanceProcessEvents(instance); /* calls on_adapter and on_device when they are ready */
    if (!device) return;

    WGPUSurfaceTexture target;
    wgpuSurfaceGetCurrentTexture(surface, &target);
    WGPURenderPassColorAttachment color = { 0 };
    color.view = wgpuTextureCreateView(target.texture, 0);
    color.loadOp = WGPULoadOp_Clear;
    color.storeOp = WGPUStoreOp_Store;
    color.clearValue = (WGPUColor){ 0.1, 0.4, 0.8, 1.0 };
    WGPURenderPassDescriptor pass = { 0 };
    pass.colorAttachmentCount = 1;
    pass.colorAttachments = &color;

    WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(device, 0);
    WGPURenderPassEncoder draw = wgpuCommandEncoderBeginRenderPass(encoder, &pass);
    wgpuRenderPassEncoderEnd(draw);
    WGPUCommandBuffer commands = wgpuCommandEncoderFinish(encoder, 0);
    wgpuQueueSubmit(wgpuDeviceGetQueue(device), 1, &commands);
    wgpuSurfacePresent(surface);
}

int main(void) {
    instance = wgpuCreateInstance(0);
    WGPUSurfaceSourceCanvasHTMLSelector canvas = { 0 };
    canvas.chain.sType = WGPUSType_SurfaceSourceCanvasHTMLSelector;
    canvas.selector.data = "#screen";
    canvas.selector.length = WGPU_STRLEN;
    WGPUSurfaceDescriptor descriptor = { 0 };
    descriptor.nextInChain = &canvas.chain;
    surface = wgpuInstanceCreateSurface(instance, &descriptor);

    WGPURequestAdapterCallbackInfo info = { 0, WGPUCallbackMode_AllowProcessEvents, on_adapter, 0, 0 };
    wgpuInstanceRequestAdapter(instance, 0, info);
    sys_on_frame(frame);
    return 0;
}
```

The page is that of `wasm_gpu.h` with another host. There is no `init` and no `beginFrame`:

```js
import { wasmiccCreateWebGpuHost } from "./wasmicc/wasmicc_webgpu.mjs";

const wgpu = wasmiccCreateWebGpuHost({
  canvas: document.getElementById("screen"),
  getMemory: () => instance.exports.memory,
  getTable: () => instance.exports.__indirect_function_table,
});
({ instance } = await WebAssembly.instantiate(res.wasm, { ...host.importObject, wasmicc_webgpu: wgpu.imports }));
```

If a page has more than one canvas, `resolveCanvas` is a function that gets the selector and returns the canvas.

### wasm_simd.h

Works on four floats, sixteen bytes and so on in one step. The names are those of Clang's `wasm_simd128.h`, and that file
name works too. Compile with `-msimd128`.

```c
#include <stdio.h>
#include <wasm_simd.h>

int main(void) {
    float a[4] = { 1, 2, 3, 4 };
    float b[4] = { 10, 20, 30, 40 };
    float sum[4];
    wasm_v128_store(sum, wasm_f32x4_add(wasm_v128_load(a), wasm_v128_load(b)));
    printf("%g %g %g %g\n", sum[0], sum[1], sum[2], sum[3]); /* 11 22 33 44 */
    return 0;
}
```

A `v128_t` holds 16 bytes, and the name of a function says how it reads them:

<!-- api -->
| Part of the name | Meaning |
| --- | --- |
| `i8x16`, `i16x8`, `i32x4`, `i64x2` | Signed integers; `u8x16` and so on are the unsigned ones. |
| `f32x4`, `f64x2` | `float` and `double`. |
| `wasm_v128_load`, `wasm_v128_store` | Memory to a vector and back. |
| `_splat`, `_make`, `_const` | Makes a vector from one value or from several. |
| `_extract_lane`, `_replace_lane` | Reads or changes one value. |
| `_add`, `_sub`, `_mul`, `_div`, `_min`, `_max`, `_abs`, `_neg`, `_sqrt` | Arithmetic on every value. |
| `_eq`, `_ne`, `_lt`, `_gt`, `_le`, `_ge` | Compares every value: all bits 1 for true, 0 for false. |
| `_shuffle`, `_swizzle`, `wasm_v128_bitselect` | Reorders values, or picks bits from two vectors. |
| `_extend_low`, `_narrow`, `_convert`, `_trunc_sat` | Changes the type of the values. |

### The C library

Always linked; no flag is needed. Only the functions that a program uses go into it.

<!-- rows -->
| Header | What it has |
| --- | --- |
| `<stdio.h>` | `printf`, `scanf` and their relatives, and files. `stdin`, `stdout` and `stderr` go to the host. `fopen` works on files that live in memory and are gone when the program ends. |
| `<stdlib.h>` | `malloc`, `free`, `qsort`, `bsearch`, `strtol`, `strtod`, `rand`, `atexit`, `exit`. `malloc` returns `NULL` when memory runs out. `getenv` always returns `NULL`. |
| `<string.h>`, `<ctype.h>` | Strings, bytes and characters. |
| `<math.h>`, `<fenv.h>`, `<tgmath.h>` | Every function of C99. |
| `<time.h>` | `time`, `clock`, `gmtime`, `localtime`, `mktime`, `strftime`. Local time is UTC. |
| `<wchar.h>`, `<wctype.h>`, `<uchar.h>` | Wide strings and UTF-8 conversion, but no wide input and output. |
| `<assert.h>`, `<errno.h>`, `<locale.h>`, `<stdatomic.h>` | As in the C standard. The only locale is `"C"`. |
| `<stdint.h>`, `<inttypes.h>`, `<stddef.h>`, `<limits.h>`, `<float.h>`, `<stdarg.h>`, `<stdbool.h>`, `<stdalign.h>`, `<stdnoreturn.h>`, `<iso646.h>` | Types, limits and macros. |

### The C++ library

The C++17 standard library, linked when a program has a C++ file:

<!-- rows -->
| Kind | Headers |
| --- | --- |
| Containers | `<vector>`, `<string>`, `<array>`, `<deque>`, `<list>`, `<forward_list>`, `<map>`, `<set>`, `<unordered_map>`, `<unordered_set>`, `<stack>`, `<queue>`, `<bitset>`, `<valarray>`, and `<span>` from C++20 |
| Values | `<optional>`, `<variant>`, `<any>`, `<tuple>`, `<utility>`, `<string_view>`, `<initializer_list>`, `<complex>`, `<ratio>` |
| Algorithms | `<algorithm>`, `<numeric>`, `<functional>`, `<iterator>`, `<random>`, `<charconv>` |
| Memory and types | `<memory>`, `<new>`, `<type_traits>`, `<limits>` |
| Input and output | `<iostream>`, `<istream>`, `<ostream>`, `<sstream>`, `<fstream>`, `<iomanip>`, `<ios>`, `<iosfwd>`, `<streambuf>` |
| Time and errors | `<chrono>`, `<system_error>` |
| C headers | `<cstdio>`, `<cmath>`, `<cstring>` and the others |

Where the library would throw an exception, the program prints a message and stops:

```cpp
#include <vector>

int main() {
    std::vector<int> v = {1, 2, 3, 4, 5};
    return v.at(7); // vector at: index 7 out of range for size 5
}
```

### Command line

```sh
wasmicc hello.c -o hello.wasm
node platform/host_abi/wasmicc_run.mjs hello.wasm
```

`xmake` puts `wasmicc` and `wasmicc++` in `build/<platform>/<arch>/release/`. They take any number of files: `.c` files are C, and
`.cpp`, `.cc`, `.cxx` and `.C` files are C++. To compile the files one by one, make object files and link them:

```sh
wasmicc++ -c shapes.cpp -o shapes.o
wasmicc++ -c main.cpp -o main.o
wasmicc++ main.o shapes.o -o app.wasm
```

The flags are those of GCC and Clang, and `compile` takes the same ones.

<!-- api -->
| Flag | Meaning |
| --- | --- |
| `-o FILE` | The output file. Without it: `a.out`. |
| `-c` | Makes an object file. Only the same version of wasmicc can read it. |
| `-E`, `-E -dM` | Stops after the preprocessor, or lists all macros. |
| `-fsyntax-only` | Only looks for mistakes. |
| `-I DIR`, `-isystem DIR`, `-iquote DIR`, `-idirafter DIR` | Looks for headers in a folder. |
| `-D NAME`, `-D NAME=VALUE`, `-U NAME` | Defines a macro, or removes one. |
| `-include FILE` | Includes a file before the source. |
| `-std=STD` | The language standard. C: `c99`, `c11`, `c17`, `c23`; without the flag, C17 with the new words of C23. C++: `wasmicc++` always compiles C++17, and an older standard changes only `__cplusplus`. |
| `-x c`, `-x c++`, `-x none` | The language of the files after it, whatever their names are. |
| `-g` | Stops the program at common mistakes and names the functions. See [Find a crash](#find-a-crash). |
| `-ftrapv` | Stops the program when a signed integer overflows. |
| `-msimd128` | Allows SIMD instructions. |
| `-Wl,-z,stack-size=N` | The size of the stack in bytes: a multiple of 16, 65536 without the flag. |
| `-ferror-limit=N`, `-fmax-errors=N` | Stops after N errors; 20 without the flag. |
| `-ftemplate-backtrace-limit=N` | Shows at most N steps that led to an error in a C++ template; 3 without the flag, and 0 for all. |
| `-l NAME`, `-L DIR` | Links a library, or looks for libraries in a folder. |
| `-nostdlib` | Leaves out the C and C++ libraries. |
| `--sysroot DIR` | Where the headers and libraries are. The compiler finds them itself while it is in `build/`. |
| `-M`, `-MM`, `-MD`, `-MMD`, `-MF`, `-MT`, `-MQ`, `-MP` | Writes dependency files for Make. |
| `--version`, `-v`, `--help` | Prints the version or the usage. |

`-O2`, `-Wall`, `-Werror`, `-fPIC`, `-pthread` and similar flags are accepted and do nothing. Any other flag is an error.
For the SIMD and GPU headers, add `-I runtime/simd`, `-I runtime/gpu` or `-I runtime/webgpu`. For `webgpu.h`, also compile
`runtime/webgpu/webgpu.c` with your files.

`wasmicc_run.mjs` runs a program with Node. It passes on standard input and ends with the exit status of the program.
`--entry=NAME` calls another exported function, and `--kv=FILE` sets the file for saved data. It has no window: drawing
is not shown, and frame functions are not called.

### Find a crash

Compile with `-g`. The program then stops when it uses a null pointer, goes past the end of an array of known size, runs out of
stack, or uses a variable of a function that has ended. The runner and the playground show the functions that were running:

```c
/* shop.c */
#include <stdio.h>
#include <stdlib.h>

struct item { int price; };

static int price_of(const struct item *it) {
    return it->price;
}

int main(void) {
    printf("%d\n", price_of(NULL));
    return 0;
}
```

```text
wasmicc_run: error: unreachable
    in price_of
    in main
```

In C++, `[]` on `vector`, `string`, `array` and `span` is checked too, and says where: `vector []: index 7 out of range for size 3
(list.cpp:4:13)`. `-ftrapv` adds signed overflow. Without these flags the checks are not in the program.

---

## 3. Limitations

What wasmicc does not support or does differently.

### C features that wasmicc does not support

- `_Complex` numbers.
- `setjmp` and `longjmp`.
- Threads: there is no `<threads.h>`. `_Atomic` and `_Thread_local` variables work as ordinary ones.
- Signals, processes and sockets.
- Inline assembly.
- Variable length arrays with more than one size known only at run time, such as `int a[n][m]`.
- Arrays of function pointers and functions that return function pointers, unless a `typedef` names the pointer type.
- `(**f)()`, which calls through a function pointer with more than one `*`.
- Bit-fields in a packed struct.
- Local variables aligned to more than 16 bytes. There is no message.
- From C23: `_BitInt`, enums with a chosen type, a label at the end of a block, `<stdbit.h>`, `<stdckdint.h>`, and `%b` in
  `printf`.
- From GNU C: statement expressions, nested functions, case ranges, computed `goto`, `a ?: b`, `__builtin_expect`, and the attributes
  `vector_size`, `mode`, `alias`, `cleanup` and `destructor`.
- These library functions: `tmpfile`, `tmpnam`, `mblen`, `quick_exit`, `strcoll`, `strxfrm`, `asctime`, `ctime`, `timespec_get`, and
  wide-character input and output.

### C++ features that wasmicc++ does not support

- Exceptions are not supported: `try`, `catch`, `throw`, `<stdexcept>`, the `noexcept` operator and the `is_nothrow` traits are errors.
- RTTI is not supported: `dynamic_cast`, `typeid` and `<typeinfo>` are errors.
- Multiple and virtual inheritance are not supported. A class can have one base class.
- The C++20 language is not supported: concepts, `<=>`, `consteval`, designated initializers and modules.
- The C++20 and C++23 libraries are not supported, such as `<ranges>`, `<format>` and `<expected>`. Only `<span>` is there.
- Coroutines are not supported.
- Threads and atomics are not supported: `<thread>`, `<mutex>`, `<atomic>` and `<future>` are errors.
- Some of the C++17 library is missing: `<filesystem>`, `<regex>`, `<locale>`, `<codecvt>`, `<memory_resource>`, `<execution>`,
  `wcout`, and the special functions of `<cmath>` such as `std::beta`.
- C++ code is not optimised: small functions are called and not inlined, so C++ programs take four to five times as long as native code.
- There are no C++ classes for the graphics, input and audio headers, no help for passing `std::string` or objects to
  JavaScript, and no GNU extensions such as `__builtin_expect`.

### Things that work differently

- `long double` has the size and precision of `double`.
- `exp`, `log`, `pow`, `sin` and similar functions are right to about 12 digits, not to the last one.
- `main` gets no arguments: `argc` is 0.
- `fopen` with `"r+"` makes a missing file instead of failing.
- `-Werror` does not turn warnings into errors, and `-w` does not hide them.
- More than about 1,000 blocks or parentheses inside each other stop the compiler.
- In `wasm_gpu.h`, a custom shader cannot read a texture, a custom pipeline has no depth test, and a lost GPU cannot be started again.
- Pages have been tested in Chrome and Edge only.

### How it is tested

wasmicc is developed against the [c-testsuite](https://github.com/c-testsuite/c-testsuite), the C and C++ tests of
[GCC](https://gcc.gnu.org), including its torture tests, and the [libc++](https://libcxx.llvm.org) tests of LLVM. It does not pass
all of them. Any program that wasmicc accepts should compile without errors on GCC and Clang, except for the headers that only
wasmicc has. It is "should" because wasmicc still has rough edges.
