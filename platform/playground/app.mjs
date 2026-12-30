// The wasmicc playground.
//
// This file is also the worked example of using wasmicc in a web page. The parts that use wasmicc
// are marked "wasmicc:"; everything else is the editor and the page.
//
//   1. Create the compiler once:          wasmiccCreateCompiler({ language })
//   2. Compile the project on every Run:  compiler.compile({ files, args })
//   3. Run the result:                    runner.worker.mjs: wasmiccCreateHost() + runMain(), then
//                                         startFrameLoop() for programs that draw with sys_on_frame()
//
// All URLs are relative to this file, so the site works at a domain root or under a sub-path
// (for example https://<user>.github.io/wasmicc/playground/).
import { wasmiccCreateCompiler } from "../wasmicc/wasmicc_embed.mjs";
import { wasmiccAttachInput } from "../wasmicc/wasmicc_host.mjs";
import { wasmicc_vfs } from "./vfs.mjs";
import { createEditor } from "./editor.mjs";
import { createFilesUi } from "./files.mjs";
import { EXAMPLES } from "./examples.mjs";
import { renderMemoryView } from "./memview.mjs";
import { isSource, mainFile, projectLanguage } from "./languages.mjs";

const $ = (id) => document.getElementById(id);
const SETTINGS_KEY = "wasmicc-playground";

// ---------------------------------------------------------------------------------------------
// Settings kept between visits (the files themselves are kept by the vfs).

const settings = Object.assign(
    {
        flags: "-std=c17", example: "hello", active: "main.c", examplesOpen: true, hot: false, pristine: "", offline: false,
        layout: "side", split: 0.4, filesOpen: true,
    },
    (() => { try { return JSON.parse(localStorage.getItem(SETTINGS_KEY)) || {}; } catch { return {}; } })(),
);
delete settings.stdin; // the old stdin box, replaced by typing into the terminal
const saveSettings = () => { try { localStorage.setItem(SETTINGS_KEY, JSON.stringify(settings)); } catch { /* storage blocked */ } };

/** A short hash of the project files, to tell whether the user changed an example. */
function filesHash(files) {
    let h = 2166136261;
    const s = JSON.stringify(Object.entries(files).sort());
    for (let i = 0; i < s.length; i++) h = Math.imul(h ^ s.charCodeAt(i), 16777619);
    return (h >>> 0).toString(16);
}

const vfs = new wasmicc_vfs();
const currentFiles = () => Object.fromEntries(vfs.listFiles().map((f) => [f, vfs.readFile(f)]));
const isDirty = () => vfs.listFiles().length > 0 && filesHash(currentFiles()) !== settings.pristine;

// ---------------------------------------------------------------------------------------------
// wasmicc: the compilers. Each is created when a project first needs it and reused for every compile.
// language "c" loads wasmicc.wasm; "c++" loads wasmicc++.wasm, which is larger and also compiles C. Both
// and packs/manifest.json come from next to wasmicc_embed.mjs (here ../wasmicc/).
// useWorker compiles in a Web Worker, so a large file does not freeze the page.

const compilers = new Map(); // language -> promise of the compiler
function compilerFor(language) {
    if (!compilers.has(language)) {
        const loading = wasmiccCreateCompiler({ language, useWorker: true });
        compilers.set(language, loading);
        loading.catch(() => compilers.delete(language)); // the next Run tries again
    }
    return compilers.get(language);
}
const projectFlags = () => settings.flags.trim().split(/\s+/).filter(Boolean);
const currentLanguage = () => projectLanguage(vfs.listFiles(), projectFlags());

