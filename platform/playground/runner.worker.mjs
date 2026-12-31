// Runs a compiled program off the main thread, so the page stays responsive and Stop works even
// when the program never returns. Programs that draw get the page's canvas as an OffscreenCanvas.
//
// Messages in:  { type: "run", wasm, stdinUrl, runId, wantMemory, canvas }   canvas: an OffscreenCanvas or null
//               { type: "input", args }                            a keyboard/pointer event for wasm_input.h
//               { type: "gamepads", pads }                         the state of the gamepads for wasm_input.h
//               { type: "played", frames }                         how much sound of wasm_audio.h has been played
//               { type: "stop" }                                   ends a frame loop
// Messages out: stdout, stderr, stdin-wait (the program is waiting for a line), resize { w, h },
//               frames (a frame loop started), audio { call, args } (a call for the page's sound player),
//               exit { status, stopped?, ms, memory?, sp?, stackSize?, debug? }, trap { message, calls, ms, memory?, sp?, debug?, stack? }
import { wasmiccCreateHost, runMain, startFrameLoop, trapCalls, trapFrames } from "../wasmicc/wasmicc_host.mjs";
import { readDebugInfo } from "./debuginfo.mjs";

const OUTPUT_LIMIT = 1 << 20; // stop forwarding output after 1 MiB so the page stays responsive

Error.stackTraceLimit = Infinity; // the variables of a trapped program are found by walking all its frames

let host = null;
let stackSize = -1; // the stack pointer before the program starts: the stack lies below it, data and the heap above
let loop = null;
let played = 0; // frames of sound, as the page reports them

self.onmessage = ({ data }) => {
    if (data.type === "run") run(data);
    else if (data.type === "input") host?.pushEvent(...data.args);
    else if (data.type === "gamepads") host?.setGamepads(data.pads);
    else if (data.type === "played") played = data.frames;
    else if (data.type === "stop") loop?.stop();
};

async function run({ wasm, stdinUrl, runId, wantMemory, canvas }) {
    let sent = 0;
    const forward = (stream) => (text) => {
        if (sent > OUTPUT_LIMIT) return;
        sent += text.length;
        self.postMessage({ type: stream, text: sent > OUTPUT_LIMIT ? text + "\n[output truncated at 1 MiB]\n" : text });
    };
    const t0 = performance.now();
    let instance = null, mod = null, gpu = null;
    const memoryNow = (err) => snapshot(mod, instance, wantMemory, err);
    try {
        mod = await WebAssembly.compile(wasm);
        const imports = new Set(WebAssembly.Module.imports(mod).map((i) => i.module));

        // wasmicc: the host provides the imports a program uses: stdout, stdin, clocks, storage,
        // the 2D canvas of wasm_gfx.h, sound (played by the page) and input.
        host = wasmiccCreateHost({
            stdin: interactiveStdin(stdinUrl, runId),
            canvas: imports.has("wasmicc_gfx") ? canvas : null,
            audio: {
                open: (...args) => self.postMessage({ type: "audio", call: "open", args }),
                submit: (samples) => self.postMessage({ type: "audio", call: "submit", args: [samples] }, [samples.buffer]),
                played: () => played,
            },
            onStdout: forward("stdout"),
            onStderr: forward("stderr"),
            onResize: (w, h) => self.postMessage({ type: "resize", w, h }),
        });
        const importObject = host.importObject;
        const getMemory = () => instance?.exports.memory;
        const getTable = () => instance?.exports.__indirect_function_table;
        // wasmicc: the GPU libraries have their own hosts, loaded only when a program needs them.
        if (imports.has("wasmicc_gpu")) {
            const { wasmiccCreateGpuHost } = await import("../wasmicc/wasmicc_gpu.mjs");
            gpu = wasmiccCreateGpuHost({ canvas, getMemory, getTable, onStderr: forward("stderr") });
            await gpu.init();
            importObject.wasmicc_gpu = gpu.imports;
        }
        if (imports.has("wasmicc_webgpu")) {
            const { wasmiccCreateWebGpuHost } = await import("../wasmicc/wasmicc_webgpu.mjs");
            // There is no document in a worker; every selector names the one canvas.
            const wgpu = wasmiccCreateWebGpuHost({ canvas, resolveCanvas: () => canvas, getMemory, getTable });
            importObject.wasmicc_webgpu = wgpu.imports;
        }

        instance = await WebAssembly.instantiate(mod, importObject);
        host.bindMemory(instance.exports.memory);
        if (instance.exports.__stack_pointer) stackSize = instance.exports.__stack_pointer.value >>> 0;
        // wasmicc: runMain calls main, runs atexit handlers and flushes stdout; exit() inside
        // the program ends it with that status. With frames, startFrameLoop does the ending.
        const status = runMain(instance, host);
        const ms = performance.now() - t0;

        // wasmicc: a program that called sys_on_frame(fn) keeps running after main returns;
        // startFrameLoop calls fn once per animation frame until it stops.
        if (host.getFrameCallbackIndex() <= 0) {
            self.postMessage({ type: "exit", status, ms, ...memoryNow() });
            return;
        }
        // beginFrame hands over the GPU data that the program asked to read back.
        loop = startFrameLoop(instance, host, { beforeFrame: () => gpu?.beginFrame() });
        self.postMessage({ type: "frames" });
        const result = await loop.done;
        if (result.error) {
            self.postMessage({ type: "trap", message: String(result.error.message || result.error), calls: trapCalls(result.error), ms, ...memoryNow(result.error) });
        } else {
            self.postMessage({ type: "exit", status: result.stopped ? null : result.status, stopped: result.stopped, ms, ...memoryNow() });
        }
    } catch (err) {
        self.postMessage({ type: "trap", message: String(err?.message || err), calls: trapCalls(err), ms: performance.now() - t0, ...memoryNow(err) });
    }
}

/**
 * stdin for wasmiccCreateHost: blocks until the user types a line in the terminal. The worker cannot
 * receive messages while the program runs, so it makes a synchronous request that the service worker
 * (sw.js) holds open until the page sends it the line. Returns null (end of input) on Ctrl+D, or when
 * there is no service worker to ask.
 */
function interactiveStdin(stdinUrl, runId) {
    let n = 0;
    return () => {
        if (!stdinUrl) {
            if (n++ === 0) self.postMessage({ type: "stdin-none" });
            return null;
        }
        for (let attempt = 0; attempt < 20; attempt++) {
            self.postMessage({ type: "stdin-wait" });
            const xhr = new XMLHttpRequest();
            xhr.open("GET", `${stdinUrl}?run=${encodeURIComponent(runId)}&n=${n++}`, false);
            xhr.responseType = "arraybuffer";
            try { xhr.send(); } catch { continue; } // the service worker restarted: ask again
            if (xhr.status === 200) return new Uint8Array(xhr.response);
            if (xhr.status !== 0) return null; // 204: end of input; anything else: no service worker
        }
        return null;
    };
}

/** Copies what the Memory tab shows: memory, the stack pointer, the debug records and the frames of a trap. */
function snapshot(mod, instance, wantMemory, err) {
    const ex = instance?.exports;
    if (!wantMemory || !ex?.memory) return {};
    let debug = null, debugError;
    try { debug = readDebugInfo(mod); } catch (e) { debugError = String(e.message || e); }
    return {
        memory: new Uint8Array(ex.memory.buffer.slice(0)), sp: ex.__stack_pointer ? ex.__stack_pointer.value >>> 0 : -1,
        stackSize, debug, debugError, stack: err ? trapFrames(err) : undefined,
    };
}