/** Compiles every C and C++ file of the project; returns the compiler's result plus the time taken. */
async function compileProject() {
    const failed = (message) => ({ ok: false, wasm: null, ms: 0, diags: [], stderr: `wasmicc: error: ${message}\n` });
    const language = currentLanguage();
    let compiler;
    try {
        if (!compilers.has(language)) setStatus([`loading the ${language === "c++" ? "C++" : "C"} compiler…`]);
        compiler = await compilerFor(language);
    } catch (err) {
        return failed(`the compiler could not be loaded: ${err.message}`);
    }
    setStatus(["compiling…"]);
    // wasmicc: the compiler reads files from this map instead of the disk. Paths are absolute;
    // the project lives under /project so that #include "util.h" finds its neighbours.
    const files = vfs.toVirtualFilesMap("/project");
    const sources = vfs.listFiles().filter(isSource).map((f) => `/project/${f}`);
    if (!sources.length) return failed("the project has no .c or .cpp files");
    const args = [...projectFlags(), "-I", "/project", ...sources, "-o", "/out.wasm"];
    const t0 = performance.now();
    // wasmicc: compile() returns { ok, rc, wasm, diags, stderr }. If a source includes a power
    // pack header (wasm_simd.h, wasm_gpu.h, webgpu.h) the pack is fetched first, once.
    try {
        return { ...(await compiler.compile({ files, args })), ms: performance.now() - t0 };
    } catch (err) {
        return failed(err.message);
    }
}

// ---------------------------------------------------------------------------------------------
// Running programs. Every program runs in a Worker (runner.worker.mjs), so a program that never
// ends cannot freeze the page and Stop always works.

let stopCurrent = () => {};

const CALLS_SHOWN = 20; // functions listed after a trap

/** Runs a compiled program; resolves to the worker's last message, with trap for the text of a trap. */
async function runProgram(wasmBytes, out) {
    stopCurrent();
    const mod = await WebAssembly.compile(wasmBytes);
    const imports = new Set(WebAssembly.Module.imports(mod).map((i) => i.module));
    const draws = imports.has("wasmicc_gfx") || imports.has("wasmicc_gpu") || imports.has("wasmicc_webgpu");
    const wantMemory = /(^|\s)-g(?!0)\S*/.test(settings.flags);
    showTab("canvas", draws);
    showTab("memory", wantMemory);

    const worker = new Worker(new URL("./runner.worker.mjs", import.meta.url), { type: "module" });
    let canvas = null, offscreen = null, detachInput = () => {};
    let size = [320, 240];
    if (draws) {
        // A fresh canvas per run: a canvas that has given out a 2D context cannot give a WebGPU one.
        // The worker draws to it through an OffscreenCanvas; the page keeps the element.
        canvas = document.createElement("canvas");
        canvas.id = "canvas";
        canvas.width = size[0];
        canvas.height = size[1];
        canvas.tabIndex = 0;
        $("canvas-slot").replaceChildren(canvas);
        selectTab("canvas");
        offscreen = canvas.transferControlToOffscreen();
        // wasmicc: wasmiccAttachInput only needs pushEvent, so events can be posted to the worker.
        detachInput = wasmiccAttachInput(canvas, { pushEvent: (...args) => worker.postMessage({ type: "input", args }) }, { size: () => size });
    }

    // Interactive stdin: lines typed in the terminal go to the service worker, which answers the
    // worker's blocking request for input (see sw.js and runner.worker.mjs). Without a service
    // worker (the first moments of a first visit, or a browser that blocks them) input is empty.
    const runId = `${Date.now().toString(36)}-${Math.random().toString(36).slice(2)}`;
    const sw = navigator.serviceWorker?.controller || null;
    const stdinUrl = sw ? new URL("__stdin", location.href).href : null;
    const sendStdin = (msg) => sw?.postMessage({ type: "STDIN", run: runId, ...msg });

    return new Promise((resolve) => {
        let finished = false, killTimer = 0;
        const finish = (result) => {
            if (finished) return;
            finished = true;
            clearTimeout(killTimer);
            worker.terminate();
            detachInput();
            out.inputDone();
            sendStdin({ end: true });
            stopCurrent = () => {};
            resolve(result);
        };
        // Stop asks the worker to end its frame loop, which keeps the memory for the Memory tab.
        // A program busy inside main (or waiting for input) cannot answer, so the worker is ended
        // after a short wait.
        stopCurrent = () => {
            worker.postMessage({ type: "stop" });
            if (!killTimer) killTimer = setTimeout(() => finish({ status: null, stopped: true }), 300);
        };
        out.running(stopCurrent);
        out.inputStart({ send: (text) => sendStdin({ text }), eof: () => sendStdin({ eof: true }), stop: () => stopCurrent() });
        worker.onmessage = ({ data }) => {
            if (data.type === "stdout" || data.type === "stderr") out.write(data.text, data.type);
            else if (data.type === "stdin-wait") out.waiting(focusInput);
            else if (data.type === "stdin-none") out.noInput();
            else if (data.type === "resize") size = [data.w, data.h];
            else if (data.type === "exit") finish(data);
            else if (data.type === "trap") finish({ ...data, status: null, trap: data.message });
        };
        worker.onerror = (e) => finish({ status: null, trap: e.message || "the runner failed to start" });
        // wasmicc: the program reads stdin through the host's stdin callback (in the worker).
        worker.postMessage({ type: "run", wasm: wasmBytes, stdinUrl, runId, wantMemory, canvas: offscreen },
            offscreen ? [offscreen] : []);
    });
}


// ---------------------------------------------------------------------------------------------
// The page: editor, files, examples, tabs, output and the status bar.

const editor = createEditor($("editor"), {
    onChange: (path, text) => {
        vfs.writeFile(path, text);
        scheduleHotReload();
    },
    onRun: () => run(),
});

/** The name for a downloaded project: the example's id while it is unchanged, else "project". */
const projectName = () => (settings.example && !isDirty() ? `wasmicc-${settings.example}` : "wasmicc-project");

const files = createFilesUi({
    vfs, editor, settings, save: saveSettings, isDirty, projectName,
    status: (text) => setStatus([text]),
    onReplaced: (fileMap) => {
        settings.pristine = filesHash(fileMap);
        showDiagnostics([]);
        renderExamples();
        saveSettings();
    },
});

function renderExamples() {
    const list = $("examples-list");
    list.hidden = !settings.examplesOpen;
    $("btn-examples").setAttribute("aria-expanded", String(settings.examplesOpen));
    list.replaceChildren(...EXAMPLES.map((ex) => {
        const item = document.createElement("div");
        item.className = "item" + (ex.id === settings.example ? " active" : "");
        const b = document.createElement("button");
        b.type = "button";
        b.textContent = ex.title;
        b.onclick = () => loadExample(ex.id);
        item.append(b);
        return item;
    }));
}

/** Replaces the project with an example's files and flags. */
async function loadExample(id, { force = false } = {}) {
    const ex = EXAMPLES.find((e) => e.id === id);
    if (!ex) return;
    if (!force && isDirty() && !confirm(`Replace the files in your project with the "${ex.title}" example?`)) return;
    const fileMap = { ...ex.files };
    for (const [name, url] of Object.entries(ex.fetch || {})) {
        setStatus([`loading ${name}…`]);
        const resp = await fetch(new URL(url, import.meta.url));
        if (!resp.ok) { setStatus([`could not load ${name} (${resp.status})`]); return; }
        fileMap[name] = await resp.text();
    }
    stopCurrent();
    Object.assign(settings, { example: id, flags: ex.flags });
    $("flags").value = settings.flags;
    await files.setProject(fileMap);
    setStatus(["ready"]);
}

// Tabs
const TABS = ["output", "diags", "canvas", "memory"];
function selectTab(name) {
    for (const t of TABS) {
        $(`tab-${t}`).setAttribute("aria-selected", String(t === name));
        $(`panel-${t}`).hidden = t !== name;
    }
}
function showTab(name, visible) {
    $(`tab-${name}`).hidden = !visible;
    if (!visible && $(`tab-${name}`).getAttribute("aria-selected") === "true") selectTab("output");
}
for (const t of TABS) $(`tab-${t}`).onclick = () => selectTab(t);

// Diagnostics: shown in their tab, underlined in the editor, and marked in the file tree and tabs.
let lastDiags = [];
const shortPath = (p) => (p || "").replace(/^\/project\//, "");
function showDiagnostics(diags) {
    lastDiags = diags.map((d) => ({ ...d, file: shortPath(d.file) }));
    $("tab-diags").textContent = `Diagnostics (${lastDiags.length})`;
    $("diags-empty").hidden = lastDiags.length > 0;
    $("diags").replaceChildren(...lastDiags.map((d) => {
        const li = document.createElement("li");
        const b = document.createElement("button");
        b.type = "button";
        b.innerHTML = `<span class="sev"></span> <span class="where"></span><br><span class="msg"></span>${d.fix ? '<br><span class="fix"></span>' : ""}`;
        b.querySelector(".sev").textContent = d.severity;
        b.querySelector(".where").textContent = `${d.file || "(command line)"}${d.line ? `:${d.line}:${d.col}` : ""}`;
        b.querySelector(".msg").textContent = d.message;
        if (d.fix) b.querySelector(".fix").textContent = `fix: ${d.fix}`;
        b.onclick = () => {
            if (!d.file || !vfs.readFile(d.file)) return;
            if (d.file !== settings.active) files.openFile(d.file);
            editor.goTo(d.line, d.col);
        };
        li.append(b);
        return li;
    }));
    // wasmicc: each diagnostic has file, line, col, severity, message and (often) fix.
    const byFile = {}, worst = {};
    for (const d of lastDiags) {
        if (!d.file) continue;
        (byFile[d.file] ||= []).push(d);
        if (d.severity === "error" || (d.severity === "warning" && !worst[d.file])) worst[d.file] = d.severity;
    }
    editor.setDiagnostics(byFile);
    files.setProblems(worst);
}

// Output: a terminal. The program's text, what the user typed (echoed inline, as in a console),
// the input line while the program runs, then one status line when it ends.
// Enter sends the line; Ctrl+D ends input; Ctrl+C (with nothing selected) stops the program.
const termInput = $("term-input");
let termHandlers = null; // { send, eof, stop } while a program runs
let focusInput = true;   // false for hot-reload runs, so typing in the editor is not interrupted

function sendTermLine(text) {
    if (!termHandlers) return;
    currentOut?.write(`${text}\n`, "stdin");
    termHandlers.send(`${text}\n`);
}
termInput.addEventListener("keydown", (e) => {
    if (!termHandlers) return;
    const ctrl = e.ctrlKey || e.metaKey;
    if (e.key === "Enter" && !ctrl && !e.shiftKey) {
        e.preventDefault();
        const text = termInput.textContent;
        termInput.textContent = "";
        sendTermLine(text);
    } else if (ctrl && e.key.toLowerCase() === "d") {
        e.preventDefault();
        const text = termInput.textContent;
        termInput.textContent = "";
        if (text) { currentOut?.write(text, "stdin"); termHandlers.send(text); }
        termHandlers.eof();
        termInput.hidden = true;
    } else if (ctrl && e.key.toLowerCase() === "c" && !getSelection().toString()) {
        e.preventDefault();
        currentOut?.write("^C\n", "stdin");
        termHandlers.stop();
    }
});
// Pasting several lines sends each complete line; the rest stays in the input line.
termInput.addEventListener("paste", (e) => {
    e.preventDefault();
    const lines = (termInput.textContent + (e.clipboardData?.getData("text/plain") || "")).split(/\r?\n/);
    termInput.textContent = lines.pop();
    for (const line of lines) sendTermLine(line);
    placeCaretAtEnd(termInput);
});
// Typing anything other than text (bold, line breaks from the browser) is kept out of the line.
termInput.addEventListener("input", () => {
    if (termInput.children.length) { termInput.textContent = termInput.textContent; placeCaretAtEnd(termInput); }
});
// A click anywhere in the output panel (but not a text selection) puts the caret in the input line.
$("panel-output").addEventListener("mouseup", () => {
    if (!termInput.hidden && !getSelection().toString()) { termInput.focus(); placeCaretAtEnd(termInput); }
});
function placeCaretAtEnd(el) {
    const range = document.createRange();
    range.selectNodeContents(el);
    range.collapse(false);
    const sel = getSelection();
    sel.removeAllRanges();
    sel.addRange(range);
}

let currentOut = null;
function createOutput() {
    const pre = $("output");
    const status = $("output-status");
    const panels = $("panel-output").parentElement;
    pre.replaceChildren();
    status.textContent = "";
    termInput.textContent = "";
    termInput.hidden = true;
    $("btn-stop").hidden = true;
    let timer = 0, runningShown = false;
    const scroll = () => { panels.scrollTop = panels.scrollHeight; };
    const setRunningStatus = (text) => { if (runningShown) status.textContent = text; };
    const out = {
        write(text, stream) {
            const last = pre.lastChild;
            if (last && last.dataset.stream === stream) last.textContent += text;
            else {
                const span = document.createElement("span");
                span.dataset.stream = stream;
                if (stream !== "stdout") span.className = stream;
                span.textContent = text;
                pre.append(span);
            }
            if (stream !== "stdin") setRunningStatus("running…");
            scroll();
        },
        running(stop) {
            // Shown only if the program is still running a moment later, so quick runs do not flicker.
            timer = setTimeout(() => {
                runningShown = true;
                status.textContent = "running…";
                const btn = $("btn-stop");
                btn.hidden = false;
                btn.onclick = stop;
            }, 250);
        },
        inputStart(handlers) {
            termHandlers = handlers;
            termInput.hidden = false;
        },
        waiting(focus) {
            clearTimeout(timer);
            runningShown = true;
            status.textContent = "waiting for input: type a line and press Enter (Ctrl+D ends input, Ctrl+C stops)";
            const btn = $("btn-stop");
            btn.hidden = false;
            btn.onclick = termHandlers?.stop || null;
            if (termInput.hidden) return;
            selectTab("output");
            if (focus && document.activeElement !== termInput) { termInput.focus(); placeCaretAtEnd(termInput); }
            scroll();
        },
        noInput() {
            out.write("(input is not available until the page has finished loading; reload to type input)\n", "stderr");
        },
        inputDone() {
            termHandlers = null;
            termInput.hidden = true;
            if (document.activeElement === termInput) termInput.blur();
        },
        done(text) {
            clearTimeout(timer);
            status.textContent = text;
            $("btn-stop").hidden = true;
            scroll();
        },
    };
    currentOut = out;
    return out;
}

function setStatus(items, right) {
    $("status").replaceChildren(...items.map((t) => Object.assign(document.createElement("span"), { textContent: t })));
    if (right !== undefined) $("status-right").textContent = right;
}
const kb = (n) => (n < 1024 ? `${n} B` : `${(n / 1024).toFixed(1)} KB`);

// Run: compile, show diagnostics, run, show the result.
let running = false, rerun = false;
async function run({ hot = false } = {}) {
    focusInput = !hot;
    if (running) { rerun = true; stopCurrent(); return; }
    running = true;
    $("btn-run").setAttribute("aria-busy", "true");
    try {
        do {
            rerun = false;
            await runOnce();
        } while (rerun);
    } finally {
        running = false;
        $("btn-run").removeAttribute("aria-busy");
    }
}

async function runOnce() {
    const out = createOutput();
    const res = await compileProject();
    showDiagnostics(res.diags || []);
    const compileItem = `compile ${Math.round(res.ms)} ms`;
    if (!res.ok) {
        const errors = lastDiags.filter((d) => d.severity === "error").length;
        if (!lastDiags.length && res.stderr) out.write(res.stderr, "stderr");
        out.done(errors ? `compile failed: ${errors} error${errors === 1 ? "" : "s"}` : "compile failed");
        showTab("canvas", false);
        showTab("memory", false);
        selectTab(lastDiags.length ? "diags" : "output");
        setStatus([compileItem, "compile failed"]);
        return;
    }
    selectTab("output");
    setStatus([compileItem, `out.wasm ${kb(res.wasm.length)}`, "running"]);
    const r = await runProgram(res.wasm, out);
    const runItem = `run ${r.ms !== undefined ? Math.round(r.ms) : "—"} ms`;
    const exitItem = r.trap ? "trapped" : r.stopped ? "stopped" : `exit ${r.status}`;
    const calls = r.calls ?? [], shown = calls.slice(0, CALLS_SHOWN).map((name) => `    in ${name}`);
    if (calls.length > CALLS_SHOWN) shown.push(`    and ${calls.length - CALLS_SHOWN} more`);
    out.done(r.trap ? [`trapped: ${r.trap}`, ...shown].join("\n") : r.stopped ? "stopped" : `exited with code ${r.status}`);
    if (r.memory) renderMemoryView($("memory"), { bytes: r.memory, sp: r.sp, debug: r.debug, debugError: r.debugError, stack: r.stack });
    setStatus([compileItem, runItem, `out.wasm ${kb(res.wasm.length)}`, exitItem]);
}

// Hot reload: recompile and rerun a moment after the last edit.
let hotTimer = 0;
function scheduleHotReload() {
    if (!settings.hot) return;
    clearTimeout(hotTimer);
    hotTimer = setTimeout(() => run({ hot: true }), 400);
}
function renderHot() {
    $("btn-hot").textContent = `Hot reload: ${settings.hot ? "on" : "off"}`;
    $("btn-hot").setAttribute("aria-pressed", String(settings.hot));
}

// Work offline: the service worker caches the page, the compiler and every pack.
async function goOffline() {
    const btn = $("btn-offline");
    if (!("serviceWorker" in navigator)) { setStatus(["this browser has no service workers"]); return; }
    btn.disabled = true;
    btn.textContent = "Saving…";
    const reg = await navigator.serviceWorker.ready;
    const result = await new Promise((resolve) => {
        const chan = new MessageChannel();
        chan.port1.onmessage = (e) => resolve(e.data);
        reg.active.postMessage({ type: "CACHE_ALL" }, [chan.port2]);
    });
    if (result.ok) {
        settings.offline = true;
        saveSettings();
        btn.textContent = "Offline ready";
        setStatus([`saved ${result.count} files for offline use`]);
    } else {
        btn.disabled = false;
        btn.textContent = "Work offline";
        setStatus([`could not save for offline use: ${result.error}`]);
    }
}


// Layout: the output beside or below the editor, the splitter between them, and the file panel.
// In a small window the file panel is a drawer that starts closed, and the window's shape picks the layout.
const work = $("work");
const small = matchMedia("(max-width: 900px)"), wideAndShort = matchMedia("(min-width: 560px) and (max-height: 500px)");
let drawerOpen = false;
const isBottom = () => (small.matches ? !wideAndShort.matches : settings.layout === "bottom");
function applyLayout() {
    const bottom = isBottom(), filesOpen = small.matches ? drawerOpen : settings.filesOpen;
    work.dataset.layout = bottom ? "bottom" : "side";
    work.style.setProperty("--split", `${(settings.split * 100).toFixed(1)}%`);
    $("splitter").setAttribute("aria-orientation", bottom ? "horizontal" : "vertical");
    const label = bottom ? "Move the output beside the editor" : "Move the output below the editor";
    $("btn-layout").setAttribute("aria-label", label);
    $("btn-layout").title = label;
    document.querySelector(".pg-main").dataset.files = filesOpen ? "shown" : "hidden";
    $("btn-files").setAttribute("aria-pressed", String(filesOpen));
}
function toggleFiles() {
    if (small.matches) drawerOpen = !drawerOpen; else settings.filesOpen = !settings.filesOpen;
    applyLayout();
    saveSettings();
}
/** Closes the drawer; the keyboard focus goes back to its button if it was inside. */
function closeDrawer() {
    if (!drawerOpen) return;
    if (document.querySelector(".pg-files").contains(document.activeElement)) $("btn-files").focus();
    drawerOpen = false;
    applyLayout();
}
const setSplit = (f) => { settings.split = Math.min(0.85, Math.max(0.15, f)); applyLayout(); };
function initLayout() {
    const splitter = $("splitter");
    splitter.addEventListener("pointerdown", (e) => {
        e.preventDefault();
        splitter.setPointerCapture(e.pointerId);
        splitter.classList.add("dragging");
        const move = (ev) => {
            const r = work.getBoundingClientRect();
            setSplit(isBottom() ? (r.bottom - ev.clientY) / r.height : (r.right - ev.clientX) / r.width);
        };
        const up = () => {
            splitter.classList.remove("dragging");
            splitter.removeEventListener("pointermove", move);
            saveSettings();
        };
        splitter.addEventListener("pointermove", move);
        splitter.addEventListener("pointerup", up, { once: true });
        splitter.addEventListener("pointercancel", up, { once: true });
    });
    splitter.addEventListener("dblclick", () => { setSplit(0.4); saveSettings(); });
    splitter.addEventListener("keydown", (e) => {
        const grow = { ArrowLeft: 1, ArrowUp: 1, ArrowRight: -1, ArrowDown: -1 }[e.key];
        if (!grow) return;
        e.preventDefault();
        setSplit(settings.split + grow * 0.03);
        saveSettings();
    });
    $("btn-layout").onclick = () => { settings.layout = settings.layout === "bottom" ? "side" : "bottom"; applyLayout(); saveSettings(); };
    $("btn-files").onclick = toggleFiles;
    $("files-backdrop").onclick = closeDrawer;
    // Picking a file or an example, or making a file, leads to the editor.
    document.querySelector(".pg-files").addEventListener("click", (e) => {
        if (e.target.closest(".item:not(.folder) > button:first-child, #btn-new-file")) closeDrawer();
    });
    document.addEventListener("keydown", (e) => { if (e.key === "Escape") closeDrawer(); });
    for (const query of [small, wideAndShort]) query.addEventListener("change", applyLayout);
    applyLayout();
}

// ---------------------------------------------------------------------------------------------
// Start-up.

async function boot() {
    $("flags").value = settings.flags;
    $("flags").addEventListener("input", (e) => { settings.flags = e.target.value; saveSettings(); });
    $("btn-run").onclick = () => run();
    $("btn-offline").onclick = goOffline;
    $("btn-examples").onclick = () => { settings.examplesOpen = !settings.examplesOpen; saveSettings(); renderExamples(); };
    $("btn-hot").onclick = () => { settings.hot = !settings.hot; saveSettings(); renderHot(); if (settings.hot) run(); };
    document.addEventListener("keydown", (e) => {
        // The editor handles Ctrl+Enter itself (and marks the event handled); this covers the rest of the page.
        if (e.key === "Enter" && (e.ctrlKey || e.metaKey) && !e.defaultPrevented) { e.preventDefault(); run(); }
        // Ctrl+B shows or hides the file panel.
        if (e.key.toLowerCase() === "b" && (e.ctrlKey || e.metaKey) && !e.shiftKey && !e.altKey) { e.preventDefault(); $("btn-files").click(); }
    });
    initLayout();
    renderHot();
    if (settings.offline) { $("btn-offline").textContent = "Offline ready"; $("btn-offline").disabled = true; }

    await vfs.init();
    if (vfs.listFiles().length === 0) await loadExample(settings.example || "hello", { force: true });
    else {
        renderExamples();
        // Reopen the tabs from last time.
        for (const t of [...(settings.tabs || [])]) if (t !== settings.active) files.openFile(t);
        files.openFile(vfs.readFile(settings.active) !== null ? settings.active : mainFile(vfs.listFiles()));
    }

    if ("serviceWorker" in navigator) {
        navigator.serviceWorker.register("sw.js").catch((err) => console.warn("service worker:", err));
    }
    try {
        const t0 = performance.now();
        await compilerFor(currentLanguage());
        setStatus([`compiler ready in ${Math.round(performance.now() - t0)} ms`, matchMedia("(hover: none)").matches ? "press Run" : "press Ctrl+Enter to run"], vfs.backend === "opfs" ? "files saved in this browser" : "files kept in memory");
    } catch (err) {
        setStatus([`the compiler failed to load: ${err.message}`]);
    }
    document.documentElement.dataset.ready = "1";
}

boot();
